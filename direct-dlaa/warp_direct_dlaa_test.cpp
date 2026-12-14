// WARP integration test of the direct DLAA runtime with a mock backend.
// Exercises the real hooks (MinHook on d3d11/dxgi), the real compute pass,
// state isolation, viewport jitter tracking, copy-back and the state machine.
#include "direct_dlaa_runtime.hpp"
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <bcrypt.h>
#include <dbghelp.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace fc4direct;

static int failures = 0;
#define CHECK(c) do { if(!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while(0)
#define REQUIRE(c) do { if(!(c)) { std::fprintf(stderr, "FATAL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while(0)

constexpr UINT W = 128, H = 72;

// A crash names its function, file and line (stack walk with the PDB next to
// the executable) and the last step reached, instead of a bare "SegFault".
static const char* gStep = "start";
#define STEP(name) do { gStep = name; std::fprintf(stderr, "step %s\n", name); } while(0)
static LONG WINAPI crashReport(EXCEPTION_POINTERS* ep) {
    std::fprintf(stderr, "CRASH code=0x%08lx at=%p step=%s\n", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress, gStep);
    HANDLE proc = GetCurrentProcess(), thread = GetCurrentThread();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(proc, nullptr, TRUE);
    CONTEXT ctx = *ep->ContextRecord;
    STACKFRAME64 f{}; f.AddrPC.Offset = ctx.Rip; f.AddrPC.Mode = AddrModeFlat;
    f.AddrFrame.Offset = ctx.Rbp; f.AddrFrame.Mode = AddrModeFlat; f.AddrStack.Offset = ctx.Rsp; f.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 24 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, thread, &f, &ctx, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && f.AddrPC.Offset; ++i) {
        alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256]{}; auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO); sym->MaxNameLen = 255;
        DWORD64 off = 0; DWORD lineOff = 0; IMAGEHLP_LINE64 line{}; line.SizeOfStruct = sizeof(line);
        const bool named = SymFromAddr(proc, f.AddrPC.Offset, &off, sym) != FALSE;
        const bool lined = SymGetLineFromAddr64(proc, f.AddrPC.Offset, &lineOff, &line) != FALSE;
        char module[MAX_PATH]{}; HMODULE m{};
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(f.AddrPC.Offset), &m))
            GetModuleFileNameA(m, module, MAX_PATH);
        const char* base = std::strrchr(module, '\\');
        std::fprintf(stderr, "  #%d %s+0x%llx %s+0x%llx %s:%lu\n", i, base ? base + 1 : module, (unsigned long long)(f.AddrPC.Offset - DWORD64(m)),
            named ? sym->Name : "?", (unsigned long long)off, lined ? line.FileName : "?", lined ? line.LineNumber : 0ul);
    }
    std::fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}

struct Env {
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Texture2D> depth, shadow, scene, motionRt, ldr;
    ComPtr<ID3D11DepthStencilView> dsv, shadowDsv;
    ComPtr<ID3D11ShaderResourceView> depthSrv, sceneSrv;
    ComPtr<ID3D11RenderTargetView> sceneRtv, motionRtv, ldrRtv;
    ComPtr<ID3D11Buffer> engineCb;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> motionPs, anchorPs, composePs, otherPs;
};
static Env e;

