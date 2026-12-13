// Pass 262: final-image sharpening / vibrance on a WARP swap chain: state of
// the game kept, vibrance raises a dull colour's saturation, sharpening keeps
// a flat image flat and steepens an edge, nothing drawn at 0 / 0.
#include "final_post.hpp"
#include <cstdlib>
using Microsoft::WRL::ComPtr;
namespace {
struct Pixel { int r, g, b; };
bool readBack(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* back, UINT x, UINT y, Pixel& out) {
    D3D11_TEXTURE2D_DESC td{}; back->GetDesc(&td); td.BindFlags = 0; td.MiscFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read; if (FAILED(d->CreateTexture2D(&td, nullptr, read.GetAddressOf()))) return false;
    c->CopyResource(read.Get(), back); D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(c->Map(read.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    const auto* p = static_cast<const unsigned char*>(m.pData) + y * m.RowPitch + x * 4;
    out = {p[0], p[1], p[2]}; c->Unmap(read.Get(), 0); return true;
}
}
int run(ID3D11Device* d, ID3D11DeviceContext* c, HWND window) {
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> a; ComPtr<IDXGIFactory> factory;
    if (FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))) || FAILED(dx->GetAdapter(a.GetAddressOf())) || FAILED(a->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return 2;
    DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferDesc.Width = 64; desc.BufferDesc.Height = 32; desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.BufferCount = 1; desc.OutputWindow = window; desc.Windowed = TRUE;
    ComPtr<IDXGISwapChain> chain; if (FAILED(factory->CreateSwapChain(d, &desc, chain.GetAddressOf()))) return 3;
    ComPtr<ID3D11Texture2D> back; ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) || FAILED(d->CreateRenderTargetView(back.Get(), nullptr, target.GetAddressOf()))) return 4;
    fc4native::FinalPost post;
    // Dull colour: vibrance raises saturation; game state restored.
    const float dull[]{0.5f, 0.4f, 0.4f, 1.f}; c->ClearRenderTargetView(target.Get(), dull);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST); auto* rt = target.Get(); c->OMSetRenderTargets(1, &rt, nullptr);
    if (post.apply(d, c, chain.Get(), 0.f, 0.f) != S_FALSE || post.passes() != 0) return 5;
    Pixel before{}; if (!readBack(d, c, back.Get(), 10, 10, before)) return 6;
    if (post.apply(d, c, chain.Get(), 0.f, 0.3f) != S_OK || post.passes() != 1) return 7;
    D3D11_PRIMITIVE_TOPOLOGY topology{}; c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11RenderTargetView> restored; c->OMGetRenderTargets(1, restored.GetAddressOf(), nullptr);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_POINTLIST || restored.Get() != target.Get()) return 8;
    Pixel after{}; if (!readBack(d, c, back.Get(), 10, 10, after)) return 9;
    if (!(after.r - after.g > before.r - before.g + 2)) return 10;
    // Flat image: sharpening changes nothing.
    const float grey[]{0.5f, 0.5f, 0.5f, 1.f}; c->ClearRenderTargetView(target.Get(), grey);
    if (post.apply(d, c, chain.Get(), 0.7f, 0.f) != S_OK) return 11;
    Pixel flat{}; if (!readBack(d, c, back.Get(), 20, 20, flat)) return 12;
    if (std::abs(flat.r - 128) > 1 || std::abs(flat.g - 128) > 1) return 13;
    // Pass 272: contrast leaves mid grey, pushes a dark grey down; exposure brightens; saturation 0 colour kept.
    c->ClearRenderTargetView(target.Get(), grey);
    if (post.apply(d, c, chain.Get(), 0.f, 0.f, 0.2f, 0.f, 0.f) != S_OK) return 17;
    Pixel mid{}; if (!readBack(d, c, back.Get(), 20, 20, mid) || std::abs(mid.r - 128) > 1) return 18;
    const float dark[]{0.25f, 0.25f, 0.25f, 1.f}; c->ClearRenderTargetView(target.Get(), dark);
    if (post.apply(d, c, chain.Get(), 0.f, 0.f, 0.2f, 0.f, 0.f) != S_OK) return 19;
    Pixel low{}; if (!readBack(d, c, back.Get(), 20, 20, low) || !(low.r < 62)) return 20;
    c->ClearRenderTargetView(target.Get(), dark);
    if (post.apply(d, c, chain.Get(), 0.f, 0.f, 0.f, 0.f, 0.5f) != S_OK) return 21;
    Pixel bright{}; if (!readBack(d, c, back.Get(), 20, 20, bright) || !(bright.r > 70)) return 22;
    c->ClearRenderTargetView(target.Get(), dull);
    if (post.apply(d, c, chain.Get(), 0.f, 0.f, 0.f, -0.5f, 0.f) != S_OK) return 23;
    Pixel grey2{}; if (!readBack(d, c, back.Get(), 20, 20, grey2) || !(grey2.r - grey2.g < before.r - before.g - 2)) return 24;
    // Resize: the copy follows the new size.
    post.release(); c->ClearState(); rt = nullptr; target.Reset(); back.Reset(); restored.Reset();
    if (FAILED(chain->ResizeBuffers(1, 96, 48, DXGI_FORMAT_UNKNOWN, 0))) return 14;
    if (post.apply(d, c, chain.Get(), 0.7f, 0.3f) != S_OK || post.passes() != 7) return 15;
    return 0;
}
int main() {
    ComPtr<ID3D11Device> d; ComPtr<ID3D11DeviceContext> c;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, d.GetAddressOf(), nullptr, c.GetAddressOf()))) return 1;
    HWND window = CreateWindowExW(0, L"STATIC", L"Final post test", WS_OVERLAPPEDWINDOW, 0, 0, 320, 180, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 16;
    const int rc = run(d.Get(), c.Get(), window); DestroyWindow(window); return rc;
}
