#include "final_post.hpp"
#include <d3dcompiler.h>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
constexpr char vertex[] = R"(
float4 main(uint i : SV_VertexID) : SV_Position { float2 uv = float2((i << 1) & 2, i & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }
)";
// Same idea as the runtime's pass on the DLSS output (centre pushed away from
// its 4 neighbours, less where the contrast is already high, kept inside their
// min/max; saturation raised most on dull colours), on display values here.
// Float back buffers (HDR / scRGB) are squashed first so highlights get no halo.
// Pass 272: then exposure, contrast around mid grey (0.5 of display values) and
// saturation around the luminance.
constexpr char pixel[] = R"(
Texture2D<float4> Src : register(t0);
cbuffer Post : register(b0) { float Sharpen, Vibrance; uint W, H; uint Hdr; float Contrast, Saturation, Exposure; };
float3 squash(float3 x) { x = max(x, 0); return Hdr ? x / (1 + x) : saturate(x); }
float3 expand(float3 r) { if (!Hdr) return r; r = min(r, 0.9995); return r / (1 - r); }
float4 main(float4 pos : SV_Position) : SV_Target {
    int2 p = int2(pos.xy), m = int2(W - 1, H - 1);
    float4 c4 = Src.Load(int3(p, 0));
    float3 c = squash(c4.rgb);
    if (Sharpen > 0) {
        float3 n = squash(Src.Load(int3(clamp(p + int2(0, -1), 0, m), 0)).rgb), s = squash(Src.Load(int3(clamp(p + int2(0, 1), 0, m), 0)).rgb);
        float3 w = squash(Src.Load(int3(clamp(p + int2(-1, 0), 0, m), 0)).rgb), e = squash(Src.Load(int3(clamp(p + int2(1, 0), 0, m), 0)).rgb);
        float3 lo = min(c, min(min(n, s), min(w, e))), hi = max(c, max(max(n, s), max(w, e)));
        float3 room = saturate(min(lo, 1 - hi) / max(hi, 1e-4));
        c = clamp(c + (4 * c - n - s - w - e) * 0.25 * Sharpen * sqrt(room), lo, hi);
    }
    if (Exposure != 0) c = Hdr ? squash(expand(c) * exp2(Exposure)) : saturate(c * exp2(Exposure / 2.2));
    // Pass 284: in HDR (compressed values) a straight line pushes highlights to
    // ~1, i.e. x100 once expanded: the slope fades to 1 at both ends instead.
    if (Contrast != 0) c = Hdr ? saturate(c + 2 * Contrast * (c - 0.5) * (c > 0.5 ? 1 - c : c)) : saturate(0.5 + (c - 0.5) * (1 + Contrast));
    float top = max(c.r, max(c.g, c.b));
    if (Vibrance > 0) {
        float l = dot(c, float3(0.2126, 0.7152, 0.0722));
        float sat = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
        c = saturate(l + (c - l) * (1 + Vibrance * (1 - sat)));
    }
    if (Saturation != 0) {
        float l = dot(c, float3(0.2126, 0.7152, 0.0722));
        c = saturate(l + (c - l) * (1 + Saturation));
    }
    if (Hdr) { float t = top / (1 - min(top, 0.9995)) * 1.25; c = min(c, t / (1 + t)); } // Pass 284: +25% max on the brightest channel
    return float4(expand(c), c4.a);
}
)";
struct Restore {
    ID3D11DeviceContext1* ctx; ComPtr<ID3DDeviceContextState> old;
    Restore(ID3D11DeviceContext1* c, ID3DDeviceContextState* s) : ctx(c) { ctx->SwapDeviceContextState(s, old.GetAddressOf()); }
    ~Restore() { ctx->ClearState(); ctx->SwapDeviceContextState(old.Get(), nullptr); }
};
}
bool FinalPost::supported(DXGI_FORMAT f) noexcept {
    switch (f) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R16G16B16A16_FLOAT: return true;
    default: return false;
    }
}
HRESULT FinalPost::initialize(ID3D11Device* d) noexcept {
    if (device_ && device_.Get() != d) return E_INVALIDARG;
    if (attempted_) return failed_ ? E_FAIL : S_OK;
    attempted_ = failed_ = true;
    ComPtr<ID3D11Device1> d1; if (FAILED(d->QueryInterface(IID_PPV_ARGS(d1.GetAddressOf())))) return E_NOINTERFACE;
    auto level = d->GetFeatureLevel(); if (level < D3D_FEATURE_LEVEL_11_0) return E_NOTIMPL;
    HRESULT hr = d1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, scratch_.GetAddressOf());
    if (FAILED(hr)) return hr;
    ComPtr<ID3DBlob> v, p;
    if (FAILED(hr = D3DCompile(vertex, sizeof(vertex) - 1, "fc4_final_post_vs", nullptr, nullptr, "main", "vs_5_0", 0, 0, v.GetAddressOf(), nullptr)) ||
        FAILED(hr = D3DCompile(pixel, sizeof(pixel) - 1, "fc4_final_post_ps", nullptr, nullptr, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, p.GetAddressOf(), nullptr)) ||
        FAILED(hr = d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, vs_.GetAddressOf())) ||
        FAILED(hr = d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, ps_.GetAddressOf())))
        return hr;
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(hr = d->CreateBuffer(&bd, nullptr, params_.GetAddressOf()))) return hr;
    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    if (FAILED(hr = d->CreateRasterizerState(&rd, raster_.GetAddressOf()))) return hr;
    device_ = d; failed_ = false; return S_OK;
}
HRESULT FinalPost::apply(ID3D11Device* d, ID3D11DeviceContext* c, IDXGISwapChain* chain, float sharpen, float vibrance,
    float contrast, float saturation, float exposureEv) noexcept {
    if (sharpen <= 0.f && vibrance <= 0.f && contrast == 0.f && saturation == 0.f && exposureEv == 0.f) return S_FALSE;
    if (!d || !c || !chain || c->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return E_INVALIDARG;
    if (device_ && device_.Get() != d) return E_INVALIDARG;
    if (failed_) return S_FALSE;
    ComPtr<ID3D11DeviceContext1> ctx; if (FAILED(c->QueryInterface(IID_PPV_ARGS(ctx.GetAddressOf())))) return E_NOINTERFACE;
    ComPtr<ID3D11Texture2D> back; if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return S_FALSE;
    ComPtr<ID3D11Device> owner; back->GetDevice(owner.GetAddressOf()); if (owner.Get() != d) return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC td{}; back->GetDesc(&td);
    if (td.ArraySize != 1 || td.MipLevels != 1 || td.SampleDesc.Count != 1 || !supported(td.Format) || td.Width < 2 || td.Height < 2) return S_FALSE;
    HRESULT hr = initialize(d); if (FAILED(hr)) return hr;
    if (!copy_ || copyDesc_.Width != td.Width || copyDesc_.Height != td.Height || copyDesc_.Format != td.Format) {
        release();
        D3D11_TEXTURE2D_DESC cd{}; cd.Width = td.Width; cd.Height = td.Height; cd.MipLevels = cd.ArraySize = cd.SampleDesc.Count = 1;
        cd.Format = td.Format; cd.Usage = D3D11_USAGE_DEFAULT; cd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(hr = d->CreateTexture2D(&cd, nullptr, copy_.GetAddressOf())) ||
            FAILED(hr = d->CreateShaderResourceView(copy_.Get(), nullptr, srv_.GetAddressOf()))) { release(); return hr; }
        copyDesc_ = td;
    }
    ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(hr = d->CreateRenderTargetView(back.Get(), nullptr, target.GetAddressOf()))) return hr;
    struct alignas(16) Params { float sharpen, vibrance; UINT w, h, hdr; float contrast, saturation, exposure; } p{sharpen, vibrance, td.Width, td.Height,
        td.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 1u : 0u, contrast, saturation, exposureEv};
    Restore restore(ctx.Get(), scratch_.Get()); ctx->ClearState();
    ctx->CopyResource(copy_.Get(), back.Get());
    ctx->UpdateSubresource(params_.Get(), 0, nullptr, &p, 0, 0);
    D3D11_VIEWPORT vp{0, 0, float(td.Width), float(td.Height), 0, 1};
    ctx->RSSetViewports(1, &vp); ctx->RSSetState(raster_.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs_.Get(), nullptr, 0); ctx->PSSetShader(ps_.Get(), nullptr, 0);
    ID3D11ShaderResourceView* srv = srv_.Get(); ctx->PSSetShaderResources(0, 1, &srv);
    ID3D11Buffer* cb = params_.Get(); ctx->PSSetConstantBuffers(0, 1, &cb);
    ID3D11RenderTargetView* rtv = target.Get(); ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->Draw(3, 0);
    ++passes_;
    return S_OK;
}
}
