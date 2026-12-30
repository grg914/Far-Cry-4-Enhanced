// Pass 269: Direct3D 12 presentation of a D3D11 picture (WARP). Checks the
// HDR curve, then presents SDR and HDR (forced) frames through our chain with
// compose copies given; skipped where WARP cannot share fences/textures
// between D3D11 and D3D12. The game's context state must survive.
#include "dx12_present.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <cstring>
using Microsoft::WRL::ComPtr;
namespace {
int curveChecks() {
    using namespace fc4native;
    if(!dx12CompositionFallback(E_ACCESSDENIED,false)||dx12CompositionFallback(E_ACCESSDENIED,true)||
       !dx12CompositionFallback(DXGI_ERROR_ACCESS_DENIED,false)||!dx12CompositionFallback(DXGI_ERROR_INVALID_CALL,false)||
       dx12CompositionFallback(DXGI_ERROR_DEVICE_REMOVED,false)||
       dx12CompositionFallback(E_INVALIDARG,false)||dx12CompositionFallback(S_OK,false))return 39;
    if(!dx12FramePresented(S_OK)||dx12FramePresented(S_FALSE)||
       dx12FramePresented(DXGI_STATUS_OCCLUDED)||dx12FramePresented(DXGI_ERROR_DEVICE_REMOVED))return 54;
    if(presenterFenceReached(UINT64_MAX,1)||presenterFenceReached(4,5)||
       !presenterFenceReached(5,5)||!presenterFenceReached(6,5))return 40;
    // Test exact producer stamp before any optional WARP interop skip.
    HdrSourceStamp stamp;int a{},b{};
    if(stamp.matches(&a,0)||stamp.finish(&a,0,true))return 29;
    stamp.begin(&a,0);
    if(stamp.matches(&a,0)||!stamp.finish(&a,0,true)||!stamp.matches(&a,0)||
       stamp.matches(&b,0)||stamp.matches(&a,1))return 30;
    stamp.begin(&a,1);
    if(stamp.matches(&a,0)||stamp.finish(&a,1,false)||stamp.matches(&a,1))return 31;
    stamp.begin(&a,2);
    if(stamp.finish(&b,2,true)||stamp.matches(&a,2))return 32;
    stamp.begin(&a,3);
    if(stamp.finish(&a,4,true)||stamp.matches(&a,3))return 33;
    stamp.begin(&a,4);
    if(!stamp.finish(&a,4,true))return 34;
    stamp.clear();if(stamp.matches(&a,4))return 35;
    stamp.begin(nullptr,5);if(stamp.finish(nullptr,5,true))return 36;
    int compose{},back{},other{};stamp.begin(&a,7);if(!stamp.finish(&a,7,true))return 37;
    const auto candidate=[&](const void* chain,std::uint64_t frame,const void* src,const void* dst,unsigned w,unsigned h,bool join,bool overwrite){
        return hdrFinalReferenceCandidate(stamp,chain,frame,&compose,src,dst,&back,32,16,w,h,join,overwrite);
    };
    if(!candidate(&a,7,&compose,&back,64,32,true,true)||candidate(&b,7,&compose,&back,64,32,true,true)||
       candidate(&a,8,&compose,&back,64,32,true,true)||candidate(&a,7,&other,&back,64,32,true,true)||
       candidate(&a,7,&compose,&other,64,32,true,true)||candidate(&a,7,&compose,&back,32,16,true,true)||
       candidate(&a,7,&compose,&back,64,8,true,true)||candidate(&a,7,&compose,&back,64,32,false,true)||
       candidate(&a,7,&compose,&back,64,32,true,false))return 38;
    if (std::fabs(hdrCurve(1.f) - 0.7027f) > 1e-3f || hdrCurve(0.f) != 0.f || hdrCurve(100.f) != 1.f) return 20;
    if (hdrGain(0.5f, 1.f, 2.f) != 1.f || hdrShoulder(0.8f, 1.f, 2.f) != hdrCurve(0.8f)) return 21;  // below the knee: game's picture
    float last = hdrShoulder(1.f, 1.f, 2.f);
    for (float y = 1.25f; y < 30.f; y *= 1.5f) {                                                     // rising, never past the peak (float rounds to it far above)
        const float h = hdrShoulder(y, 1.f, 2.f);
        if (!(h > last) || h >= 2.f) return 22;
        last = h;
    }
    if (!(hdrShoulder(50.f, 1.f, 2.f) > 1.9f) || !(hdrGain(4.f, 1.f, 2.f) > 1.f)) return 23;
    if (std::fabs(hdrShoulder(1.001f, 1.f, 2.f) - hdrCurve(1.001f)) > 1e-3f) return 24;              // continuous at the knee
    if (hdrGain(8.f, 1.f, 0.5f) != 1.f) return 25;                                                   // peak below the curve: unchanged
    return 0;
}
ComPtr<ID3D11ShaderResourceView> view(ID3D11Device* d, DXGI_FORMAT f, UINT w, UINT h, const float* colour) {
    D3D11_TEXTURE2D_DESC td{}; td.Width = w; td.Height = h; td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1; td.Format = f;
    td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> t; ComPtr<ID3D11ShaderResourceView> v; ComPtr<ID3D11RenderTargetView> r;
    if (FAILED(d->CreateTexture2D(&td, nullptr, t.GetAddressOf())) || FAILED(d->CreateShaderResourceView(t.Get(), nullptr, v.GetAddressOf())) ||
        FAILED(d->CreateRenderTargetView(t.Get(), nullptr, r.GetAddressOf()))) return {};
    ComPtr<ID3D11DeviceContext> c; d->GetImmediateContext(c.GetAddressOf()); c->ClearRenderTargetView(r.Get(), colour);
    return v;
}
}
int run(ID3D11Device* d, ID3D11DeviceContext* c, HWND window) {
    if (const int rc = curveChecks()) return rc;
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> a; ComPtr<IDXGIFactory> factory;
    if (FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))) || FAILED(dx->GetAdapter(a.GetAddressOf())) || FAILED(a->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return 2;
    DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferDesc.Width = 64; desc.BufferDesc.Height = 32; desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.BufferCount = 1; desc.OutputWindow = window; desc.Windowed = TRUE;
    ComPtr<IDXGISwapChain> game; if (FAILED(factory->CreateSwapChain(d, &desc, game.GetAddressOf()))) return 3;
    ComPtr<ID3D11Texture2D> back; ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(game->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) || FAILED(d->CreateRenderTargetView(back.Get(), nullptr, target.GetAddressOf()))) return 4;
    const float grey[]{0.5f, 0.5f, 0.5f, 1.f}; c->ClearRenderTargetView(target.Get(), grey);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST); auto* rt = target.Get(); c->OMSetRenderTargets(1, &rt, nullptr);
    fc4native::Dx12Presenter presenter;
    fc4native::DisplayOptions sdr{};
    if(presenter.present(game.Get(),d,c,0,DXGI_PRESENT_TEST,sdr,nullptr)!=S_FALSE||
       presenter.present(game.Get(),d,c,0,DXGI_PRESENT_DO_NOT_WAIT,sdr,nullptr)!=S_FALSE||presenter.running())return 44;
    HRESULT hr = presenter.present(game.Get(), d, c, 0, 0, sdr, nullptr);
    if (hr == S_FALSE) {
        const char* why = presenter.reason();
        std::printf("warp_dx12_present_test skipped: %s\n", why);
        // Only reasons a WARP machine can give; a refused game chain would be a bug.
        static const char* const allowed[]{"no_d3d11_4", "no_factory5", "no_d3d12", "queue", "shared_fence", "shared_texture", "swap_chain", "composition_chain", "buffers"};
        for (const char* r : allowed) if (!std::strcmp(why, r)) return 77;
        return 5;
    }
    if (FAILED(hr) || !presenter.running()) return 6;
