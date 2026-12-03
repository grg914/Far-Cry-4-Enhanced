#include "native_hooks.hpp"
#include "fps_menu_session.hpp"
#include <wrl/client.h>
#include <thread>
#include <d3dcompiler.h>
#include <cstring>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
void WINAPI afterPresent() noexcept {}
static bool readMenuFps(void*,fc4native::FpsMenuSession::Snapshot& snap) noexcept {
    FC4FpsPreference state{};
    if(FC4ReadFpsPreference(&state)!=S_OK)return false;
    snap={state.revision,state.mode};return true;
}
static fc4native::FpsMenuSession::Result requestMenuFps(void*,std::uint64_t expected,std::uint32_t mode,fc4native::FpsMenuSession::Snapshot& snap) noexcept {
    using R=fc4native::FpsMenuSession::Result;
    FC4FpsPreference applied{};
    const auto hr=FC4CompareFpsPreference(expected,mode,&applied);
    if(hr==S_OK){snap={applied.revision,applied.mode};return R::ok;}
    if(hr==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))return R::stale;
    return R::backendFailure;
}
int exercise(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,bool minimal){
    FC4FpsOverlayState state{};
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED)return 3;
    if(minimal){
        if(FC4StartPresentationOnly(d,c,nullptr))return 17;
        if(!FC4StartPresentationOnly(d,c,chain)||!FC4PresentWatching())return 4;
        if(FC4Start(d,c,discard)||FC4EnablePresentObserver(afterPresent)||
           FC4EnableRenderDiscovery()||FC4SetObservationEnabled(TRUE)||
           FC4ArmCamera()!=E_INVALIDARG||FC4ArmConstants()!=E_INVALIDARG)return 18;
        FC4ShaderStats stats{};
        if(FC4ReadShaderStats(&stats))return 19;
        const char shader[]="float4 main():SV_Target{return float4(1,0,0,1);}";
        ComPtr<ID3DBlob> bytes;ComPtr<ID3D11PixelShader> ps;
        if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,bytes.GetAddressOf(),nullptr))||
           FAILED(d->CreatePixelShader(bytes->GetBufferPointer(),bytes->GetBufferSize(),nullptr,ps.GetAddressOf())))return 20;
        c->PSSetShader(ps.Get(),nullptr,0);
        if(FC4CreatedShaders()!=0)return 21;
    }else{
        if(!FC4Start(d,c,discard))return 4;
        if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED)return 5;
        if(!FC4EnablePresentObserver(afterPresent)||!FC4AdoptSwapChain(chain)||!FC4PresentWatching())return 6;
    }
    if(FC4ReadFpsOverlayState(&state)!=S_OK||state.requestedMode!=FC4FpsOff||
       state.lastDrawAndPresent!=E_PENDING)return 7;
    bool request=false;
    std::thread ui([&]{
        using Session=fc4native::FpsMenuSession;using R=Session::Result;
        Session menu;Session::View view{};
        // Fixture indices are NOT native game option IDs.
        request=menu.open({731,10,20},{nullptr,readMenuFps,requestMenuFps})==R::ok&&
            menu.view(view)==R::ok&&view.value==10&&
            menu.change(731,20)==R::ok&&menu.apply("732;20,")==R::invalid&&
            menu.apply("731;20,")==R::ok&&menu.view(view)==R::ok&&!view.dirty;
        menu.close();
    });
    ui.join();
    if(!request||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.requestedMode!=FC4FpsOnly||state.lastProcessedMode!=FC4FpsOff||
       state.lastDrawAndPresent!=E_PENDING)return 8;
    if(FC4RequestFpsOverlayMode(3)!=E_INVALIDARG||
       FC4CompareRequestFpsOverlayMode(3,0)!=E_INVALIDARG||
       FC4CompareRequestFpsOverlayMode(FC4FpsOff,FC4FpsDiagnosticFrameTime)!=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)||
       FC4ReadFpsOverlayState(&state)!=S_OK||state.requestedMode!=FC4FpsOnly)return 9;
    FC4FpsPreference pref{},changed{};
    if(FC4ReadFpsPreference(&pref)!=S_OK||
       FC4RequestFpsOverlayMode(FC4FpsOff)!=S_OK||
       FC4RequestFpsOverlayMode(FC4FpsOnly)!=S_OK||
       FC4CompareFpsPreference(pref.revision,FC4FpsOff,&changed)!=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)||
       FC4ReadFpsPreference(&changed)!=S_OK||changed.mode!=FC4FpsOnly||changed.revision<=pref.revision)return 24;
    pref=changed;
    if(FC4CompareFpsPreference(pref.revision,FC4FpsOnly,&changed)!=S_OK||changed.revision!=pref.revision)return 25;
    if(chain->Present(0,DXGI_PRESENT_TEST)!=S_OK||
       FC4ReadFpsOverlayState(&state)!=S_OK||state.lastDrawAndPresent!=E_PENDING)return 10;
    if(chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOnly||state.lastDrawAndPresent!=S_OK)return 11;
    if(FC4RequestFpsOverlayMode(FC4FpsDiagnosticFrameTime)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsDiagnosticFrameTime||state.lastDrawAndPresent!=S_OK)return 12;
    if(FC4RequestFpsOverlayMode(FC4FpsOff)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOff||state.lastDrawAndPresent!=S_FALSE)return 13;
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOnly||state.lastDrawAndPresent!=S_OK)return 14;
    return 0;
}
int main(int argc,char** argv){
    const bool minimal=argc>1&&std::strcmp(argv[1],"minimal")==0;
    SetEnvironmentVariableW(L"FC4_ENHANCED_FPS",nullptr);
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 FPS runtime setting",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        0,0,400,280,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 1;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=320;desc.BufferDesc.Height=180;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;
    desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    if(FAILED(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf())))return 2;
    const int result=exercise(d.Get(),c.Get(),chain.Get(),minimal);
    FC4FpsPreference old{};
    if(!result&&FC4ReadFpsPreference(&old)!=S_OK)return 26;
    c->ClearState();
    if(!FC4Stop())return 15;
    FC4FpsOverlayState state{};
    if(FC4ReadFpsOverlayState(&state)!=E_UNEXPECTED||
       FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED||
       FC4CompareRequestFpsOverlayMode(FC4FpsOff,FC4FpsOnly)!=E_UNEXPECTED)return 16;
    // After minimal stop, the complete diagnostic session must still attach.
    if(!result&&minimal){
        if(!FC4Start(d.Get(),c.Get(),discard))return 22;
        FC4ShaderStats stats{};
        const bool readable=FC4ReadShaderStats(&stats)!=FALSE;
        if(!FC4Stop()||!readable)return 23;
    }
    if(!result){
        if(!FC4StartPresentationOnly(d.Get(),c.Get(),chain.Get()))return 27;
        FC4FpsPreference next{};
        const bool ok=FC4ReadFpsPreference(&next)==S_OK&&next.revision>old.revision&&
            FC4CompareFpsPreference(old.revision,FC4FpsOnly,&next)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&
            FC4ReadFpsPreference(&next)==S_OK&&next.mode==FC4FpsOff;
        if(!FC4Stop()||!ok)return 28;
    }
    chain.Reset();DestroyWindow(window);
    return result;
}
