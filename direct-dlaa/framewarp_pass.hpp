#pragma once
// Pass 289: GPU side of the live Frame Warp (D3D11, display size).
//  - hudless: copy of the game's compose output (tone-mapped scene, before
//    the HUD), taken right after the compose draw;
//  - at Present: the final back buffer is copied; where it differs from the
//    hudless picture is the HUD (same rule and tolerance as the validated
//    HDR presenter); the warp gets the scene, the HUD as straight-alpha UI
//    (not warped), the depth enlarged to display size and zero motion;
//  - the warped output is written back into the back buffer, before the
//    final grade, aim dot and counter (drawn unwarped, as the HUD).
// Formats: 8-bit RGBA/BGRA back buffers (UNORM or sRGB). Others: refused.
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
namespace fc4fw {
using Microsoft::WRL::ComPtr;
inline DXGI_FORMAT eightBitTypeless(DXGI_FORMAT f) noexcept {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}
// Encoded (non-sRGB) view of an 8-bit family: shaders compare stored bytes.
inline DXGI_FORMAT eightBitUnorm(DXGI_FORMAT f) noexcept {
    const DXGI_FORMAT t = eightBitTypeless(f);
    return t == DXGI_FORMAT_R8G8B8A8_TYPELESS ? DXGI_FORMAT_R8G8B8A8_UNORM : t == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_UNKNOWN;
}
inline bool srgbFormat(DXGI_FORMAT f) noexcept { return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; }

// Pass 296 (2026-12-16 trial: subtitles looked transparent): the HUD mask
// grows by kUiGrow pixels (text edges and soft shadows close to the scene
// colour are HUD too), and the publish step lays the HUD over the warped
// picture itself (the warp's output was not seen to hold the HUD).
constexpr int kUiGrow = 2;
// Pass 304 (trial 18:2x: "the weapon catches while the picture moves"):
// the first-person weapon is screen-fixed, so the warp moved it by the late
// turn and the next frame put it back. Its pixels go to the unwarped layer
// like the HUD, and the scene under them is filled with the nearest pixel
// outside it along x or y, so the warp shifts world colour, not a copy of the
// weapon, into the strip beside it.
// Pass 310 (branch reflex2-test): depth thresholds failed (Pass 304/307: the
// ground and the weapon overlap in depth). The weapon's pixels are now those
// whose depth changed while the game drew with its second camera (the weapon
// has its own field of view): mask = depth before != depth after those draws.
// The fill reaches past the warp's shift in pixels (Pass 307).
constexpr int kFillProbes = 24;
inline int fillReach(double shiftPixels) noexcept {
    const double r = 2.2 * (shiftPixels > 0 ? shiftPixels : 0) + 12;
    return r < 48 ? 48 : r > 1024 ? 1024 : int(r);
}
inline int fillStep(int reach) noexcept { const int s = (reach + kFillProbes - 1) / kFillProbes; return s < 3 ? 3 : s; }
constexpr char kFrameWarpSplit[] = R"(
Texture2D<float4> Final : register(t0);
Texture2D<float4> Hudless : register(t1);
Texture2D<float> Depth : register(t2);
cbuffer P : register(b0) { uint W, H, DW, DH; float Lo, Tol, Near, Pad1; int Reach, Step, MW, MH; };
Texture2D<float> MaskA : register(t3);
Texture2D<float> MaskB : register(t4);
RWTexture2D<unorm float4> Scene : register(u0);
RWTexture2D<unorm float4> Ui : register(u1);
RWTexture2D<float> DepthOut : register(u2);
#define G 2
#define T (8 + 2 * G)
groupshared float sA[T * T];
groupshared float sV[T * T];
float depthAt(int2 p) {
    uint2 dp = min(uint2((float2(p) + 0.5) * float2(DW, DH) / float2(W, H)), uint2(DW - 1, DH - 1));
    return Depth.Load(int3(dp, 0));
}
// Near > 0: a weapon mask is bound (depth changed by the weapon's draws).
bool viewmodel(int2 p) {
    if (!(Near > 0)) return false;
    // Pass 311: 3x3 mask texels (one render-scale texel of margin: DLSS
    // jitter and anti-aliased edges of the weapon stay in the layer).
    const int2 m = int2(min(uint2((float2(p) + 0.5) * float2(MW, MH) / float2(W, H)), uint2(MW - 1, MH - 1)));
    [unroll] for (int y = -1; y <= 1; ++y) [unroll] for (int x = -1; x <= 1; ++x) {
        const int3 q = int3(clamp(m + int2(x, y), int2(0, 0), int2(MW - 1, MH - 1)), 0);
        if (MaskA.Load(q) != MaskB.Load(q)) return true;
    }
    return false;
}
[numthreads(8, 8, 1)] void main(uint3 gid : SV_GroupID, uint3 tid : SV_GroupThreadID, uint3 id : SV_DispatchThreadID) {
    const int2 base = int2(gid.xy) * 8 - G;
    for (uint i = tid.y * 8 + tid.x; i < T * T; i += 64) {
        const int2 p = base + int2(i % T, i / T);
        float a = 0, v = 0;
        if (p.x >= 0 && p.y >= 0 && p.x < int(W) && p.y < int(H)) {
            float3 d3 = abs(Final.Load(int3(p, 0)).rgb - Hudless.Load(int3(p, 0)).rgb);
            a = smoothstep(Lo, Tol, max(d3.r, max(d3.g, d3.b)));
            v = viewmodel(p) ? 1 : 0;
        }
        sA[i] = a; sV[i] = v;
    }
    GroupMemoryBarrierWithGroupSync();
    if (id.x >= W || id.y >= H) return;
    float a = 0, v = 0;
    [unroll] for (int y = 0; y <= 2 * G; ++y) [unroll] for (int x = 0; x <= 2 * G; ++x) { const uint k = (tid.y + y) * T + tid.x + x; a = max(a, sA[k]); v = max(v, sV[k]); }
    float3 f = Final.Load(int3(id.xy, 0)).rgb;
    float3 s = Hudless.Load(int3(id.xy, 0)).rgb;
    if (v > 0) {
        // Nearest farther pixel along the four axes; its colour is taken G
        // pixels further out, past the grown edge of the weapon layer.
        const int2 dirs[4] = { int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1) };
        const int2 hi = int2(W, H) - 1;
        int best = Reach + 1;
        for (int d = 0; d < 4; ++d)
            for (int r = Step; r < best; r += Step) {
                const int2 q = int2(id.xy) + dirs[d] * r;
                if (any(q < 0) || any(q > hi)) break;
                if (!viewmodel(q)) { best = r; s = Hudless.Load(int3(clamp(q + dirs[d] * G, int2(0, 0), hi), 0)).rgb; break; }
            }
        a = 1; // the weapon stays where the game drew it
    }
    Scene[id.xy] = float4(s, 1);
    Ui[id.xy] = float4(f, a);
    DepthOut[id.xy] = depthAt(int2(id.xy));
}
)";
constexpr char kFrameWarpBlitVs[] = R"(
float4 main(uint i : SV_VertexID) : SV_Position { float2 uv = float2((i << 1) & 2, i & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }
)";
constexpr char kFrameWarpBlitPs[] = R"(
Texture2D<float4> Src : register(t0);
Texture2D<float4> Ui : register(t1);
cbuffer P : register(b0) { uint Srgb, Pad0, Pad1, Pad2; };
float4 main(float4 pos : SV_Position) : SV_Target {
    float4 u = Ui.Load(int3(pos.xy, 0));
    float4 c = float4(lerp(Src.Load(int3(pos.xy, 0)).rgb, u.rgb, u.a), 1);
    if (Srgb) c.rgb = c.rgb <= 0.04045 ? c.rgb / 12.92 : pow((c.rgb + 0.055) / 1.055, 2.4); // the sRGB view encodes again
    return float4(c.rgb, 1);
}
)";