#ifdef FC4_TEST_HWND_DENIED
    if(presenter.initialSwapChainResult()!=E_ACCESSDENIED)return 45;
    presenter.suspend();
    if(!SetWindowPos(window,nullptr,0,0,63,32,SWP_NOMOVE|SWP_NOZORDER)||
       presenter.present(game.Get(),d,c,0,0,sdr,nullptr)!=S_FALSE||
       !SetWindowPos(window,nullptr,0,0,64,32,SWP_NOMOVE|SWP_NOZORDER))return 46;
#endif
    for (int i = 0; i < 3; ++i) if (FAILED(presenter.present(game.Get(), d, c, 1, 0, sdr, nullptr))) return 7;
    auto st = presenter.stats();
#ifdef FC4_TEST_HWND_DENIED
    if(!st.composition||st.tearing)return 47;
#endif
    if(st.samples && (st.maxMs+1e-6<st.copyMs || st.waitMs+st.swapMs>st.copyMs+1e-6))return 41;
    if(presenter.stats().samples)return 42;
    if (presenter.hdrActive() || st.frames != 4 || st.width != 64 || st.height != 32 || st.format != DXGI_FORMAT_B8G8R8A8_UNORM || st.hdrFrames) return 8;
    D3D11_PRIMITIVE_TOPOLOGY topology{}; c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11RenderTargetView> restored; c->OMGetRenderTargets(1, restored.GetAddressOf(), nullptr);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_POINTLIST || restored.Get() != target.Get()) return 9;
    // HDR (forced): FP16 chain, compose copies given -> expanded frames.
    const float bright[]{4.f, 4.f, 4.f, 1.f}, none[]{0.f, 0.f, 0.f, 0.f}, enc[]{0.5f, 0.5f, 0.5f, 1.f};
    auto scene = view(d, DXGI_FORMAT_R16G16B16A16_FLOAT, 64, 32, bright), bloom = view(d, DXGI_FORMAT_R11G11B10_FLOAT, 16, 8, none),
         sdrRef = view(d, DXGI_FORMAT_B8G8R8A8_UNORM, 64, 32, enc);
    if (!scene || !bloom || !sdrRef) return 10;
    fc4native::DisplayOptions hdr{}; hdr.hdr = true; hdr.assumeHdrDisplay = true; hdr.paperNits = 200.f; hdr.peakNits = 400.f;
    fc4native::HdrSources src{scene.Get(), bloom.Get(), sdrRef.Get()};
    if (presenter.present(game.Get(), d, c, 0, 0, hdr, &src)!=S_OK) return 11;
