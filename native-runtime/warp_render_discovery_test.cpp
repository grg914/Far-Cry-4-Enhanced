#include "native_hooks.hpp"
#include <wrl/client.h>
#include <thread>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <cstdio>
#include "startup_identity.hpp"
#include "txaa_call_trace.hpp"
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
std::atomic<unsigned> callbacks{0};
void WINAPI presented() noexcept {++callbacks;}
// Exercise the actual detour, not only PassTrace's metadata recorder.
// Resolve a uniform MSAA target and read every pixel from the destination.
bool verifyResolve(ID3D11Device* d,ID3D11DeviceContext* c){
    D3D11_TEXTURE2D_DESC td{};td.Width=td.Height=16;td.MipLevels=td.ArraySize=1;
    td.Format=DXGI_FORMAT_B8G8R8A8_UNORM;td.SampleDesc.Count=2;
    td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
    UINT quality=0;
    if(FAILED(d->CheckMultisampleQualityLevels(td.Format,2,&quality))||!quality)return false;
    ComPtr<ID3D11Texture2D> source,dest,staging;
    ComPtr<ID3D11RenderTargetView> view;
    if(FAILED(d->CreateTexture2D(&td,nullptr,source.GetAddressOf()))||
       FAILED(d->CreateRenderTargetView(source.Get(),nullptr,view.GetAddressOf())))return false;
    td.SampleDesc.Count=1;td.BindFlags=0;
    if(FAILED(d->CreateTexture2D(&td,nullptr,dest.GetAddressOf())))return false;
    td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&td,nullptr,staging.GetAddressOf())))return false;
    constexpr float color[]{1,0,1,1};
    c->ClearRenderTargetView(view.Get(),color);
    c->ResolveSubresource(dest.Get(),0,source.Get(),0,td.Format);
    c->CopyResource(staging.Get(),dest.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)))return false;
    bool valid=m.pData&&m.RowPitch>=64;
    if(valid)for(UINT y=0;y<16;++y)for(UINT x=0;x<16;++x){
        const auto* p=static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4;
        valid=valid&&p[0]==255&&p[1]==0&&p[2]==255&&p[3]==255;
    }
    c->Unmap(staging.Get(),0);
    return valid;
}
int main(int argc,char** argv){
    const bool publication=argc==2;
    const bool nativeTemporal=publication&&std::string(argv[1])=="native-temporal";
    int stackValue=0;
    if(fc4native::startupCaller(nullptr).rva||fc4native::startupCaller(&stackValue).rva)return 28;
    if(fc4native::traceImageRva(GetModuleHandleW(nullptr),&stackValue))return 31;
    void* stackFrames[24]{};bool exeFrame=false;
    const auto stackCount=CaptureStackBackTrace(0,24,stackFrames,nullptr);
    for(unsigned i=0;i<stackCount;++i)if(fc4native::traceImageRva(GetModuleHandleW(nullptr),stackFrames[i]))exeFrame=true;
    if(!exeFrame)return 31;
    // Reuse the real cross-thread/alternate-chain fixture. Only this run
    // opts into identity logging; no extra game test or GPU readback.
    wchar_t directory[MAX_PATH]{},base[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,directory)||!GetTempFileNameW(directory,L"fc4",0,base))return 23;
    DeleteFileW(base);
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",base)||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_STARTUP_IDENTITY",L"1"))return 23;
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_PUBLICATION_TRACE",publication?L"1":nullptr)||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES",nativeTemporal?L"1":nullptr))return 20;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> f;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(f.GetAddressOf()))))return 2;
    FC4RecordStartupCreation(d.Get(),c.Get(),nullptr,FALSE);
    if(!FC4Start(d.Get(),c.Get(),discard)||!FC4EnableRenderDiscovery()||!FC4EnablePresentObserver(presented)||!FC4WatchFactory(f.Get()))return 3;
    int workerResult=0;
    std::thread worker([&]{
        HWND w=CreateWindowExW(0,L"STATIC",L"FC4 cross-thread factory",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!w){workerResult=4;return;}
        DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
        desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;
        desc.OutputWindow=w;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        ComPtr<IDXGISwapChain> chain;
        if(FAILED(f->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf()))||!chain)workerResult=5;
        else {
            if(chain->Present(0,DXGI_PRESENT_TEST)!=S_OK||callbacks.load()!=0)workerResult=28;
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=0)workerResult=6;
            // This is the real immediate context, on the worker. No draw
            // resources are needed to identify a PSSetShader call.
            c->PSSetShader(nullptr,nullptr,0);
            // A successful special Present must not select the render owner
            // or consume an ordinary observation boundary.
            if(chain->Present(0,DXGI_PRESENT_DO_NOT_SEQUENCE)!=S_OK||callbacks.load()!=0)workerResult=32;
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=1)workerResult=7;
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=2)workerResult=11;
            HWND w2=CreateWindowExW(0,L"STATIC",L"Replacement chain",WS_OVERLAPPEDWINDOW|WS_VISIBLE,180,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!w2)workerResult=12;
            else {
                desc.OutputWindow=w2;desc.BufferDesc.Width=96;desc.BufferDesc.Height=80;
                ComPtr<IDXGISwapChain> second;
                if(FAILED(f->CreateSwapChain(d.Get(),&desc,second.GetAddressOf()))||!second)workerResult=13;
                else {
                    if(second->Present(0,DXGI_PRESENT_DO_NOT_SEQUENCE)!=S_OK||callbacks.load()!=2)workerResult=33;
                    for(unsigned i=0;i<29;++i)
                        if(second->Present(0,0)!=S_OK||callbacks.load()!=2)workerResult=14;
                    if(second->Present(0,DXGI_PRESENT_DO_NOT_SEQUENCE)!=S_OK||callbacks.load()!=2)workerResult=34;
                    if(second->Present(0,0)!=S_OK||callbacks.load()!=3)workerResult=15;
                    FC4TargetInfo info{};
                    if(!FC4ReadBackBuffer(&info)||info.width!=96||info.height!=80)workerResult=16;
                    if(!FC4SetObservationEnabled(TRUE))workerResult=17;
                    if(publication&&!verifyResolve(d.Get(),c.Get()))workerResult=21;
                    if(publication){
                        if(second->Present(0,DXGI_PRESENT_TEST)!=S_OK||callbacks.load()!=3)workerResult=36;
                        if(FAILED(FC4WriteActivePixelInventory(base)))workerResult=37;
                        std::ifstream active(std::filesystem::path(std::wstring(base)+L".active.json"));
                        const std::string report((std::istreambuf_iterator<char>(active)),std::istreambuf_iterator<char>());
                        if(report.find("\"publication_interrupted_boundaries\":1")==std::string::npos)workerResult=38;
                    }
                    if(chain->Present(0,0)!=S_OK||callbacks.load()!=3)workerResult=18;
                    if(second->Present(0,0)!=S_OK||callbacks.load()!=4)workerResult=19;
                }
                second.Reset();DestroyWindow(w2);
            }
        }
        chain.Reset();DestroyWindow(w);
    });
    worker.join();
    int result=workerResult;
    if(!result&&!FC4PresentWatching())result=8;
    if(!result&&callbacks.load()!=4)result=9;
    c->ClearState();if(!FC4Stop())return 10;
    // The original API must also work after detour removal.
    if(publication&&!verifyResolve(d.Get(),c.Get()))return 22;
    std::ifstream log(std::filesystem::path(std::wstring(base)+L".startup.csv"));
    std::string line;std::getline(log,line);
    const std::string suffix=",caller_module,return_rva,live_begin_rva,live_end_rva";
    if(line.size()<suffix.size()||line.compare(line.size()-suffix.size(),suffix.size(),suffix)!=0)return 28;
    bool creation=false,first=false,second=false,selected=false,followed=false,testEntry=false,realEntry=false;
    unsigned expectedDevice=0,firstChain=0,specialEntries=0,specialSuccess=0;
    DWORD creator=0;
    while(std::getline(log,line)){
        unsigned seq=0,pid=0,tid=0,dev=0,chain=0;char event[40]{};
        if(std::sscanf(line.c_str(),"%u,%39[^,],%u,%u,%u,%u",&seq,event,&pid,&tid,&dev,&chain)!=6)return 24;
        std::string name(event);
        // Parse all four caller fields; never mistake the live range for the module/RVA.
        auto start=line.size();
        for(unsigned i=0;i<4;++i){
            if(!start)return 29;
            start=line.rfind(',',start-1);
            if(start==std::string::npos)return 29;
        }
        char callerModule[32]{},extra=0;
        unsigned rva=0,begin=0,end=0;
        if(std::sscanf(line.c_str()+start+1,"%31[^,],%u,%u,%u%c",callerModule,&rva,&begin,&end,&extra)!=4)return 29;
        const std::string module(callerModule);
        if((module!="unknown"&&module!="process_exe"&&module!="fc64")||
           ((module=="unknown")!=(rva==0))||
           ((begin||end)&&(!rva||!begin||begin>=rva||rva>end)))return 29;
        if(name=="factory_create"||name=="present_enter"||name=="present_test_enter"||name=="present_success"||name=="present_special_enter"||name=="present_special_success"){
            if(module!="process_exe"||!rva)return 30;
        }
        if(name=="present_special_enter")++specialEntries;
        if(name=="present_special_success")++specialSuccess;
        if(name=="present_test_enter"&&chain==firstChain)testEntry=true;
        if(name=="present_enter"&&chain==firstChain)realEntry=true;
        if(name=="device_create"){creation=true;expectedDevice=dev;creator=tid;}
        if(!expectedDevice||dev!=expectedDevice)return 25;
        if(name=="factory_create"){
            if(tid==creator||!chain)return 26;
            if(!firstChain){firstChain=chain;first=true;}else if(chain!=firstChain)second=true;
        }
        if(name=="capture_selected"&&chain==firstChain)selected=true;
        if(name=="capture_followed"&&chain!=firstChain&&chain)followed=true;
    }
    if(!creation||!first||!second||!selected||!followed||!testEntry||!realEntry)return 27;
    if(specialEntries!=2||specialSuccess!=2)return 35;
    // Files live in the temporary directory; logger owns the open handle
    // until process exit (same behavior as original startup logs).
    return result;
}