class FrameWarpPass {
public:
    // Compile once. Any failure is permanent for the process.
    HRESULT initialize(ID3D11Device* d) noexcept {
        if (device_) return device_.Get() == d ? S_OK : E_INVALIDARG;
        if (failed_ || !d) return E_FAIL;
        failed_ = true;
        ComPtr<ID3DBlob> cs, vs, ps;
        HRESULT hr;
        if (FAILED(hr = D3DCompile(kFrameWarpSplit, sizeof(kFrameWarpSplit) - 1, "fc4_framewarp_split", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, cs.GetAddressOf(), nullptr)) ||
            FAILED(hr = D3DCompile(kFrameWarpBlitVs, sizeof(kFrameWarpBlitVs) - 1, "fc4_framewarp_vs", nullptr, nullptr, "main", "vs_5_0", 0, 0, vs.GetAddressOf(), nullptr)) ||
            FAILED(hr = D3DCompile(kFrameWarpBlitPs, sizeof(kFrameWarpBlitPs) - 1, "fc4_framewarp_ps", nullptr, nullptr, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, ps.GetAddressOf(), nullptr)) ||
            FAILED(hr = d->CreateComputeShader(cs->GetBufferPointer(), cs->GetBufferSize(), nullptr, split_.GetAddressOf())) ||
            FAILED(hr = d->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, vs_.GetAddressOf())) ||
            FAILED(hr = d->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, ps_.GetAddressOf())))
            return hr;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(hr = d->CreateBuffer(&bd, nullptr, params_.GetAddressOf()))) return hr;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
        if (FAILED(hr = d->CreateRasterizerState(&rd, raster_.GetAddressOf()))) return hr;
        ComPtr<ID3D11Device1> d1;
        if (FAILED(hr = d->QueryInterface(IID_PPV_ARGS(d1.GetAddressOf())))) return hr;
        auto level = d->GetFeatureLevel();
        if (level < D3D_FEATURE_LEVEL_11_0) return E_NOTIMPL;
        if (FAILED(hr = d1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, scratch_.GetAddressOf()))) return hr;
        device_ = d; failed_ = false; return S_OK;
    }
    ID3DDeviceContextState* scratch() const noexcept { return scratch_.Get(); }
    // Hudless copy of the compose output (render thread, right after the draw).
    // Descriptions come from the caller: the runtime's real sizes, never a
    // size shown to the game.
    bool captureHudless(ID3D11DeviceContext* c, ID3D11Texture2D* src, const D3D11_TEXTURE2D_DESC& d) noexcept {
        if (!device_ || !c || !src) return false;
        const DXGI_FORMAT typeless = eightBitTypeless(d.Format);
        if (typeless == DXGI_FORMAT_UNKNOWN || d.SampleDesc.Count != 1 || d.ArraySize != 1) return false;
        if (!ensureCopy(hudless_, hudlessSrv_, hudlessDesc_, d)) return false;
        c->CopySubresourceRegion(hudless_.Get(), 0, 0, 0, 0, src, 0, nullptr);
        return true;
    }
    D3D11_TEXTURE2D_DESC hudlessDesc() const noexcept { return hudlessDesc_; }
    ID3D11Texture2D* hudless() const noexcept { return hudless_.Get(); } // Pass 293: frame generation
    // Display-size NGX surfaces.
    HRESULT ensureSurfaces(UINT w, UINT h) noexcept {
        if (!device_) return E_FAIL;
        if (w == width_ && h == height_ && output_) return S_OK;
        releaseSurfaces();
        HRESULT hr;
        if (FAILED(hr = make(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, scene_, &sceneUav_)) ||
            FAILED(hr = make(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, ui_, &uiUav_)) ||
            FAILED(hr = device_->CreateShaderResourceView(ui_.Get(), nullptr, uiSrv_.GetAddressOf())) ||
            FAILED(hr = make(DXGI_FORMAT_R32_FLOAT, w, h, depth_, &depthUav_)) ||
            FAILED(hr = make(DXGI_FORMAT_R16G16_FLOAT, w, h, motion_, &motionUav_)) ||
            FAILED(hr = make(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, output_, nullptr)) ||
            FAILED(hr = device_->CreateShaderResourceView(output_.Get(), nullptr, outputSrv_.GetAddressOf()))) {
            releaseSurfaces(); return hr;
        }
        width_ = w; height_ = h; motionCleared_ = false;
        return S_OK;
    }
    // Inside the caller's scratch state: back buffer -> scene / UI / depth.
    // Pass 310: maskA/maskB (depth before/after the weapon's draws, maskW x
    // maskH; null: no weapon layer); reach: pixels searched for the scene
    // under the weapon (fillReach).
    HRESULT split(ID3D11DeviceContext* c, ID3D11Texture2D* back, const D3D11_TEXTURE2D_DESC& bd, ID3D11ShaderResourceView* depthSrv, UINT depthW, UINT depthH,
                  ID3D11ShaderResourceView* maskA = nullptr, ID3D11ShaderResourceView* maskB = nullptr, UINT maskW = 0, UINT maskH = 0, int reach = 48) noexcept {
        if (!device_ || !c || !back || !depthSrv || !hudlessSrv_ || !output_ || !depthW || !depthH) return E_INVALIDARG;
        if (bd.Width != width_ || bd.Height != height_ || hudlessDesc_.Width != width_ || hudlessDesc_.Height != height_) return E_INVALIDARG;
        if (!ensureCopy(final_, finalSrv_, finalDesc_, bd)) return E_FAIL;
        c->CopyResource(final_.Get(), back);
        if (!motionCleared_) { const FLOAT zero[4]{}; c->ClearUnorderedAccessViewFloat(motionUav_.Get(), zero); motionCleared_ = true; }
        const bool mask = maskA && maskB && maskW && maskH;
        if (reach < 3) reach = 3;
        struct alignas(16) P { UINT w, h, dw, dh; float lo, tol, p0, p1; int reach, step, mw, mh; } p{width_, height_, depthW, depthH, 1.5f / 255.f, 3.5f / 255.f, mask ? 1.f : 0.f, 0,
            reach, fillStep(reach), int(mask ? maskW : 1), int(mask ? maskH : 1)}; // a 1-step difference (rounding) is scene
        static_assert(sizeof(P) == 48, "params_ is 48 bytes");
        c->UpdateSubresource(params_.Get(), 0, nullptr, &p, 0, 0);
        ID3D11ShaderResourceView* srv[5]{finalSrv_.Get(), hudlessSrv_.Get(), depthSrv, mask ? maskA : nullptr, mask ? maskB : nullptr};
        ID3D11UnorderedAccessView* uav[3]{sceneUav_.Get(), uiUav_.Get(), depthUav_.Get()};
        ID3D11Buffer* cb = params_.Get();
        c->CSSetShader(split_.Get(), nullptr, 0);
        c->CSSetShaderResources(0, 5, srv);
        c->CSSetUnorderedAccessViews(0, 3, uav, nullptr);
        c->CSSetConstantBuffers(0, 1, &cb);
        c->Dispatch((width_ + 7) / 8, (height_ + 7) / 8, 1);
        ID3D11ShaderResourceView* noSrv[5]{}; ID3D11UnorderedAccessView* noUav[3]{};
        c->CSSetShaderResources(0, 5, noSrv); c->CSSetUnorderedAccessViews(0, 3, noUav, nullptr);
        return S_OK;
    }
    // Inside the caller's scratch state: warped output with the HUD laid
    // over it (straight alpha, stored bytes) -> back buffer.
    HRESULT publish(ID3D11DeviceContext* c, ID3D11Texture2D* back, const D3D11_TEXTURE2D_DESC& bd) noexcept {
        if (!device_ || !c || !back || !output_ || !uiSrv_) return E_INVALIDARG;
        if (bd.Width != width_ || bd.Height != height_) return E_INVALIDARG;
        if (eightBitTypeless(bd.Format) == DXGI_FORMAT_UNKNOWN) return E_INVALIDARG;
        // A typeless back buffer gets a plain UNORM view: the shader then
        // writes the stored bytes as they are.
        D3D11_RENDER_TARGET_VIEW_DESC rd{}; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        rd.Format = srgbFormat(bd.Format) ? bd.Format : eightBitUnorm(bd.Format);
        ComPtr<ID3D11RenderTargetView> rtv;
        HRESULT hr = device_->CreateRenderTargetView(back, &rd, rtv.GetAddressOf());
        if (FAILED(hr)) return hr;
        struct alignas(16) P { UINT srgb, p0, p1, p2; float f[8]; } p{srgbFormat(bd.Format) ? 1u : 0u, 0, 0, 0, {}};
        static_assert(sizeof(P) == 48, "params_ is 48 bytes");
        c->UpdateSubresource(params_.Get(), 0, nullptr, &p, 0, 0);
        D3D11_VIEWPORT vp{0, 0, float(bd.Width), float(bd.Height), 0, 1};
        c->RSSetViewports(1, &vp); c->RSSetState(raster_.Get());
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(vs_.Get(), nullptr, 0); c->PSSetShader(ps_.Get(), nullptr, 0);
        ID3D11ShaderResourceView* srv[2]{outputSrv_.Get(), uiSrv_.Get()}; c->PSSetShaderResources(0, 2, srv);
        ID3D11Buffer* cb = params_.Get(); c->PSSetConstantBuffers(0, 1, &cb);
        ID3D11RenderTargetView* target = rtv.Get(); c->OMSetRenderTargets(1, &target, nullptr);
        c->Draw(3, 0);
        ID3D11ShaderResourceView* none[2]{}; c->PSSetShaderResources(0, 2, none);
        return S_OK;
    }
    ID3D11Texture2D* scene() const noexcept { return scene_.Get(); }
    ID3D11Texture2D* ui() const noexcept { return ui_.Get(); }
    ID3D11Texture2D* depth() const noexcept { return depth_.Get(); }
    ID3D11Texture2D* motion() const noexcept { return motion_.Get(); }
    ID3D11Texture2D* output() const noexcept { return output_.Get(); }
    void release() noexcept { // before ResizeBuffers / device change
        releaseSurfaces();
        final_.Reset(); finalSrv_.Reset(); finalDesc_ = {};
        hudless_.Reset(); hudlessSrv_.Reset(); hudlessDesc_ = {};
    }
