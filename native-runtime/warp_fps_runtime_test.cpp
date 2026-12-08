#include "native_hooks.hpp"
#include "fps_menu_api.hpp"
#include "fps_config_api.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <wrl/client.h>
#include <thread>
#include <d3dcompiler.h>
#include <cstring>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
void WINAPI afterPresent() noexcept {}
static bool configRoundtrip(){
    namespace fs=std::filesystem;
    wchar_t tmp[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,tmp))return false;
    const auto dir=fs::path(tmp)/(L"fc4-config-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(dir))return false;
    struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{dir};
    const auto path=dir/L"Enhanced.cfg";
    const std::string original="# fixture\r\nfps_overlay=off\r\nupscaler=native\r\n";
    const std::string edited="# fixture\r\nfps_overlay=fps\r\nupscaler=native\r\n";
    {std::ofstream f(path,std::ios::binary);f<<original;if(!f)return false;}
    auto bytes=[&]{std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());};
    FC4FpsPreference p{},q{};
    if(FC4ReadFpsPreference(&p)!=S_OK||p.mode!=FC4FpsOnly)return false;
    if(FC4SaveFpsConfig(path.c_str(),p.revision,FC4FpsOnly)!=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)||bytes()!=original)return false;
    // Combined UI operation uses the exact accepted snapshot and separate
    // persistence status. The original file has off, runtime currently fps.
    UINT64 token{};
    if(FC4FpsMenuOpen(731,0,1,&token)!=S_OK)return false;
    FC4FpsMenuCommitResult commit{{999,99},E_ABORT};
    bool ok=FC4FpsMenuApplyAndSave(token,"731;0,",6,path.c_str(),FC4FpsOff,&commit)==E_INVALIDARG&&
        commit.accepted.revision==999&&commit.persistence==E_ABORT&&bytes()==original&&
        FC4FpsMenuApplyAndSave(token,"731;1,",6,path.c_str(),FC4FpsOnly,&commit)==S_FALSE&&
        commit.accepted.revision==p.revision&&commit.accepted.mode==FC4FpsOnly&&
        commit.persistence==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&bytes()==original&&
        FC4FpsMenuApplyAndSave(token,"731;1,",6,path.c_str(),FC4FpsOff,&commit)==S_OK&&
        commit.persistence==S_OK&&bytes()==edited;
    // A genuine change applies even if disk expectation is stale; retry
    // same payload, with the correct disk mode, does not change revision.
    ok=ok&&FC4FpsMenuChange(token,731,0)==S_OK&&
        FC4FpsMenuApplyAndSave(token,"731;0,",6,path.c_str(),FC4FpsOff,&commit)==S_FALSE&&
        commit.accepted.mode==FC4FpsOff&&commit.persistence==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&bytes()==edited;
    const UINT64 acceptedOff=commit.accepted.revision;
    ok=ok&&FC4FpsMenuApplyAndSave(token,"731;0,",6,path.c_str(),FC4FpsOnly,&commit)==S_OK&&
        commit.accepted.revision==acceptedOff&&bytes()==original&&
        FC4FpsMenuChange(token,731,1)==S_OK&&
        FC4FpsMenuApplyAndSave(token,"731;1,",6,path.c_str(),FC4FpsOff,&commit)==S_OK&&
        commit.accepted.mode==FC4FpsOnly&&bytes()==edited;
    if(FC4FpsMenuClose(token)!=S_OK||!ok)return false;
    if(FC4ReadFpsPreference(&p)!=S_OK||p.revision!=commit.accepted.revision)return false;
    if(FC4RequestFpsOverlayMode(FC4FpsOff)!=S_OK||FC4ReadFpsPreference(&q)!=S_OK||
       FC4LoadFpsConfig(path.c_str(),p.revision,&p)!=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))return false;
    if(FC4LoadFpsConfig(path.c_str(),q.revision,&p)!=S_OK||p.mode!=FC4FpsOnly)return false;
    if(FC4SaveFpsConfig(path.c_str(),p.revision,FC4FpsOnly)!=S_OK||bytes()!=edited)return false;
    {std::ofstream f(path,std::ios::binary|std::ios::trunc);f<<"fps_overlay=fps_latency\n";if(!f)return false;}
    if(FC4SaveFpsConfig(path.c_str(),p.revision,FC4FpsOnly)!=HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)||
       FC4LoadFpsConfig(path.c_str(),p.revision,&q)!=HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)||
       bytes()!="fps_overlay=fps_latency\n")return false;
    return true;
}
int exercise(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,bool minimal){
    FC4FpsOverlayState state{};
    UINT64 unavailable=0;
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED||
       FC4FpsMenuOpen(731,10,20,&unavailable)!=E_FAIL||unavailable)return 3;
    if(minimal){
        BOOL retained=TRUE;
        if(FC4StartPresentationOnlyTracked(d,c,nullptr,&retained)||retained)return 17;
        if(!FC4StartPresentationOnlyTracked(d,c,chain,&retained)||!retained||!FC4PresentWatching())return 4;
        retained=TRUE;
        if(FC4StartPresentationOnlyTracked(d,c,chain,&retained)||retained||!FC4PresentWatching())return 29;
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
        UINT64 token{},next{};FC4FpsMenuView view{};
        // Fixture indices are NOT native game option IDs.
        if(FC4FpsMenuOpen(731,10,20,&token)!=S_OK||!token)return;
        HRESULT foreign=E_FAIL;
        std::thread other([&]{foreign=FC4FpsMenuChange(token,731,20);});
        other.join();
        request=foreign==RPC_E_WRONG_THREAD&&
            FC4FpsMenuOpen(731,10,20,&next)==HRESULT_FROM_WIN32(ERROR_BUSY)&&!next&&
            FC4FpsMenuRead(token,&view)==S_OK&&view.value==10&&!view.dirty&&
            FC4FpsMenuChange(token,731,20)==S_OK&&
            FC4FpsMenuApply(token,"732;20,",7)==E_INVALIDARG&&
            FC4FpsMenuReset(token)==S_OK&&FC4FpsMenuRead(token,&view)==S_OK&&!view.dirty&&
            FC4FpsMenuChange(token,731,20)==S_OK&&
            FC4FpsMenuApply(token,"731;20,",7)==S_OK&&
            FC4FpsMenuRead(token,&view)==S_OK&&!view.dirty;
        if(FC4FpsMenuClose(token)!=S_OK){request=false;return;}
        if(FC4FpsMenuOpen(731,10,20,&next)!=S_OK){request=false;return;}
        request=request&&next>token&&FC4FpsMenuChange(token,731,10)==E_HANDLE&&
            FC4FpsMenuRead(next,&view)==S_OK&&view.value==20&&!view.dirty;
        if(FC4FpsMenuClose(next)!=S_OK){request=false;return;}
        // Real ABI mapping used by the AS2-compatible adapter: selector
        // positions 0/1, isolated host row ID (not a Dunia option number).
        UINT64 selector{};
        if(FC4FpsMenuOpen(731,0,1,&selector)!=S_OK){request=false;return;}
        request=request&&FC4FpsMenuRead(selector,&view)==S_OK&&view.value==1&&
            FC4FpsMenuChange(selector,731,2)==E_INVALIDARG&&
            FC4FpsMenuChange(selector,731,0)==S_OK&&
            FC4FpsMenuApply(selector,"731;0,",6)==S_OK&&
            FC4FpsMenuRead(selector,&view)==S_OK&&view.value==0&&!view.dirty&&
            FC4FpsMenuChange(selector,731,1)==S_OK&&
            FC4FpsMenuApply(selector,"731;1,",6)==S_OK&&
            FC4FpsMenuRead(selector,&view)==S_OK&&view.value==1&&!view.dirty;
        if(FC4FpsMenuClose(selector)!=S_OK)request=false;
    });
    ui.join();
    if(!request||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.requestedMode!=FC4FpsOnly||state.lastProcessedMode!=FC4FpsOff||
       state.lastDrawAndPresent!=E_PENDING)return 8;
    if(FC4RequestFpsOverlayMode(3)!=E_INVALIDARG||
       FC4CompareRequestFpsOverlayMode(3,0)!=E_INVALIDARG||
       FC4CompareRequestFpsOverlayMode(FC4FpsOff,FC4FpsDiagnosticFrameTime)!=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)||
       FC4ReadFpsOverlayState(&state)!=S_OK||state.requestedMode!=FC4FpsOnly)return 9;
    if(!configRoundtrip())return 29;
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
