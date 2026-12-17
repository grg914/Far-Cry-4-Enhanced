// Pass 289: Frame Warp GPU split / publish on WARP (no NGX).
#include "framewarp_pass.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT W = 64, H = 36, DW = 32, DH = 18;
HRESULT texture(ID3D11Device* d, DXGI_FORMAT f, UINT w, UINT h, const void* data, UINT pitch, UINT bind, ComPtr<ID3D11Texture2D>& t) {
    D3D11_TEXTURE2D_DESC desc{}; desc.Width = w; desc.Height = h; desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = f; desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = bind;
    D3D11_SUBRESOURCE_DATA init{data, pitch, 0};
    return d->CreateTexture2D(&desc, data ? &init : nullptr, t.GetAddressOf());
}
bool readback(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* src, UINT bytesPerPixel, std::vector<unsigned char>& out) {
    D3D11_TEXTURE2D_DESC desc{}; src->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(d->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) return false;
    c->CopyResource(staging.Get(), src);
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(c->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    out.resize(size_t(desc.Width) * desc.Height * bytesPerPixel);
    for (UINT y = 0; y < desc.Height; ++y) std::memcpy(out.data() + size_t(y) * desc.Width * bytesPerPixel, static_cast<unsigned char*>(m.pData) + size_t(y) * m.RowPitch, desc.Width * bytesPerPixel);
    c->Unmap(staging.Get(), 0);
    return true;
}
bool hud(UINT x, UINT y) { return x >= 4 && x < 20 && y >= 2 && y < 10; }
// Pass 296: the HUD mask grows by fc4fw::kUiGrow pixels.
bool grown(UINT x, UINT y) { const int g = fc4fw::kUiGrow; return int(x) >= 4 - g && int(x) < 20 + g && int(y) >= 2 - g && int(y) < 10 + g; }
bool near1(unsigned char a, unsigned char b) { return a > b ? a - b <= 1 : b - a <= 1; }
}
int main() {
    ComPtr<ID3D11Device> d; ComPtr<ID3D11DeviceContext> c;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, d.GetAddressOf(), nullptr, c.GetAddressOf()))) return 77;
    // Compose output (BGRA8, as FC4's) and the final back buffer (RGBA8) with a HUD box.
    std::vector<unsigned char> bgra(W * H * 4), rgba(W * H * 4);
    for (UINT y = 0; y < H; ++y)
        for (UINT x = 0; x < W; ++x) {
            const unsigned char r = (unsigned char)(x * 3), g = (unsigned char)(y * 5), b = (unsigned char)(x + y);
            unsigned char* p = &bgra[(y * W + x) * 4]; p[0] = b; p[1] = g; p[2] = r; p[3] = 255;
            unsigned char* q = &rgba[(y * W + x) * 4];
            q[0] = hud(x, y) ? 250 : r; q[1] = hud(x, y) ? 250 : g; q[2] = hud(x, y) ? 10 : b; q[3] = 255;
            if (x == 40 && y == 20) q[0] = (unsigned char)(r + 1); // 1/255 noise: scene, not HUD
        }
    std::vector<float> depth(DW * DH);
    for (UINT i = 0; i < DW * DH; ++i) depth[i] = float(i) / float(DW * DH);
    ComPtr<ID3D11Texture2D> compose, back, depthTex, backBgra;
    if (FAILED(texture(d.Get(), DXGI_FORMAT_B8G8R8A8_UNORM, W, H, bgra.data(), W * 4, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, compose)) ||
        FAILED(texture(d.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, W, H, rgba.data(), W * 4, D3D11_BIND_RENDER_TARGET, back)) ||
        FAILED(texture(d.Get(), DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, W, H, bgra.data(), W * 4, D3D11_BIND_RENDER_TARGET, backBgra)) ||
        FAILED(texture(d.Get(), DXGI_FORMAT_R32_FLOAT, DW, DH, depth.data(), DW * 4, D3D11_BIND_SHADER_RESOURCE, depthTex))) return 2;
    ComPtr<ID3D11ShaderResourceView> depthSrv;
    if (FAILED(d->CreateShaderResourceView(depthTex.Get(), nullptr, depthSrv.GetAddressOf()))) return 3;
    fc4fw::FrameWarpPass pass;
    if (FAILED(pass.initialize(d.Get()))) return 4;
    D3D11_TEXTURE2D_DESC cd{}, bd{}, bd2{}; compose->GetDesc(&cd); back->GetDesc(&bd); backBgra->GetDesc(&bd2);
    if (!pass.captureHudless(c.Get(), compose.Get(), cd) || FAILED(pass.ensureSurfaces(W, H))) return 5;
    ComPtr<ID3D11DeviceContext1> c1; if (FAILED(c.As(&c1))) return 6;
    ComPtr<ID3DDeviceContextState> old;
    c1->SwapDeviceContextState(pass.scratch(), old.GetAddressOf());
    const HRESULT split = pass.split(c.Get(), back.Get(), bd, depthSrv.Get(), DW, DH);
    const HRESULT pub = pass.publish(c.Get(), back.Get(), bd);
    const HRESULT pub2 = pass.publish(c.Get(), backBgra.Get(), bd2);
    c1->ClearState(); c1->SwapDeviceContextState(old.Get(), nullptr);
    if (FAILED(split) || FAILED(pub) || FAILED(pub2)) { std::printf("split=0x%08lx publish=0x%08lx/0x%08lx\n", (unsigned long)split, (unsigned long)pub, (unsigned long)pub2); return 7; }
    std::vector<unsigned char> scene, ui, outBack, outBgra, motion, output; std::vector<unsigned char> depthOut;
    if (!readback(d.Get(), c.Get(), pass.scene(), 4, scene) || !readback(d.Get(), c.Get(), pass.ui(), 4, ui) ||
        !readback(d.Get(), c.Get(), pass.depth(), 4, depthOut) || !readback(d.Get(), c.Get(), pass.motion(), 4, motion) ||
        !readback(d.Get(), c.Get(), pass.output(), 4, output) || !readback(d.Get(), c.Get(), back.Get(), 4, outBack) || !readback(d.Get(), c.Get(), backBgra.Get(), 4, outBgra)) return 8;
    unsigned bad = 0;
    for (UINT y = 0; y < H; ++y)
        for (UINT x = 0; x < W; ++x) {
            const UINT i = (y * W + x) * 4;
            // Scene = compose picture in RGBA order; UI = final picture, alpha 1 on the HUD only.
            if (scene[i] != bgra[i + 2] || scene[i + 1] != bgra[i + 1] || scene[i + 2] != bgra[i] || scene[i + 3] != 255) ++bad;
            if (ui[i] != rgba[i] || ui[i + 1] != rgba[i + 1] || ui[i + 2] != rgba[i + 2] || ui[i + 3] != (grown(x, y) ? 255 : 0)) ++bad;
            float z; std::memcpy(&z, &depthOut[(y * W + x) * 4], 4);
            if (z != depth[(y / 2) * DW + x / 2]) ++bad;
            if (motion[i] || motion[i + 1] || motion[i + 2] || motion[i + 3]) ++bad;
            // NGX did not run here (output untouched): both publish paths give
            // the output texture with the HUD laid over it.
            unsigned char e[4]{output[i], output[i + 1], output[i + 2], 255};
            if (grown(x, y)) { e[0] = rgba[i]; e[1] = rgba[i + 1]; e[2] = rgba[i + 2]; }
            if (outBack[i] != e[0] || outBack[i + 1] != e[1] || outBack[i + 2] != e[2] || outBack[i + 3] != 255) ++bad;
            if (!near1(outBgra[i], e[2]) || !near1(outBgra[i + 1], e[1]) || !near1(outBgra[i + 2], e[0]) || outBgra[i + 3] != 255) ++bad;
        }
    if (bad) { std::printf("framewarp pass: %u wrong values\n", bad); return 9; }
    // Pass 304: depth >= 0.9 (the bottom rows here) is the weapon: it joins
    // the unwarped layer (grown like the HUD) and the scene under it takes
    // the colour of the nearest farther pixel, G past the weapon's edge.
    {
        const auto vm = [](int x, int y) {
            if (x < 0 || y < 0 || x >= int(W) || y >= int(H)) return false;
            // Pass 311: one mask texel of margin (3x3).
            for (int my = y / 2 - 1; my <= y / 2 + 1; ++my) for (int mx = x / 2 - 1; mx <= x / 2 + 1; ++mx) {
                const int cy = my < 0 ? 0 : my >= int(DH) ? int(DH) - 1 : my, cx = mx < 0 ? 0 : mx >= int(DW) ? int(DW) - 1 : mx;
                if (float(UINT(cy) * DW + UINT(cx)) / float(DW * DH) >= 0.9f) return true;
            }
            return false;
        };
        // The publish above wrote the back buffer: the game's final picture again.
        c->UpdateSubresource(back.Get(), 0, nullptr, rgba.data(), W * 4, 0);
        c1->SwapDeviceContextState(pass.scratch(), old.ReleaseAndGetAddressOf());
        // Pass 310: the weapon is where the depth changed (mask A != mask B).
        std::vector<float> ma(DW * DH, 0.f), mb(DW * DH, 0.f);
        for (UINT i = 0; i < DW * DH; ++i) mb[i] = float(i) / float(DW * DH) >= 0.9f ? 1.f : 0.f;
        ComPtr<ID3D11Texture2D> maTex, mbTex; ComPtr<ID3D11ShaderResourceView> maSrv, mbSrv;
        if (FAILED(texture(d.Get(), DXGI_FORMAT_R32_FLOAT, DW, DH, ma.data(), DW * 4, D3D11_BIND_SHADER_RESOURCE, maTex)) ||
            FAILED(texture(d.Get(), DXGI_FORMAT_R32_FLOAT, DW, DH, mb.data(), DW * 4, D3D11_BIND_SHADER_RESOURCE, mbTex)) ||
            FAILED(d->CreateShaderResourceView(maTex.Get(), nullptr, maSrv.GetAddressOf())) ||
            FAILED(d->CreateShaderResourceView(mbTex.Get(), nullptr, mbSrv.GetAddressOf()))) return 11;
        const HRESULT split2 = pass.split(c.Get(), back.Get(), bd, depthSrv.Get(), DW, DH, maSrv.Get(), mbSrv.Get(), DW, DH);
        c1->ClearState(); c1->SwapDeviceContextState(old.Get(), nullptr);
        if (FAILED(split2) || !readback(d.Get(), c.Get(), pass.scene(), 4, scene) || !readback(d.Get(), c.Get(), pass.ui(), 4, ui)) return 10;
        const int g = fc4fw::kUiGrow;
        unsigned vmBad = 0, inLayer = 0;
        for (int y = 0; y < int(H); ++y)
            for (int x = 0; x < int(W); ++x) {
                bool grownVm = false;
                for (int dy = -g; dy <= g; ++dy) for (int dx = -g; dx <= g; ++dx) grownVm |= vm(x + dx, y + dy);
                const UINT i = (UINT(y) * W + UINT(x)) * 4;
                const unsigned char alpha = grownVm || grown(UINT(x), UINT(y)) ? 255 : 0;
                if (ui[i + 3] != alpha || ui[i] != rgba[i] || ui[i + 1] != rgba[i + 1] || ui[i + 2] != rgba[i + 2]) ++vmBad;
                if (grownVm) ++inLayer;
                else if (scene[i] != bgra[i + 2] || scene[i + 1] != bgra[i + 1] || scene[i + 2] != bgra[i]) ++vmBad; // world untouched
            }
        // (40,35): every direction is weapon or edge except up: first pixel outside 6 up (y 29), colour from y 27.
        const UINT in = (35 * W + 40) * 4, from = (27 * W + 40) * 4;
        if (scene[in] != bgra[from + 2] || scene[in + 1] != bgra[from + 1] || scene[in + 2] != bgra[from]) ++vmBad;
        if (vmBad || !inLayer) { std::printf("framewarp weapon layer: %u wrong values (%u pixels in layer)\n", vmBad, inLayer); return 12; }
        // Reach 3 stops before the pixel 6 up: (40,35) keeps its own colour.
        c1->SwapDeviceContextState(pass.scratch(), old.ReleaseAndGetAddressOf());
        const HRESULT split3 = pass.split(c.Get(), back.Get(), bd, depthSrv.Get(), DW, DH, maSrv.Get(), mbSrv.Get(), DW, DH, 3);
        c1->ClearState(); c1->SwapDeviceContextState(old.Get(), nullptr);
        if (FAILED(split3) || !readback(d.Get(), c.Get(), pass.scene(), 4, scene)) return 13;
        if (scene[in] != bgra[in + 2] || scene[in + 1] != bgra[in + 1] || scene[in + 2] != bgra[in]) { std::printf("framewarp reach not applied\n"); return 14; }
        if (fc4fw::fillReach(0) != 48 || fc4fw::fillReach(100) != 232 || fc4fw::fillReach(1e6) != 1024 || fc4fw::fillStep(1024) != 43) { std::printf("framewarp reach math\n"); return 15; }
    }
    std::printf("warp_framewarp_pass ok\n");
    return 0;
}