#ifdef FC4_TEST_HWND_DENIED
    float expanded{},paper{};
    if(!presenter.readHdrSample(expanded))return 49;
#endif
    if (presenter.present(game.Get(), d, c, 0, 0, hdr, nullptr)!=S_OK) return 11;
#ifdef FC4_TEST_HWND_DENIED
    if(!presenter.readHdrSample(paper)||std::abs(paper-0.54f)>0.015f||
       std::abs(expanded-paper*fc4native::hdrGain(4.f,1.f,2.f))>0.005f)return 50;
#endif
    st = presenter.stats();
    if (!presenter.hdrActive() || st.format != DXGI_FORMAT_R16G16B16A16_FLOAT || st.hdrFrames != 2 || st.expandedFrames != 1 || st.paperNits != 200.f || st.peakNits != 400.f) return 12;
    c->IAGetPrimitiveTopology(&topology); restored.Reset(); c->OMGetRenderTargets(1, restored.GetAddressOf(), nullptr);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_POINTLIST || restored.Get() != target.Get()) return 13;
    // Engine-sized SDR compose cannot serve as an output-sized HUD reference.
    auto smallRef = view(d, DXGI_FORMAT_B8G8R8A8_UNORM, 32, 16, enc);
    if (!smallRef) return 26;
    fc4native::HdrSources invalid{scene.Get(), bloom.Get(), smallRef.Get()};
    if (presenter.present(game.Get(), d, c, 0, 0, hdr, &invalid) != S_OK) return 27;
    st = presenter.stats();
    if (st.hdrFrames != 3 || st.expandedFrames != 1) return 28;
    unsigned expectedFrames=8;
#ifdef FC4_TEST_HWND_DENIED
    float sample{};
    if(!presenter.readHdrSample(sample)||sample!=paper)return 51;
    // Two code values blend half the gain. Four are fully protected.
    for(unsigned i:{2u,4u}){
        const float level=(128.f+i)/255.f,edge[]{level,level,level,1.f};
        auto reference=view(d,DXGI_FORMAT_B8G8R8A8_UNORM,64,32,edge);
        src.sdr=reference.Get();
        if(!reference||presenter.present(game.Get(),d,c,0,0,hdr,&src)!=S_OK||
           !presenter.readHdrSample(sample)||std::abs(sample-(i==2?(expanded+paper)*.5f:paper))>.005f)return 52;
        ++expectedFrames;
    }
    src.sdr=sdrRef.Get();src.scene=sdrRef.Get(); // invalid linear source
    if(presenter.present(game.Get(),d,c,0,0,hdr,&src)!=S_OK||!presenter.readHdrSample(sample)||sample!=paper)return 53;
    ++expectedFrames;
#endif
    // Game resize: our chain follows; back to SDR.
    c->ClearState(); rt = nullptr; target.Reset(); back.Reset(); restored.Reset();
    if(!SetWindowPos(window,nullptr,0,0,96,48,SWP_NOMOVE|SWP_NOZORDER))return 48;
    if (FAILED(game->ResizeBuffers(1, 96, 48, DXGI_FORMAT_UNKNOWN, 0))) return 14;
    if (FAILED(presenter.present(game.Get(), d, c, 0, 0, sdr, nullptr))) return 15;
    st = presenter.stats();
    if (st.width != 96 || st.height != 48 || st.format != DXGI_FORMAT_B8G8R8A8_UNORM || st.frames != expectedFrames) return 16;
    std::printf("warp_dx12_present_test passed (tearing=%d)\n", st.tearing ? 1 : 0);
    return 0;
}
int main() {
    ComPtr<ID3D11Device> d; ComPtr<ID3D11DeviceContext> c;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, d.GetAddressOf(), nullptr, c.GetAddressOf()))) return 1;
    HWND window = CreateWindowExW(0, L"STATIC", L"DX12 present test", WS_POPUP, 0, 0, 64, 32, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 17;
    const int rc = run(d.Get(), c.Get(), window); DestroyWindow(window);
    if (rc) std::printf("warp_dx12_present_test failed: %d\n", rc);
    return rc;
}