class MockBackend final : public Backend {
public:
    UINT prepares{}, evaluations{}, releases{};
    bool fail{}, checkReentrancy{true}, reentrancyOk{true};
    BackendInputs last{};
    float motionX{-99}, motionY{-99}, depthValue{-99}, colorValue{-99};
    bool engineResourceSeen{};
    HRESULT prepare(ID3D11DeviceContext*, UINT w, UINT h, UINT, UINT) noexcept override { ++prepares; return w == W && h == H ? S_OK : E_INVALIDARG; }
    void release(ID3D11DeviceContext*) noexcept override { ++releases; }
    HRESULT evaluate(ID3D11DeviceContext* c, const BackendInputs& in) noexcept override {
        ++evaluations; last = in;
        // NGX must only ever see runtime-owned resources (it caches views).
        if (in.color == e.scene.Get() || in.output == e.scene.Get() || in.depth == e.depth.Get()) engineResourceSeen = true;
        if (checkReentrancy) {
            // Like NGX (DLSS guide 5.2.5), the mock preserves the immediate
            // context state around its own pipeline calls.
            ComPtr<ID3D11DeviceContext1> c1; ComPtr<ID3D11Device> dev; c->GetDevice(dev.GetAddressOf());
            ComPtr<ID3D11Device1> d1; ComPtr<ID3DDeviceContextState> own, saved;
            const D3D_FEATURE_LEVEL level = dev->GetFeatureLevel();
            if (FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))) || FAILED(dev.As(&d1)) ||
                FAILED(d1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, own.GetAddressOf())))
                return E_FAIL;
            c1->SwapDeviceContextState(own.Get(), saved.GetAddressOf());
            // Calls made by the backend must not be observed or jittered.
            D3D11_VIEWPORT full{0, 0, float(W), float(H), 0, 1}, got{}; UINT n = 1;
            c->OMSetRenderTargets(0, nullptr, e.dsv.Get());
            c->RSSetViewports(1, &full);
            c->RSGetViewports(&n, &got);
            if (n != 1 || got.TopLeftX != 0.f || got.TopLeftY != 0.f) reentrancyOk = false;
            c->PSSetShader(e.anchorPs.Get(), nullptr, 0);
            c->Draw(0, 0);
            c->ClearState();
            c1->SwapDeviceContextState(saved.Get(), nullptr);
        }
        readMotionAndDepth(c, in);
        if (fail) return E_FAIL;
        ComPtr<ID3D11Device> d; c->GetDevice(d.GetAddressOf());
        ComPtr<ID3D11UnorderedAccessView> uav;
        if (FAILED(d->CreateUnorderedAccessView(in.output, nullptr, uav.GetAddressOf()))) return E_FAIL;
        const float marker[4]{1, 2, 3, 4};
        c->ClearUnorderedAccessViewFloat(uav.Get(), marker);
        return S_OK;
    }
    void readMotionAndDepth(ID3D11DeviceContext* c, const BackendInputs& in) noexcept {
        ComPtr<ID3D11Device> d; c->GetDevice(d.GetAddressOf());
        auto read = [&](ID3D11Texture2D* t, DXGI_FORMAT f, UINT bytes, void* out) {
            D3D11_TEXTURE2D_DESC desc{}; desc.Width = W; desc.Height = H; desc.MipLevels = desc.ArraySize = 1; desc.Format = f;
            desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> s; if (FAILED(d->CreateTexture2D(&desc, nullptr, s.GetAddressOf()))) return;
            c->CopyResource(s.Get(), t);
            D3D11_MAPPED_SUBRESOURCE m{};
            if (SUCCEEDED(c->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) {
                std::memcpy(out, static_cast<const char*>(m.pData) + m.RowPitch * (H / 2) + bytes * (W / 2), bytes);
                c->Unmap(s.Get(), 0);
            }
        };
        uint16_t mv[2]{}; float z = -1;
        read(in.motion, DXGI_FORMAT_R16G16_FLOAT, 4, mv);
        read(in.depth, DXGI_FORMAT_R32_FLOAT, 4, &z);
        uint16_t rgba[4]{};
        read(in.color, DXGI_FORMAT_R16G16B16A16_FLOAT, 8, rgba);
        motionX = half(mv[0]); motionY = half(mv[1]); depthValue = z; colorValue = half(rgba[0]);
    }
    static float half(uint16_t h) noexcept {
        const int s = h >> 15, ex = (h >> 10) & 31, m = h & 1023;
        float v = ex == 0 ? std::ldexp(float(m), -24) : std::ldexp(float(m | 1024), ex - 25);
        return s ? -v : v;
    }
};
static MockBackend mock;

