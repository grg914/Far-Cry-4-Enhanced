// Original standalone controlled host. No Dunia, Streamline, DXGI factory or swap chain.
// No quality/performance claim: fixed synthetic field tests SDK lifecycle only.
#include <windows.h>
#include <d3d11_1.h>
#include <d3d12.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <nvsdk_ngx_helpers.h>
#include <filesystem>
#include <cstdio>
#include <cstdint>
#include <string>
#include <string_view>
#include <cstring>
#include <iterator>

using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT width=1920,height=1080;
bool ok(NVSDK_NGX_Result r,const char* stage) {
    std::printf("%s: 0x%08x\n",stage,static_cast<unsigned>(r));
    return r==NVSDK_NGX_Result_Success;
}
bool guid(std::wstring_view v,std::string& out) {
    if(v.size()!=36)return false;
    for(size_t i=0;i<v.size();++i){
        wchar_t c=v[i];
        if(i==8||i==13||i==18||i==23){if(c!=L'-')return false;}
        else if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F')))return false;
    }
    // All code points have been checked against the ASCII GUID alphabet.
    out.clear();out.reserve(v.size());
    for(wchar_t c:v)out.push_back(static_cast<char>(c));
    return out!="00000000-0000-0000-0000-000000000000";
}
struct StateScope {
    ID3D11DeviceContext1* c;
    ComPtr<ID3DDeviceContextState> old;
    StateScope(ID3D11DeviceContext1* context,ID3DDeviceContextState* scratch):c(context) {
        c->SwapDeviceContextState(scratch,old.GetAddressOf());c->ClearState();
    }
    ~StateScope(){c->ClearState();c->SwapDeviceContextState(old.Get(),nullptr);}
    StateScope(const StateScope&)=delete;
};
struct Surface {
    ComPtr<ID3D11Texture2D> t;
    ComPtr<ID3D11RenderTargetView> rtv;
};
bool surface(ID3D11Device* d,DXGI_FORMAT fmt,UINT w,UINT h,UINT flags,Surface& s) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=1;td.Format=fmt;
    td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=flags;
    return SUCCEEDED(d->CreateTexture2D(&td,nullptr,s.t.GetAddressOf()))&&
        (!(flags&D3D11_BIND_RENDER_TARGET)||SUCCEEDED(d->CreateRenderTargetView(s.t.Get(),nullptr,s.rtv.GetAddressOf())));
}
bool viewportRestored(ID3D11DeviceContext* c,const D3D11_VIEWPORT& wanted) {
    D3D11_VIEWPORT actual{};UINT n=1;c->RSGetViewports(&n,&actual);
    return n==1&&actual.TopLeftX==wanted.TopLeftX&&actual.TopLeftY==wanted.TopLeftY&&
        actual.Width==wanted.Width&&actual.Height==wanted.Height&&
        actual.MinDepth==wanted.MinDepth&&actual.MaxDepth==wanted.MaxDepth;
}
bool quiesce(ID3D11Device* d,ID3D11DeviceContext* c);
// Read back a private output only. Check all RGB half words are finite and
// were written over the -4 sentinel (0xc400), not image-quality correctness.
bool outputWritten(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* src,ID3D11Texture2D* staging) {
    c->CopyResource(staging,src);
    if(!quiesce(d,c)){std::puts("readback_gpu_quiescence_unconfirmed");return false;}
    D3D11_MAPPED_SUBRESOURCE m{};
    const auto hr=c->Map(staging,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
    if(hr!=S_OK){std::printf("readback_map: 0x%08lx\n",static_cast<unsigned long>(hr));return false;}
    bool valid=m.pData&&m.RowPitch>=width*8;
    for(UINT y=0;y<height&&valid;++y){
        auto* row=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
        for(UINT x=0;x<width&&valid;++x)for(UINT k=0;k<3;++k){
            uint16_t v=0;std::memcpy(&v,row+x*8+k*2,sizeof(v));
            if((v&0x7c00u)==0x7c00u||v==0xc400u){valid=false;break;}
        }
    }
    c->Unmap(staging,0);return valid;
}
bool quiesce(ID3D11Device* d,ID3D11DeviceContext* c) {
    D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> q;
    if(FAILED(d->CreateQuery(&desc,q.GetAddressOf())))return false;
    c->End(q.Get());c->Flush();
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<15000){
        BOOL done=FALSE;
        HRESULT hr=c->GetData(q.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK&&done)return d->GetDeviceRemovedReason()==S_OK;
        if(FAILED(hr))return false;
        Sleep(1);
    }
    return false;
}
bool exactModule(const std::filesystem::path& expected) {
    HMODULE module=GetModuleHandleW(L"nvngx_dlss.dll");
    wchar_t path[32768]{};
    DWORD n=module?GetModuleFileNameW(module,path,static_cast<DWORD>(std::size(path))):0;
    std::error_code ec;
    return n&&n<std::size(path)&&std::filesystem::equivalent(expected,path,ec)&&!ec;
}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=4||std::wstring_view(argv[1])!=L"--confirm-private-sdk"){
        std::puts("Usage: fc4_private_ngx_probe --confirm-private-sdk <own-project-guid> <existing-private-data-dir>");
        return 2;
    }
    std::string project;
    std::error_code ec;
    const std::filesystem::path data=argv[3];
    if(!guid(argv[2],project)||!data.is_absolute()||!std::filesystem::is_directory(data,ec)||ec)return 2;
    wchar_t exe[32768]{};
    auto n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(std::size(exe)));
    if(!n||n>=std::size(exe))return 2;
    const auto directory=std::filesystem::path(exe).parent_path();
    const auto runtime=directory/L"nvngx_dlss.dll";
    if(!std::filesystem::is_regular_file(runtime,ec)||ec)return 2;
    // A new process with a private immediate context, not the game device.
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0,actual{};
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,
       D3D11_SDK_VERSION,d.GetAddressOf(),&actual,c.GetAddressOf())))return 3;
    ComPtr<IDXGIDevice> dxgiDevice;ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC adapterDesc{};
    if(FAILED(d.As(&dxgiDevice))||FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))||
       FAILED(adapter->GetDesc(&adapterDesc))){std::puts("adapter_identity_unavailable");return 3;}
    std::printf("adapter_vendor: 0x%04x device: 0x%04x\n",adapterDesc.VendorId,adapterDesc.DeviceId);
    if(adapterDesc.VendorId!=0x10de){std::puts("default_hardware_adapter_not_nvidia");return 3;}
    ComPtr<ID3D11Device1> d1;ComPtr<ID3D11DeviceContext1> c1;ComPtr<ID3DDeviceContextState> scratch;
    if(FAILED(d.As(&d1))||FAILED(c.As(&c1))||
       FAILED(d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,scratch.GetAddressOf())))return 3;
    const auto dir=directory.wstring(),appData=data.wstring();
    const wchar_t* search[]{dir.c_str()};
    NVSDK_NGX_FeatureCommonInfo common{};
    common.PathListInfo.Path=search;common.PathListInfo.Length=1;
    if(!ok(NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
        "FC4Enhanced-private-probe",appData.c_str(),d.Get(),&common),"init_after_device_no_swapchain"))return 4;

    NVSDK_NGX_Parameter* cap=nullptr,*params=nullptr;
    NVSDK_NGX_Handle* feature=nullptr;
    Surface color,depth,motion,exposure,output;ComPtr<ID3D11Texture2D> staging;
    const D3D11_VIEWPORT marker{7.f,9.f,100.f,100.f,0.f,1.f};
    c->RSSetViewports(1,&marker);
    const bool evaluated=[&](){
        if(!ok(NVSDK_NGX_D3D11_GetCapabilityParameters(&cap),"capability_parameters")||!cap)return false;
        int available=0;
        if(!ok(NVSDK_NGX_Parameter_GetI(cap,NVSDK_NGX_Parameter_SuperSampling_Available,&available),"availability")||available!=1)return false;
        UINT ow=0,oh=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
        if(!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(cap,width,height,NVSDK_NGX_PerfQuality_Value_DLAA,
            &ow,&oh,&maxw,&maxh,&minw,&minh,&sharp),"native_dlaa_extent")||
           ow!=width||oh!=height||minw>ow||minh>oh||maxw<ow||maxh<oh)return false;
        if(!ok(NVSDK_NGX_D3D11_AllocateParameters(&params),"feature_parameters")||!params)return false;
        constexpr UINT input=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(!surface(d.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,width,height,input,color)||
           !surface(d.Get(),DXGI_FORMAT_R32_FLOAT,width,height,input,depth)||
           !surface(d.Get(),DXGI_FORMAT_R16G16_FLOAT,width,height,input,motion)||
           !surface(d.Get(),DXGI_FORMAT_R32_FLOAT,1,1,input,exposure)||
           !surface(d.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,width,height,input|D3D11_BIND_UNORDERED_ACCESS,output))return false;
        D3D11_TEXTURE2D_DESC td{};output.t->GetDesc(&td);
        td.BindFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(d->CreateTexture2D(&td,nullptr,staging.GetAddressOf())))return false;
        const float rgb[]{0.5f,0.25f,0.125f,1.f},z[]{0.5f,0,0,0},zero[]{0,0,0,0},one[]{1,0,0,0};
        c->ClearRenderTargetView(color.rtv.Get(),rgb);c->ClearRenderTargetView(depth.rtv.Get(),z);
        c->ClearRenderTargetView(motion.rtv.Get(),zero);c->ClearRenderTargetView(exposure.rtv.Get(),one);
        NVSDK_NGX_DLSS_Create_Params create{};
        create.Feature.InWidth=create.Feature.InTargetWidth=width;
        create.Feature.InHeight=create.Feature.InTargetHeight=height;
        create.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_DLAA;
        // Known synthetic linear HDR input; standard depth, non-jittered
        // zero pixel motion, manual 1.0 exposure. No inferred game metadata.
        create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_IsHDR;
        NVSDK_NGX_Parameter_SetUI(params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,NVSDK_NGX_DLSS_Hint_Render_Preset_K);
        NVSDK_NGX_Result created;
        {
            StateScope state(c1.Get(),scratch.Get());
            created=NGX_D3D11_CREATE_DLSS_EXT(c.Get(),&feature,params,&create);
        }
        if(!ok(created,"create_native_dlaa")||!feature||!viewportRestored(c.Get(),marker))return false;
        // If the SDK selected a different DLL or unloaded/renamed it, do
        // not silently attribute results to the staged local module.
        if(!exactModule(runtime)){std::puts("staged_feature_module_not_confirmed");return false;}
        for(unsigned frame=0;frame<2;++frame){
            const float sentinel[]{-4,-4,-4,-4};c->ClearRenderTargetView(output.rtv.Get(),sentinel);
            NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
            eval.Feature.pInColor=color.t.Get();eval.Feature.pInOutput=output.t.Get();
            eval.pInDepth=depth.t.Get();eval.pInMotionVectors=motion.t.Get();eval.pInExposureTexture=exposure.t.Get();
            eval.InRenderSubrectDimensions.Width=width;eval.InRenderSubrectDimensions.Height=height;
            eval.InMVScaleX=eval.InMVScaleY=1.f;eval.InPreExposure=eval.InExposureScale=1.f;
            eval.InFrameTimeDeltaInMsec=16.6667f;eval.InReset=frame==0?1:0;
            // Stationary uniform synthetic field: zero jitter is known here,
            // never a substitute for a real game's projection jitter.
            NVSDK_NGX_Result evaluatedFrame;
            {
                StateScope state(c1.Get(),scratch.Get());
                evaluatedFrame=NGX_D3D11_EVALUATE_DLSS_EXT(c.Get(),feature,params,&eval);
            }
            if(!ok(evaluatedFrame,frame?"evaluate_frame_1":"evaluate_frame_0")||
               !viewportRestored(c.Get(),marker)||!outputWritten(d.Get(),c.Get(),output.t.Get(),staging.Get())||
               !exactModule(runtime))return false;
        }
        return true;
    }();
    // Never report cleanup success or call release/shutdown on an unproven
    // GPU boundary. In that case the standalone process exits nonzero.
    if(!quiesce(d.Get(),c.Get())){std::puts("gpu_quiescence_unconfirmed");return 5;}
    bool cleanup=true;
    if(feature)cleanup=ok(NVSDK_NGX_D3D11_ReleaseFeature(feature),"release_feature");
    if(!cleanup)return 6;
    if(params)cleanup=ok(NVSDK_NGX_D3D11_DestroyParameters(params),"destroy_parameters");
    if(cap)cleanup=ok(NVSDK_NGX_D3D11_DestroyParameters(cap),"destroy_capabilities")&&cleanup;
    if(!cleanup)return 6;
    cleanup=ok(NVSDK_NGX_D3D11_Shutdown1(d.Get()),"shutdown");
    if(evaluated&&cleanup){std::puts("PASS: two isolated DLAA submissions/readbacks, no swapchain, cleanup succeeded");return 0;}
    return 7;
}