private:
    bool ensureCopy(ComPtr<ID3D11Texture2D>& t, ComPtr<ID3D11ShaderResourceView>& v, D3D11_TEXTURE2D_DESC& have, const D3D11_TEXTURE2D_DESC& d) noexcept {
        if (t && have.Width == d.Width && have.Height == d.Height && eightBitTypeless(have.Format) == eightBitTypeless(d.Format)) return true;
        t.Reset(); v.Reset(); have = {};
        D3D11_TEXTURE2D_DESC n{}; n.Width = d.Width; n.Height = d.Height; n.MipLevels = n.ArraySize = n.SampleDesc.Count = 1;
        n.Format = eightBitTypeless(d.Format); n.Usage = D3D11_USAGE_DEFAULT; n.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = eightBitUnorm(d.Format); sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
        if (n.Format == DXGI_FORMAT_UNKNOWN || FAILED(device_->CreateTexture2D(&n, nullptr, t.GetAddressOf())) ||
            FAILED(device_->CreateShaderResourceView(t.Get(), &sv, v.GetAddressOf()))) { t.Reset(); v.Reset(); return false; }
        have = d; return true;
    }
    HRESULT make(DXGI_FORMAT f, UINT w, UINT h, ComPtr<ID3D11Texture2D>& t, ComPtr<ID3D11UnorderedAccessView>* uav) noexcept {
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = f; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        HRESULT hr = device_->CreateTexture2D(&d, nullptr, t.GetAddressOf());
        if (SUCCEEDED(hr) && uav) hr = device_->CreateUnorderedAccessView(t.Get(), nullptr, uav->GetAddressOf());
        return hr;
    }
    void releaseSurfaces() noexcept {
        scene_.Reset(); ui_.Reset(); uiSrv_.Reset(); depth_.Reset(); motion_.Reset(); output_.Reset(); outputSrv_.Reset();
        sceneUav_.Reset(); uiUav_.Reset(); depthUav_.Reset(); motionUav_.Reset(); width_ = height_ = 0;
    }
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3DDeviceContextState> scratch_;
    ComPtr<ID3D11ComputeShader> split_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11Buffer> params_;
    ComPtr<ID3D11RasterizerState> raster_;
    ComPtr<ID3D11Texture2D> hudless_, final_, scene_, ui_, depth_, motion_, output_;
    ComPtr<ID3D11ShaderResourceView> hudlessSrv_, finalSrv_, outputSrv_, uiSrv_;
    ComPtr<ID3D11UnorderedAccessView> sceneUav_, uiUav_, depthUav_, motionUav_;
    D3D11_TEXTURE2D_DESC hudlessDesc_{}, finalDesc_{};
    UINT width_{}, height_{};
    bool failed_{}, motionCleared_{};
};
}