static std::string sha(ID3DBlob* b) {
    unsigned char digest[32]{};
    static BCRYPT_ALG_HANDLE alg = [] { BCRYPT_ALG_HANDLE a{}; BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0); return a; }();
    BCryptHash(alg, nullptr, 0, static_cast<PUCHAR>(b->GetBufferPointer()), ULONG(b->GetBufferSize()), digest, 32);
    static const char* hex = "0123456789abcdef";
    std::string s; for (auto x : digest) { s += hex[x >> 4]; s += hex[x & 15]; }
    return s;
}
static ComPtr<ID3DBlob> compile(const char* src, const char* target) {
    ComPtr<ID3DBlob> b, err;
    if (FAILED(D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, "main", target, 0, 0, b.GetAddressOf(), err.GetAddressOf()))) {
        if (err) std::fprintf(stderr, "%s\n", static_cast<const char*>(err->GetBufferPointer()));
        return nullptr;
    }
    return b;
}

static D3D11_VIEWPORT currentViewport() {
    D3D11_VIEWPORT v{}; UINT n = 1; e.ctx->RSGetViewports(&n, &v); return v;
}

struct FrameResult { D3D11_VIEWPORT mainVp{}, shadowVp{}, backToMainVp{}, uiVp{}; float scene[4]{}; bool stateKept{}; };

static void readScene(float (&out)[4]) {
    D3D11_TEXTURE2D_DESC d{}; e.scene->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> s; e.device->CreateTexture2D(&d, nullptr, s.GetAddressOf());
    e.ctx->CopyResource(s.Get(), e.scene.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if (SUCCEEDED(e.ctx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) {
        const auto* p = reinterpret_cast<const uint16_t*>(static_cast<const char*>(m.pData) + m.RowPitch * 3) + 4 * 5;
        for (int i = 0; i < 4; ++i) out[i] = MockBackend::half(p[i]);
        e.ctx->Unmap(s.Get(), 0);
    }
}

// mainDepth=false: the scene geometry is drawn without the main depth bound,
// so no viewport is shifted during the frame.
static FrameResult frame(bool motion = true, bool anchor = true, ID3D11PixelShader* anchorPs = nullptr, bool mainDepth = true) {
    FrameResult r{};
    auto* c = e.ctx.Get();
    const float sceneClear[4]{9, 9, 9, 9};
    c->ClearRenderTargetView(e.sceneRtv.Get(), sceneClear); // then overwritten by the 0.75 geometry draw
    c->ClearDepthStencilView(e.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    D3D11_VIEWPORT full{0, 0, float(W), float(H), 0, 1}, shadowVp{0, 0, 64, 64, 0, 1};
    c->RSSetViewports(1, &full);                         // viewport first,
    c->OMSetRenderTargets(1, e.sceneRtv.GetAddressOf(), mainDepth ? e.dsv.Get() : nullptr); // then the main depth
    r.mainVp = currentViewport();
    c->VSSetShader(e.vs.Get(), nullptr, 0);
    c->PSSetShader(e.otherPs.Get(), nullptr, 0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->Draw(3, 0);
    c->OMSetRenderTargets(0, nullptr, e.shadowDsv.Get());
    c->RSSetViewports(1, &full);
    r.shadowVp = currentViewport();                       // other depth: never shifted
    c->RSSetViewports(1, &shadowVp);
    c->RSSetViewports(1, &full);
    c->OMSetRenderTargets(1, e.sceneRtv.GetAddressOf(), mainDepth ? e.dsv.Get() : nullptr);
    r.backToMainVp = currentViewport();
    if (motion) {
        c->OMSetRenderTargets(1, e.motionRtv.GetAddressOf(), nullptr);
        c->PSSetShader(e.motionPs.Get(), nullptr, 0);
        c->PSSetShaderResources(0, 1, e.depthSrv.GetAddressOf());
        c->PSSetConstantBuffers(0, 1, e.engineCb.GetAddressOf());
        c->Draw(3, 0);
    }
    if (anchor) {
        ID3D11ShaderResourceView* none[1]{};
        c->PSSetShaderResources(0, 1, none);
        c->OMSetRenderTargets(1, e.ldrRtv.GetAddressOf(), nullptr);
        c->PSSetShaderResources(0, 1, e.sceneSrv.GetAddressOf());
        c->PSSetShader(anchorPs ? anchorPs : e.anchorPs.Get(), nullptr, 0);
        c->Draw(3, 0);
        // The runtime's work at this draw must leave the game's bindings intact.
        ComPtr<ID3D11RenderTargetView> rtv; ComPtr<ID3D11ShaderResourceView> srv; ComPtr<ID3D11PixelShader> ps;
        c->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
        c->PSGetShaderResources(0, 1, srv.GetAddressOf());
        c->PSGetShader(ps.GetAddressOf(), nullptr, nullptr);
        r.stateKept = rtv.Get() == e.ldrRtv.Get() && srv.Get() == e.sceneSrv.Get() && ps.Get() == (anchorPs ? anchorPs : e.anchorPs.Get());
        c->PSSetShaderResources(0, 1, none);
        // UI after the resolved scene, even with the main depth bound: never shifted.
        c->OMSetRenderTargets(1, e.ldrRtv.GetAddressOf(), e.dsv.Get());
        c->RSSetViewports(1, &full);
        r.uiVp = currentViewport();
        c->OMSetRenderTargets(0, nullptr, nullptr);
    }
    readScene(r.scene);
    e.chain->Present(0, 0);
    return r;
}

static bool sameVp(const D3D11_VIEWPORT& a, float x, float y) { return a.TopLeftX == x && a.TopLeftY == y && a.Width == float(W) && a.Height == float(H); }

int main(int argc,char** argv) {
    SetUnhandledExceptionFilter(crashReport);
    // ---------------------------------------------------------------- device
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"fc4_direct_dlaa_test";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    REQUIRE(hwnd);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Width = W; sd.BufferDesc.Height = H;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    const bool native=argc==2&&!std::strcmp(argv[1],"native");
    if(native)sd.BufferDesc.Width=320;
    sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    REQUIRE(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &sd,
        e.chain.GetAddressOf(), e.device.GetAddressOf(), nullptr, e.ctx.GetAddressOf())));

    if(native){
        setCounterMode(1);setReflexLevel(0);
        REQUIRE(installFinalOnly(e.device.Get(),e.chain.Get())==S_OK);
        REQUIRE(FAILED(install(e.device.Get(),e.chain.Get(),&mock,RuntimeConfig{})));
        REQUIRE(SUCCEEDED(e.chain->Present(0,DXGI_PRESENT_TEST))&&!stats().meterDraws);
        e.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
        REQUIRE(SUCCEEDED(e.chain->Present(0,0))&&stats().meterDraws==1);
        D3D11_PRIMITIVE_TOPOLOGY topology{};e.ctx->IAGetPrimitiveTopology(&topology);
        REQUIRE(topology==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
        setCounterMode(0);
        REQUIRE(SUCCEEDED(e.chain->Present(0,0))&&stats().meterDraws==1);
        REQUIRE(SUCCEEDED(e.chain->ResizeBuffers(2,384,96,DXGI_FORMAT_UNKNOWN,0)));
        setCounterMode(1);
        REQUIRE(SUCCEEDED(e.chain->Present(0,0))&&stats().meterDraws==2);
        REQUIRE(!stats().bound&&!mock.evaluations);
        DestroyWindow(hwnd);return 0;
    }

    // ---------------------------------------------------------------- shaders (identities from bytecode)
    auto vsb = compile("float4 main(uint id:SV_VertexID):SV_Position{float2 uv=float2((id<<1)&2,id&2);return float4(uv*float2(2,-2)+float2(-1,1),0.5,1);}", "vs_5_0");
    auto mb = compile("Texture2D<float> D:register(t0);cbuffer E:register(b0){float4 m[4];};float2 main(float4 p:SV_Position):SV_Target{return float2(D.Load(int3(p.xy,0)),m[0].x);}", "ps_5_0");
    auto ab = compile("Texture2D<float4> S:register(t0);float4 main(float4 p:SV_Position):SV_Target{return S.Load(int3(p.xy,0))*0.5;}", "ps_5_0");
    auto cb = compile("Texture2D<float4> S:register(t0);float4 main(float4 p:SV_Position):SV_Target{return S.Load(int3(p.xy,0))*0.25;}", "ps_5_0");
    auto ob = compile("float4 main(float4 p:SV_Position):SV_Target{return 0.75;}", "ps_5_0");
    REQUIRE(vsb && mb && ab && cb && ob);
    static std::string hm = sha(mb.Get()), ha = sha(ab.Get()), hc = sha(cb.Get());

    STEP("install");
    RuntimeConfig cfg{};
    cfg.jitterScene = false; // this scene checks the depth scope: its shadow pass uses a full-extent viewport
    cfg.shaders = {hm.c_str(), ha.c_str(), hc.c_str()};
    cfg.logInterval = 0;
    REQUIRE(SUCCEEDED(install(e.device.Get(), e.chain.Get(), &mock, cfg)));
    REQUIRE(FAILED(install(e.device.Get(), e.chain.Get(), &mock, cfg))); // once per process

    STEP("shaders and resources");
    // Created after install so the identity hook sees them.
    REQUIRE(SUCCEEDED(e.device->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, e.vs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(mb->GetBufferPointer(), mb->GetBufferSize(), nullptr, e.motionPs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ab->GetBufferPointer(), ab->GetBufferSize(), nullptr, e.anchorPs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(cb->GetBufferPointer(), cb->GetBufferSize(), nullptr, e.composePs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ob->GetBufferPointer(), ob->GetBufferSize(), nullptr, e.otherPs.GetAddressOf())));

    // ---------------------------------------------------------------- resources (FC4 formats)
    auto tex = [&](UINT w, UINT h, DXGI_FORMAT f, UINT bind, ComPtr<ID3D11Texture2D>& t) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = bind;
        return SUCCEEDED(e.device->CreateTexture2D(&d, nullptr, t.GetAddressOf()));
    };
    REQUIRE(tex(W, H, DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, e.depth));
    REQUIRE(tex(64, 64, DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_DEPTH_STENCIL, e.shadow));
    REQUIRE(tex(W, H, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, e.scene));
    REQUIRE(tex(W, H, DXGI_FORMAT_R16G16_FLOAT, D3D11_BIND_RENDER_TARGET, e.motionRt));
    REQUIRE(tex(W, H, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET, e.ldr));
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{}; dd.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    REQUIRE(SUCCEEDED(e.device->CreateDepthStencilView(e.depth.Get(), &dd, e.dsv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateDepthStencilView(e.shadow.Get(), &dd, e.shadowDsv.GetAddressOf())));
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
    REQUIRE(SUCCEEDED(e.device->CreateShaderResourceView(e.depth.Get(), &sv, e.depthSrv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateShaderResourceView(e.scene.Get(), nullptr, e.sceneSrv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.scene.Get(), nullptr, e.sceneRtv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.motionRt.Get(), nullptr, e.motionRtv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.ldr.Get(), nullptr, e.ldrRtv.GetAddressOf())));
    // Engine reprojection matrix, native column-by-column storage. Identity
    // plus a clip-space X translation of 0.2 => expected UV motion (+0.1, 0).
    float words[16]{1, 0, 0, 0.2f, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 64; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SUBRESOURCE_DATA init{words};
    REQUIRE(SUCCEEDED(e.device->CreateBuffer(&bd, &init, e.engineCb.GetAddressOf())));

    // ---------------------------------------------------------------- 1. learning: native, no jitter, no evaluation
    STEP("1. learning: native, no jitter, no evaluati");
    // The runtime binds at the first Present; frames 2-4 are observed natively.
    for (int i = 0; i < 4; ++i) {
        auto r = frame();
        CHECK(sameVp(r.mainVp, 0, 0) && sameVp(r.shadowVp, 0, 0) && r.scene[0] == 0.75f);
    }
    CHECK(mock.prepares == 1 && mock.evaluations == 0);
    CHECK(stats().mode == Mode::learning && stats().width == W && stats().height == H && stats().motionCaptures == 3 && stats().anchors == 3);
    auto r = frame(); // arms at this Present
    CHECK(stats().mode == Mode::armed && mock.evaluations == 0);

    // ---------------------------------------------------------------- 2. armed: jitter only on the main depth, publication
    STEP("2. armed: jitter only on the main depth, pu");
    const auto j0 = haltonJitter(0, 8);
    r = frame();
    CHECK(sameVp(r.mainVp, j0.x, j0.y));          // viewport set before the DSV: re-issued shifted
    CHECK(sameVp(r.shadowVp, 0, 0));              // other depth: original viewport
    CHECK(sameVp(r.backToMainVp, j0.x, j0.y));
    CHECK(mock.evaluations == 1 && mock.last.reset && mock.last.width == W && mock.last.mvScaleX == float(W));
    CHECK(r.stateKept); // no context-state swap: the game's bindings survive the evaluated draw
    CHECK(sameVp(r.uiVp, 0, 0));                  // nothing after the anchor is jittered
    CHECK(mock.last.jitterX == j0.x && mock.last.jitterY == j0.y);
    CHECK(!mock.engineResourceSeen && mock.last.color != nullptr && mock.colorValue == 0.75f); // private copy of the engine scene
    CHECK(r.scene[0] == 1.f && r.scene[1] == 2.f && r.scene[2] == 3.f && r.scene[3] == 4.f); // copied back before the native draw
    CHECK(std::fabs(mock.motionX - 0.1f) < 2e-3f && std::fabs(mock.motionY) < 2e-3f);
    CHECK(mock.depthValue == 0.5f); // geometry pass wrote z=0.5 over the 1.0 clear
    CHECK(mock.reentrancyOk);
    for (int i = 0; i < 20; ++i) {
        const auto j = haltonJitter(uint64_t(i + 1), 8);
        r = frame();
        CHECK(sameVp(r.mainVp, j.x, j.y) && r.scene[0] == 1.f && !mock.last.reset);
    }
    CHECK(stats().controller.consecutive == 21 && stats().copies == 21);

    // ---------------------------------------------------------------- 3. compose fallback anchor and present test flag
    STEP("3. compose fallback anchor and present test");
    r = frame(true, true, e.composePs.Get());
    CHECK(r.scene[0] == 1.f && stats().controller.consecutive == 22);
    const auto presents = stats().controller.presents;
    e.chain->Present(0, DXGI_PRESENT_TEST);
    CHECK(stats().controller.presents == presents);

    // ---------------------------------------------------------------- 4. missing anchor: reset, then fallback
    STEP("4. missing anchor: reset, then fallback");
    frame(true, false);
    r = frame();
    CHECK(mock.last.reset && r.scene[0] == 1.f);
    for (uint32_t i = 0; i + 1 < fc4direct::Config{}.maxMisses; ++i) { frame(true, false); CHECK(stats().mode == Mode::armed); }
    frame(true, false);
    CHECK(stats().mode == Mode::fallback);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    for (int i = 0; i < 130 && stats().mode != Mode::armed; ++i) frame();
    CHECK(stats().mode == Mode::armed);

    // ---------------------------------------------------------------- 5. backend failure leaves the scene untouched
    STEP("5. backend failure leaves the scene untouch");
    mock.fail = true;
    r = frame();
    CHECK(r.scene[0] == 0.75f && stats().controller.backendFailures == 1 && stats().mode == Mode::armed);
    mock.fail = false;
    r = frame();
    CHECK(r.scene[0] == 1.f && mock.last.reset);

    // ---------------------------------------------------------------- 6. resize: everything released, back to learning
    STEP("6. resize: everything released, back to lea");
    const auto releases = mock.releases;
    e.ctx->ClearState();
    REQUIRE(SUCCEEDED(e.chain->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0)));
    CHECK(mock.releases == releases + 1 && stats().mode == Mode::learning && stats().width == 0);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    for (int i = 0; i < 4; ++i) frame();
    CHECK(stats().mode == Mode::armed);
    r = frame();
    CHECK(r.scene[0] == 1.f);

    // ---------------------------------------------------------------- 6b. no shifted viewport this frame: never published as jittered
    STEP("6b. no shifted viewport this frame: never pu");
    {
        const auto evals = mock.evaluations;
        const auto unjittered = stats().unjitteredFrames;
        r = frame(true, true, nullptr, false);
        CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
        CHECK(mock.evaluations == evals && stats().unjitteredFrames == unjittered + 1 && stats().mode == Mode::armed);
        r = frame();
        CHECK(r.scene[0] == 1.f && mock.last.reset); // the miss requested a history reset
    }

    // ---------------------------------------------------------------- 6c. the same bytecode created twice: both instances recognized
    STEP("6c. the same bytecode created twice: both in");
    {
        ComPtr<ID3D11PixelShader> anchor2;
        REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ab->GetBufferPointer(), ab->GetBufferSize(), nullptr, anchor2.GetAddressOf())));
        r = frame(true, true, e.anchorPs.Get());
        CHECK(r.scene[0] == 1.f); // the first instance is still an anchor
        r = frame(true, true, anchor2.Get());
        CHECK(r.scene[0] == 1.f);
    }

    // ---------------------------------------------------------------- 6d. Present from another device: ignored, never terminal
    STEP("6d. Present from another device: ignored, ne");
    {
        HWND other = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
        REQUIRE(other);
        DXGI_SWAP_CHAIN_DESC od = sd; od.OutputWindow = other;
        ComPtr<IDXGISwapChain> otherChain; ComPtr<ID3D11Device> otherDevice;
        REQUIRE(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &od,
            otherChain.GetAddressOf(), otherDevice.GetAddressOf(), nullptr, nullptr)));
        const auto foreign = stats().foreignPresents, presents0 = stats().controller.presents;
        otherChain->Present(0, 0);
        CHECK(stats().foreignPresents == foreign + 1 && stats().controller.presents == presents0 && stats().mode == Mode::armed);
        r = frame();
        CHECK(r.scene[0] == 1.f && stats().mode == Mode::armed);
        otherChain.Reset(); otherDevice.Reset();
        DestroyWindow(other);
    }

    // ---------------------------------------------------------------- 6e. Pass 259: our vibrance / sharpening on the output (marker 1,2,3,4)
    STEP("6e. Pass 259: our vibrance / sharpening on t");
    {
        const auto passes = stats().postPasses;
        fc4direct::setPostEffects(0.f, 0.3f);
        r = frame(); // vibrance spreads the channels around their luma, alpha kept
        CHECK(stats().postPasses == passes + 1 && r.scene[0] > 0.8f && r.scene[0] < 0.95f && r.scene[2] > 3.05f && r.scene[3] == 4.f);
        fc4direct::setPostEffects(0.7f, 0.f);
        r = frame(); // flat image: sharpening changes nothing
        CHECK(stats().postPasses == passes + 2 && std::fabs(r.scene[0] - 1.f) < 1e-2f && std::fabs(r.scene[2] - 3.f) < 2e-2f && r.scene[3] == 4.f);
        fc4direct::setPostTargetFinal(true); // Pass 262: on the final image instead: the DLSS output is left as is
        r = frame();
        CHECK(stats().postPasses == passes + 2 && std::fabs(r.scene[0] - 1.f) < 1e-3f && stats().mode == Mode::armed);
        fc4direct::setPostTargetFinal(false);
        fc4direct::setPostEffects(0.f, 0.f);
        r = frame();
        CHECK(stats().postPasses == passes + 2 && r.scene[0] == 1.f && stats().mode == Mode::armed);
        // Pass 272: exposure +1 EV doubles the linear output, alpha kept; back to 0: untouched.
        fc4direct::setImageGrade(0.f, 0.f, 1.f);
        r = frame();
        CHECK(stats().postPasses == passes + 3 && std::fabs(r.scene[0] - 2.f) < 2e-2f && std::fabs(r.scene[2] - 6.f) < 5e-2f && r.scene[3] == 4.f);
        fc4direct::setImageGrade(0.f, 0.f, 0.f);
        r = frame();
        CHECK(stats().postPasses == passes + 3 && r.scene[0] == 1.f);
    }

    // ---------------------------------------------------------------- 7. repeated failures: terminal native passthrough
    STEP("7. repeated failures: terminal native passt");
    mock.fail = true;
    frame(); frame();
    CHECK(stats().mode == Mode::dead);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    const auto evaluations = mock.evaluations;
    for (int i = 0; i < 5; ++i) frame();
    CHECK(mock.evaluations == evaluations);

    DestroyWindow(hwnd);
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("warp_direct_dlaa: all tests passed");
    return 0;
}
