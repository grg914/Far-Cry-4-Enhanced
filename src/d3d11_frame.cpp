#include "d3d11_frame.hpp"
#include "render_geometry.hpp"
#ifdef _WIN32
#include "../native-runtime/full_scissor.hpp"
#include "../native-runtime/single_viewport.hpp"
#endif
#ifdef _WIN32
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <cmath>
#include <algorithm>
namespace fc4 {
namespace {
bool sameObject(IUnknown* a,IUnknown* b) noexcept {
    ComPtr<IUnknown> x,y;
    return a&&b&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(x.GetAddressOf())))&&SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(y.GetAddressOf())))&&x.Get()==y.Get();
}
// Validate a bounded resource set without repeating QueryInterface for
// every pair. Null entries represent optional resources; a non-null
// resource whose canonical identity cannot be obtained is not admissible.
template<size_t N>
bool distinctResources(ID3D11Texture2D* const (&resources)[N]) noexcept {
    ComPtr<IUnknown> identities[N];
    for(size_t i=0;i<N;++i){
        if(!resources[i])continue;
        if(FAILED(resources[i]->QueryInterface(IID_PPV_ARGS(identities[i].GetAddressOf())))||!identities[i])return false;
        for(size_t j=0;j<i;++j)
            if(identities[i].Get()==identities[j].Get())return false;
    }
    return true;
}
enum class Role { color,output,depth,motion,exposure,destination,postFxSource };
bool describe(ID3D11Texture2D* texture,ID3D11Device* device,Role role,TextureInfo& out) noexcept {
    if(!texture||!describeTexture(texture,out))return false;
    ComPtr<ID3D11Device> owner;texture->GetDevice(owner.GetAddressOf());
    const auto& d=out.desc;
    if(!sameObject(owner.Get(),device)||d.ArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count!=1||
       d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags)return false;
    if(role==Role::destination)return d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&d.SampleDesc.Quality==0;
    // A post-FX source is interpreted by its exact typed FP16 SRV. The
    // snapshot path copies typeless storage into private typed storage;
    // neither the SDK input nor a generic destination is relaxed.
    if(role==Role::postFxSource)return (d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT||
        d.Format==DXGI_FORMAT_R16G16B16A16_TYPELESS)&&d.SampleDesc.Quality==0&&
        (d.BindFlags&D3D11_BIND_SHADER_RESOURCE);
    if(role==Role::output)return d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&
        (d.BindFlags&D3D11_BIND_UNORDERED_ACCESS)&&(d.BindFlags&D3D11_BIND_SHADER_RESOURCE);
    if(!(d.BindFlags&D3D11_BIND_SHADER_RESOURCE))return false;
    switch(role){
    case Role::color:return d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT||d.Format==DXGI_FORMAT_R32G32B32A32_FLOAT||
        d.Format==DXGI_FORMAT_R11G11B10_FLOAT||d.Format==DXGI_FORMAT_R8G8B8A8_UNORM;
    case Role::motion:return d.Format==DXGI_FORMAT_R16G16_FLOAT||d.Format==DXGI_FORMAT_R32G32_FLOAT;
    case Role::depth:return d.Format==DXGI_FORMAT_R32_FLOAT||d.Format==DXGI_FORMAT_R32_TYPELESS||
        d.Format==DXGI_FORMAT_R24G8_TYPELESS||d.Format==DXGI_FORMAT_R16_TYPELESS;
    case Role::exposure:return d.Format==DXGI_FORMAT_R32_FLOAT||d.Format==DXGI_FORMAT_R16_FLOAT;
    default:return false;
    }
}
}
HRESULT queryLocalMemoryBudget(ID3D11Device* d,LocalMemoryBudget& out) noexcept {
    out={};if(!d)return E_INVALIDARG;
    ComPtr<IDXGIDevice> dx;auto hr=d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()));if(FAILED(hr))return hr;
    ComPtr<IDXGIAdapter> adapter;hr=dx->GetAdapter(adapter.GetAddressOf());if(FAILED(hr))return hr;
    ComPtr<IDXGIAdapter3> budget;hr=adapter.As(&budget);if(FAILED(hr))return hr;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    hr=budget->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info);if(FAILED(hr))return hr;
    if(!info.Budget)return S_FALSE;
    out={info.Budget,info.CurrentUsage,info.AvailableForReservation,info.CurrentReservation};return S_OK;
}
HRESULT createSceneSamplerVariant(ID3D11Device* d,const Session& session,ID3D11SamplerState* original,
    ID3D11ShaderResourceView* material,const SceneSamplerEvidence& e,UINT af,ID3D11SamplerState** out) noexcept {
    if(!d||!original||!material||!out||*out||!e.opaqueMaterialVerified||!e.exclusivePairVerified||
       !e.implicitLodVerified||(af!=0&&af!=2&&af!=4&&af!=8&&af!=16))return E_INVALIDARG;
    ComPtr<ID3D11Device> a,b;original->GetDevice(a.GetAddressOf());material->GetDevice(b.GetAddressOf());
    if(!sameObject(a.Get(),d)||!sameObject(b.Get(),d))return E_INVALIDARG;
    D3D11_SAMPLER_DESC sampler{};original->GetDesc(&sampler);
    if((sampler.Filter!=D3D11_FILTER_MIN_MAG_MIP_LINEAR&&sampler.Filter!=D3D11_FILTER_ANISOTROPIC)||
       !std::isfinite(sampler.MinLOD)||!std::isfinite(sampler.MaxLOD)||sampler.MinLOD>=sampler.MaxLOD)return E_INVALIDARG;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};material->GetDesc(&view);
    if(view.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D)return E_INVALIDARG;
    // Deliberately narrow typed material formats. Format alone is never
    // evidence of role; the caller's verified pairing is mandatory.
    switch(view.Format){
    case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_BC1_UNORM:case DXGI_FORMAT_BC1_UNORM_SRGB:
    case DXGI_FORMAT_BC2_UNORM:case DXGI_FORMAT_BC2_UNORM_SRGB:
    case DXGI_FORMAT_BC3_UNORM:case DXGI_FORMAT_BC3_UNORM_SRGB:
    case DXGI_FORMAT_BC7_UNORM:case DXGI_FORMAT_BC7_UNORM_SRGB:break;
    default:return E_INVALIDARG;
    }
    ComPtr<ID3D11Resource> res;material->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;if(!res||FAILED(res.As(&texture)))return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC td{};texture->GetDesc(&td);
    const UINT base=view.Texture2D.MostDetailedMip;
    if(td.ArraySize!=1||td.SampleDesc.Count!=1||base>=td.MipLevels||td.MipLevels-base<2)return E_INVALIDARG;
    const UINT levels=view.Texture2D.MipLevels==UINT(-1)?td.MipLevels-base:view.Texture2D.MipLevels;
    if(levels<2||levels>td.MipLevels-base)return E_INVALIDARG;
    float bias=0;if(!session.preparedSceneMipBias(sampler.MipLODBias,bias))return E_INVALIDARG;
    sampler.MipLODBias=bias;
    if(af){sampler.Filter=D3D11_FILTER_ANISOTROPIC;sampler.MaxAnisotropy=af;}
    // Original object and all other descriptor fields remain unchanged.
    // No context access, resource allocation other than sampler, or state change.
    return d->CreateSamplerState(&sampler,out);
}
HRESULT createDlssOutput(ID3D11Device* d,UINT w,UINT h,ID3D11Texture2D** out) noexcept {
    if(!d||!out||*out||!w||!h)return E_INVALIDARG;
    UINT support=0;auto hr=d->CheckFormatSupport(DXGI_FORMAT_R16G16B16A16_FLOAT,&support);
    if(FAILED(hr))return hr;
    constexpr UINT required=D3D11_FORMAT_SUPPORT_TEXTURE2D|D3D11_FORMAT_SUPPORT_SHADER_SAMPLE|D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW|D3D11_FORMAT_SUPPORT_RENDER_TARGET;
    if((support&required)!=required)return E_NOTIMPL;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_RENDER_TARGET;
    return d->CreateTexture2D(&desc,nullptr,out);
}
HRESULT createNormalizedMotion(ID3D11Device* d,UINT w,UINT h,ID3D11Texture2D** out) noexcept {
    if(!d||!out||*out||!w||!h||w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return E_INVALIDARG;
    UINT support=0;auto hr=d->CheckFormatSupport(DXGI_FORMAT_R32G32_FLOAT,&support);
    if(FAILED(hr))return hr;
    constexpr UINT required=D3D11_FORMAT_SUPPORT_TEXTURE2D|D3D11_FORMAT_SUPPORT_SHADER_LOAD|D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW;
    if((support&required)!=required)return E_NOTIMPL;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32G32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    return d->CreateTexture2D(&desc,nullptr,out);
}
HRESULT createProjectiveDepth(ID3D11Device* d,UINT w,UINT h,ID3D11Texture2D** out) noexcept {
    if(!d||!out||*out||!w||!h||w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return E_INVALIDARG;
    UINT support=0;auto hr=d->CheckFormatSupport(DXGI_FORMAT_R32_FLOAT,&support);
    if(FAILED(hr))return hr;
    constexpr UINT required=D3D11_FORMAT_SUPPORT_TEXTURE2D|D3D11_FORMAT_SUPPORT_SHADER_LOAD|D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW;
    if((support&required)!=required)return E_NOTIMPL;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    return d->CreateTexture2D(&desc,nullptr,out);
}
HRESULT createRenderTargets(ID3D11Device* d,UINT rw,UINT rh,UINT ow,UINT oh,D3DRenderTargets& out,bool dlaa) noexcept {
    if(!d||!out.empty()||!compatibleModeGeometry(rw,rh,ow,oh,dlaa)||
       ow>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||oh>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return E_INVALIDARG;
    if(d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    D3DRenderTargets next;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=rw;desc.Height=rh;desc.MipLevels=1;desc.ArraySize=1;
    desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    auto hr=d->CreateTexture2D(&desc,nullptr,next.color.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateRenderTargetView(next.color.Get(),nullptr,next.colorRtv.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateShaderResourceView(next.color.Get(),nullptr,next.colorSrv.GetAddressOf());if(FAILED(hr))return hr;
    desc.Format=DXGI_FORMAT_R16G16_FLOAT;
    hr=d->CreateTexture2D(&desc,nullptr,next.motion.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateRenderTargetView(next.motion.Get(),nullptr,next.motionRtv.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateShaderResourceView(next.motion.Get(),nullptr,next.motionSrv.GetAddressOf());if(FAILED(hr))return hr;
    desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
    hr=d->CreateTexture2D(&desc,nullptr,next.depth.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DXGI_FORMAT_D32_FLOAT;dsv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
    hr=d->CreateDepthStencilView(next.depth.Get(),&dsv,next.depthDsv.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;srv.Texture2D.MipLevels=1;
    hr=d->CreateShaderResourceView(next.depth.Get(),&srv,next.depthSrv.GetAddressOf());if(FAILED(hr))return hr;
    hr=createDlssOutput(d,ow,oh,next.output.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateShaderResourceView(next.output.Get(),nullptr,next.outputSrv.GetAddressOf());if(FAILED(hr))return hr;
    out=std::move(next);return S_OK;
}
HRESULT createSingleSamplePostFxTargets(ID3D11Device* d,UINT w,UINT h,D3DPostFxTargets& out) noexcept {
    if(!d||!out.empty()||!w||!h||w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return E_INVALIDARG;
    if(d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    constexpr UINT required=D3D11_FORMAT_SUPPORT_TEXTURE2D|D3D11_FORMAT_SUPPORT_RENDER_TARGET|
        D3D11_FORMAT_SUPPORT_SHADER_LOAD|D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
    for(auto format:{DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_R8_UNORM}){
        UINT support=0;const auto hr=d->CheckFormatSupport(format,&support);
        if(FAILED(hr))return hr;
        if((support&required)!=required)return E_NOTIMPL;
    }
    D3DPostFxTargets next;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_DEFAULT;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    auto allocate=[&](DXGI_FORMAT format,auto& texture,auto& rtv,auto& srv) noexcept -> HRESULT {
        desc.Format=format;
        auto hr=d->CreateTexture2D(&desc,nullptr,texture.GetAddressOf());if(FAILED(hr))return hr;
        hr=d->CreateRenderTargetView(texture.Get(),nullptr,rtv.GetAddressOf());if(FAILED(hr))return hr;
        return d->CreateShaderResourceView(texture.Get(),nullptr,srv.GetAddressOf());
    };
    auto hr=allocate(DXGI_FORMAT_B8G8R8A8_UNORM,next.color,next.colorRtv,next.colorSrv);if(FAILED(hr))return hr;
    hr=allocate(DXGI_FORMAT_R8_UNORM,next.luminance,next.luminanceRtv,next.luminanceSrv);if(FAILED(hr))return hr;
    out=std::move(next);return S_OK;
}
HRESULT D3DFrameExecutor::initialize(ID3D11DeviceContext* c,ID3D11Device* expected) noexcept {
    if(context_||!c||!expected||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    if(!sameObject(d.Get(),expected))return E_INVALIDARG;
    ComPtr<ID3D11DeviceContext1> c1;auto hr=c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()));if(FAILED(hr))return hr;
    ComPtr<ID3D11Device1> d1;hr=d.As(&d1);if(FAILED(hr))return hr;
    auto level=d->GetFeatureLevel();if(level<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    ComPtr<ID3DDeviceContextState> state;
    hr=d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,state.GetAddressOf());
    if(FAILED(hr))return hr;
    device_=d;context_=c1;scratch_=state;owner_=GetCurrentThreadId();return S_OK;
}
bool D3DFrameExecutor::setTimingEnabled(bool enable) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return false;
    timingEnabled_=enable;return true;
}
bool D3DFrameExecutor::readTiming(Timing& out) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return false;
    timing_.Poll(static_cast<ID3D11DeviceContext*>(context_.Get()));
    Timing result{};result.gpuSamples=timing_.samples;result.gpuDropped=timing_.dropped;
    result.gpuInvalid=timing_.invalid;result.gpuFailed=timing_.failed;
    for(unsigned i=0;i<3;++i)result.gpuMs[i]=timing_.milliseconds[i];
    result.cpuSamples=evaluationWall_.count;result.cpuTotalMs=evaluationWall_.total_ms;
    result.cpuPeakMs=evaluationWall_.peak_ms;out=result;return true;
}
bool D3DFrameExecutor::matches(ID3D11DeviceContext* c) const noexcept {
    return GetCurrentThreadId()==owner_&&sameObject(context_.Get(),c);
}
bool D3DFrameExecutor::save() noexcept {
    if(active_||!context_||GetCurrentThreadId()!=owner_)return false;
    context_->SwapDeviceContextState(scratch_.Get(),previous_.GetAddressOf());
    active_=true;context_->ClearState();return true;
}
void D3DFrameExecutor::restore() noexcept {
    if(!active_)return;
    context_->ClearState();context_->SwapDeviceContextState(previous_.Get(),nullptr);
    previous_.Reset();active_=false;
}
HRESULT D3DFrameExecutor::normalizeMotion(ID3D11ShaderResourceView* source,ID3D11Texture2D* destination,const MotionDecode& decode) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    if(!source||!destination||!decode.encodingVerified||!decode.sameFrameVerified||!decode.denseValid||!decode.safeBoundary||
       decode.frame!=decode.sourceFrame||!std::isfinite(decode.scaleX)||!std::isfinite(decode.scaleY)||
       !std::isfinite(decode.biasX)||!std::isfinite(decode.biasY)||!decode.scaleX||!decode.scaleY||
       std::abs(decode.scaleX)>65536.f||std::abs(decode.scaleY)>65536.f||
       std::abs(decode.biasX)>65536.f||std::abs(decode.biasY)>65536.f)return E_INVALIDARG;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};source->GetDesc(&sv);
    if(sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)return E_INVALIDARG;
    // Only unambiguous two-channel typed views. No implicit swizzle,
    // packed channels, nonlinear decode, integer texture or sRGB input.
    switch(sv.Format){
    case DXGI_FORMAT_R8G8_UNORM:case DXGI_FORMAT_R8G8_SNORM:
    case DXGI_FORMAT_R16G16_UNORM:case DXGI_FORMAT_R16G16_SNORM:
    case DXGI_FORMAT_R16G16_FLOAT:case DXGI_FORMAT_R32G32_FLOAT:break;
    default:return E_INVALIDARG;
    }
    ComPtr<ID3D11Resource> input;source->GetResource(input.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if(!input||FAILED(input.As(&texture))||sameObject(input.Get(),destination))return E_INVALIDARG;
    ComPtr<ID3D11Device> a,b;texture->GetDevice(a.GetAddressOf());destination->GetDevice(b.GetAddressOf());
    if(!sameObject(a.Get(),device_.Get())||!sameObject(b.Get(),device_.Get()))return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC in{},out{};texture->GetDesc(&in);destination->GetDesc(&out);
    auto plain=[](const D3D11_TEXTURE2D_DESC& d){
        return d.Width&&d.Height&&d.MipLevels==1&&d.ArraySize==1&&d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&
               d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags&&!d.MiscFlags;
    };
    if(!plain(in)||!plain(out)||in.Width!=out.Width||in.Height!=out.Height||
       out.Format!=DXGI_FORMAT_R32G32_FLOAT||!(in.BindFlags&D3D11_BIND_SHADER_RESOURCE)||
       (out.BindFlags&(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))!=(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))return E_INVALIDARG;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    ComPtr<ID3D11UnorderedAccessView> uav;
    hr=device_->CreateUnorderedAccessView(destination,nullptr,uav.GetAddressOf());if(FAILED(hr))return hr;
    struct alignas(16) Params {float scale[2],bias[2];UINT width,height,pad[2];};
    static_assert(sizeof(Params)==32,"constant layout");
    const Params params{{decode.scaleX,decode.scaleY},{decode.biasX,decode.biasY},out.Width,out.Height,{0,0}};
    if(!motionDecodeShader_||!motionDecodeConstants_){
        constexpr char code[]=
            "Texture2D<float2> Source:register(t0);RWTexture2D<float2> Destination:register(u0);"
            "cbuffer Params:register(b0){float2 Scale;float2 Bias;uint2 Extent;uint2 Padding;};"
            "[numthreads(8,8,1)] void main(uint3 p:SV_DispatchThreadID){"
            "if(any(p.xy>=Extent))return;Destination[p.xy]=Source.Load(int3(p.xy,0))*Scale+Bias;}";
        ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;ComPtr<ID3D11Buffer> cb;
        hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr);
        if(FAILED(hr))return hr;
        hr=device_->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf());if(FAILED(hr))return hr;
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Params);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        hr=device_->CreateBuffer(&bd,nullptr,cb.GetAddressOf());if(FAILED(hr))return hr;
        motionDecodeShader_=shader;motionDecodeConstants_=cb;
    }
    if(!save())return E_UNEXPECTED;
    auto* cb=motionDecodeConstants_.Get();auto* dst=uav.Get();
    context_->UpdateSubresource(cb,0,nullptr,&params,0,0);
    context_->CSSetShader(motionDecodeShader_.Get(),nullptr,0);
    context_->CSSetConstantBuffers(0,1,&cb);context_->CSSetShaderResources(0,1,&source);
    context_->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
    context_->Dispatch((out.Width+7)/8,(out.Height+7)/8,1);
    restore();
    return device_->GetDeviceRemovedReason();
}
HRESULT D3DFrameExecutor::ensureCameraMotionProgram() noexcept {
    HRESULT hr=S_OK;
    if(!cameraMotionShader_||!cameraMotionConstants_){
        constexpr char code[]=R"(
Texture2D<float> Depth:register(t0);
Texture2D<float2> Incoming:register(t1);
RWTexture2D<float2> Output:register(u0);
cbuffer Params:register(b0){row_major float4x4 ToPrevious;float2 Jitter;uint2 Extent;uint CorrectViewport;uint CameraOnly;uint2 Padding;};
[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=Extent))return;
    // Camera-only is independent of object data.
    float2 v=0;
    if(!CameraOnly)v=Incoming.Load(int3(id.xy,0));
    // Defensive finite fallback for BOTH conventions. An invalid native
    // vector is not the engine zero sentinel and must not trigger the
    // camera fallback. This is not proof of dense motion validity.
    if(!all(isfinite(v))){Output[id.xy]=0;return;}
    if(any(v!=0)){
        // Classify the original sentinel BEFORE compensation. A genuine
        // object vector may become exactly zero after removing the shift.
        if(CorrectViewport)v+=Jitter/float2(Extent);
        if(!all(isfinite(v))||any(abs(v)>65504.0))v=0;
        Output[id.xy]=v;return;
    }
    float z=Depth.Load(int3(id.xy,0));
    float2 uv=(float2(id.xy)+0.5-Jitter)/float2(Extent);
    float4 clip=float4(2*uv.x-1,1-2*uv.y,z,1);
    float4 prev=mul(clip,ToPrevious);
    // Behind the previous camera there is no valid projected
    // correspondence. Negative W must not be divided into a plausible
    // screen vector. Keep off-screen projections with positive W.
    // A defensive finite fallback is not a dense-validity attestation.
    if(!isfinite(z)||z<0||z>1||!all(isfinite(prev))||prev.w<=1e-8){Output[id.xy]=0;return;}
    float2 ndc=prev.xy/prev.w;
    float2 motion=float2(ndc.x*.5+.5,.5-ndc.y*.5)-uv;
    Output[id.xy]=all(isfinite(motion))&&all(abs(motion)<=65504.0)?motion:float2(0,0);
}
)";
        ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;ComPtr<ID3D11Buffer> cb;
        hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr);if(FAILED(hr))return hr;
        hr=device_->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf());if(FAILED(hr))return hr;
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=96;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        hr=device_->CreateBuffer(&bd,nullptr,cb.GetAddressOf());if(FAILED(hr))return hr;
        cameraMotionShader_=shader;cameraMotionConstants_=cb;
    }
    return S_OK;
}
HRESULT D3DFrameExecutor::reconstructDuniaCameraMotion(ID3D11ShaderResourceView* depth,
    ID3D11ShaderResourceView* incoming,ID3D11Texture2D* destination,const DuniaCameraMotion& e) noexcept {
    return reconstructDuniaCameraMotionImpl(depth,incoming,destination,e,nullptr);
}
HRESULT D3DFrameExecutor::reconstructDuniaCameraMotionImpl(ID3D11ShaderResourceView* depth,
    ID3D11ShaderResourceView* incoming,ID3D11Texture2D* destination,const DuniaCameraMotion& e,
    const sl::float4x4* assembled) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    if(!depth||!incoming||!destination||!e.routeVerified||!e.rasterVerified||(!e.objectMotionVerified&&!e.cameraOnly)||
       !e.depthVerified||!e.denseValid||!e.safeBoundary||!e.frame||
       e.frame!=e.depthFrame||e.frame!=e.motionFrame)return E_INVALIDARG;
    if(!std::isfinite(e.rasterJitter.x)||!std::isfinite(e.rasterJitter.y)||
       std::abs(e.rasterJitter.x)>.5f||std::abs(e.rasterJitter.y)>.5f)return E_INVALIDARG;
    const bool viewportShifted=e.objectConvention==DuniaObjectMotionConvention::currentViewportShifted;
    if((!viewportShifted&&e.objectConvention!=DuniaObjectMotionConvention::unjittered)||
       (viewportShifted&&!e.zeroSentinelPreserved)||(e.cameraOnly&&(viewportShifted||e.objectMotionVerified)))return E_INVALIDARG;
    sl::Constants constants{};
    if(!assembled){
        if(!cameraMatrices(e.camera,constants))return E_INVALIDARG;
        assembled=&constants.clipToPrevClip;
    }
    struct alignas(16) Params {float matrix[16];float jitter[2];UINT width,height;UINT correctViewport,cameraOnly,padding[2];};
    static_assert(sizeof(Params)==96,"camera fallback constant layout");
    Params p{};
    for(unsigned i=0;i<4;++i){
        auto row=(*assembled)[i];const float values[]{row.x,row.y,row.z,row.w};
        for(unsigned j=0;j<4;++j){
            const float observed=e.nativeMatrixColumnMajor[4*j+i];
            if(!std::isfinite(values[j])||!std::isfinite(observed)||std::abs(observed-values[j])>1e-4f*(std::max)(1.f,std::abs(values[j])))return E_INVALIDARG;
            p.matrix[4*i+j]=values[j];
        }
    }
    D3D11_TEXTURE2D_DESC out{};destination->GetDesc(&out);
    if(!out.Width||!out.Height||out.Width>16384||out.Height>16384||(out.Format!=DXGI_FORMAT_R32G32_FLOAT&&out.Format!=DXGI_FORMAT_R16G16_FLOAT)||
       out.MipLevels!=1||out.ArraySize!=1||out.SampleDesc.Count!=1||out.SampleDesc.Quality||
       out.Usage!=D3D11_USAGE_DEFAULT||out.CPUAccessFlags||out.MiscFlags||
       (out.BindFlags&(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))!=(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))return E_INVALIDARG;
    ComPtr<ID3D11Device> dstDevice;destination->GetDevice(dstDevice.GetAddressOf());
    if(!sameObject(dstDevice.Get(),device_.Get()))return E_INVALIDARG;
    auto validate=[&](ID3D11ShaderResourceView* view,bool isDepth,ComPtr<ID3D11Texture2D>& tex) noexcept {
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};view->GetDesc(&vd);
        if(vd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||vd.Texture2D.MostDetailedMip||vd.Texture2D.MipLevels!=1)return false;
        if(isDepth?vd.Format!=DXGI_FORMAT_R32_FLOAT:vd.Format!=DXGI_FORMAT_R16G16_FLOAT)return false;
        ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        if(!resource||FAILED(resource.As(&tex))||sameObject(tex.Get(),destination))return false;
        D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);
        ComPtr<ID3D11Device> d;tex->GetDevice(d.GetAddressOf());
        return sameObject(d.Get(),device_.Get())&&td.Width==out.Width&&td.Height==out.Height&&
            td.MipLevels==1&&td.ArraySize==1&&td.SampleDesc.Count==1&&!td.SampleDesc.Quality&&
            td.Usage==D3D11_USAGE_DEFAULT&&!td.CPUAccessFlags&&!td.MiscFlags&&
            (td.BindFlags&D3D11_BIND_SHADER_RESOURCE)&&
            (isDepth?(td.Format==DXGI_FORMAT_R32_FLOAT||td.Format==DXGI_FORMAT_R32_TYPELESS):td.Format==DXGI_FORMAT_R16G16_FLOAT);
    };
    ComPtr<ID3D11Texture2D> d,m;
    if(!validate(depth,true,d)||!validate(incoming,false,m)||sameObject(d.Get(),m.Get()))return E_INVALIDARG;
    // Restrict to centered perspective baseline; this is not a general
    // orthographic/off-axis camera or inferred jitter convention.
    sl::float4x4 raster{};
    if(!applyProjectionJitter(e.camera.viewToClip,out.Width,out.Height,e.rasterJitter,raster))return E_INVALIDARG;
    p.jitter[0]=e.rasterJitter.x;p.jitter[1]=e.rasterJitter.y;p.width=out.Width;p.height=out.Height;
    p.correctViewport=viewportShifted?1u:0u;p.cameraOnly=e.cameraOnly?1u:0u;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    ComPtr<ID3D11UnorderedAccessView> uav;
    if(destination==reconstructedMotion_.Get()&&reconstructedMotionUav_)uav=reconstructedMotionUav_;
    else {hr=device_->CreateUnorderedAccessView(destination,nullptr,uav.GetAddressOf());if(FAILED(hr))return hr;}
    hr=ensureCameraMotionProgram();if(FAILED(hr))return hr;
    if(!save())return E_UNEXPECTED;
    auto* cb=cameraMotionConstants_.Get();auto* dst=uav.Get();
    // Keep the validated incoming identity as a route witness, but do not
    // bind its unused contents to the private camera-only compute pass.
    ID3D11ShaderResourceView* inputs[]{depth,e.cameraOnly?nullptr:incoming};
    context_->UpdateSubresource(cb,0,nullptr,&p,0,0);
    context_->CSSetShader(cameraMotionShader_.Get(),nullptr,0);
    context_->CSSetConstantBuffers(0,1,&cb);context_->CSSetShaderResources(0,2,inputs);
    context_->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
    context_->Dispatch((out.Width+7)/8,(out.Height+7)/8,1);
    restore();return device_->GetDeviceRemovedReason();
}
HRESULT D3DFrameExecutor::projectDepth(ID3D11ShaderResourceView* source,ID3D11Texture2D* destination,const DepthDecode& decode) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    if(!source||!destination||!decode.encodingVerified||!decode.projectionVerified||!decode.sameFrameVerified||
       !decode.denseValid||!decode.safeBoundary||decode.frame!=decode.sourceFrame||
       !std::isfinite(decode.scale)||decode.scale<=0||!std::isfinite(decode.bias)||
       !std::isfinite(decode.nearPlane)||!std::isfinite(decode.farPlane)||
       decode.nearPlane<1e-6f||decode.farPlane>1e6f||decode.farPlane<=decode.nearPlane||
       decode.farPlane/decode.nearPlane>1e7f||decode.farPlane/decode.nearPlane<1.001f||
       decode.scale>1e7f||std::abs(decode.bias)>1e7f)return E_INVALIDARG;
    // D3D [0,1] clip depth, row-vector matrix, clip.w = positive view Z.
    // Reject oblique, orthographic, infinite-far or different handedness.
    const double n=decode.nearPlane,f=decode.farPlane;
    const float A=static_cast<float>(decode.reversedZ?-n/(f-n):f/(f-n));
    const float B=static_cast<float>(decode.reversedZ?n*f/(f-n):-n*f/(f-n));
    const auto& m=decode.projection;
    for(unsigned i=0;i<4;++i){const auto v=m[i];if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||!std::isfinite(v.w))return E_INVALIDARG;}
    if(m[0].z!=0||m[1].z!=0||m[0].w!=0||m[1].w!=0||m[2].w!=1||m[3].w!=0||
       std::abs(m[2].z-A)>1e-6f*std::abs(A)||std::abs(m[3].z-B)>1e-6f*std::abs(B))return E_INVALIDARG;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};source->GetDesc(&sv);
    if(sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)return E_INVALIDARG;
    // Explicit scalar typed view only; no packed depth/stencil or MSAA.
    switch(sv.Format){
    case DXGI_FORMAT_R16_UNORM:case DXGI_FORMAT_R16_FLOAT:case DXGI_FORMAT_R32_FLOAT:break;
    default:return E_INVALIDARG;
    }
    ComPtr<ID3D11Resource> input;source->GetResource(input.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if(!input||FAILED(input.As(&texture))||sameObject(input.Get(),destination))return E_INVALIDARG;
    ComPtr<ID3D11Device> a,b;texture->GetDevice(a.GetAddressOf());destination->GetDevice(b.GetAddressOf());
    if(!sameObject(a.Get(),device_.Get())||!sameObject(b.Get(),device_.Get()))return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC in{},out{};texture->GetDesc(&in);destination->GetDesc(&out);
    auto plain=[](const D3D11_TEXTURE2D_DESC& d){
        return d.Width&&d.Height&&d.MipLevels==1&&d.ArraySize==1&&d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&
               d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags&&!d.MiscFlags;
    };
    if(!plain(in)||!plain(out)||in.Width!=out.Width||in.Height!=out.Height||
       out.Format!=DXGI_FORMAT_R32_FLOAT||!(in.BindFlags&D3D11_BIND_SHADER_RESOURCE)||
       (out.BindFlags&(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))!=(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS))return E_INVALIDARG;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    ComPtr<ID3D11UnorderedAccessView> uav;
    hr=device_->CreateUnorderedAccessView(destination,nullptr,uav.GetAddressOf());if(FAILED(hr))return hr;
    struct alignas(16) Params {float scale,bias,A,B;float nearPlane,farPlane;UINT width,height;};
    static_assert(sizeof(Params)==32,"constant layout");
    const Params params{decode.scale,decode.bias,m[2].z,m[3].z,decode.nearPlane,decode.farPlane,out.Width,out.Height};
    if(!depthDecodeShader_||!depthDecodeConstants_){
        constexpr char code[]=
            "Texture2D<float> Source:register(t0);RWTexture2D<float> Destination:register(u0);"
            "cbuffer Params:register(b0){float Scale;float Bias;float A;float B;float NearZ;float FarZ;uint2 Extent;};"
            "[numthreads(8,8,1)] void main(uint3 p:SV_DispatchThreadID){"
            "if(any(p.xy>=Extent))return;float z=Source.Load(int3(p.xy,0))*Scale+Bias;"
            // Do not disguise out-of-contract values as valid depth.
            "if(!isfinite(z)||z<NearZ*(1-2e-6)||z>FarZ*(1+2e-6)){Destination[p.xy]=asfloat(0x7fc00000);return;}"
            "Destination[p.xy]=saturate(A+B/z);}";
        ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;ComPtr<ID3D11Buffer> cb;
        hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr);
        if(FAILED(hr))return hr;
        hr=device_->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf());if(FAILED(hr))return hr;
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Params);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        hr=device_->CreateBuffer(&bd,nullptr,cb.GetAddressOf());if(FAILED(hr))return hr;
        depthDecodeShader_=shader;depthDecodeConstants_=cb;
    }
    if(!save())return E_UNEXPECTED;
    auto* cb=depthDecodeConstants_.Get();auto* dst=uav.Get();
    context_->UpdateSubresource(cb,0,nullptr,&params,0,0);
    context_->CSSetShader(depthDecodeShader_.Get(),nullptr,0);
    context_->CSSetConstantBuffers(0,1,&cb);context_->CSSetShaderResources(0,1,&source);
    context_->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
    context_->Dispatch((out.Width+7)/8,(out.Height+7)/8,1);
    restore();
    return device_->GetDeviceRemovedReason();
}
Reply D3DFrameExecutor::render(FrameSession& session,const D3DFrame& f) {
    return renderImpl(session,f,nullptr);
}
Reply D3DFrameExecutor::renderTo(FrameSession& session,const D3DFrame& f,ID3D11Texture2D* destination) {
    if(!context_||GetCurrentThreadId()!=owner_||active_)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership"};
    if(!destination){session.invalidateHistory();return {Outcome::invalid_resources,sl::Result::eErrorInvalidParameter,"missing scene destination"};}
    return renderImpl(session,f,destination);
}
namespace {
bool snapshotSource(ID3D11View* v,ID3D11Device* device,UINT w,UINT h,DXGI_FORMAT typed,DXGI_FORMAT typeless,ComPtr<ID3D11Texture2D>& t) noexcept {
    if(!v)return false;
    ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
    if(!r||FAILED(r.As(&t)))return false;
    D3D11_TEXTURE2D_DESC d{};t->GetDesc(&d);
    if(d.Width!=w||d.Height!=h||d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||
       d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags||(d.Format!=typed&&d.Format!=typeless))return false;
    ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());
    ComPtr<IDXGIResource> dx;DXGI_USAGE usage=0;
    return sameObject(owner.Get(),device)&&SUCCEEDED(t.As(&dx))&&SUCCEEDED(dx->GetUsage(&usage))&&!(usage&DXGI_USAGE_BACK_BUFFER);
}
bool typedSrv(ID3D11ShaderResourceView* v,DXGI_FORMAT fmt) noexcept {
    if(!v)return false;D3D11_SHADER_RESOURCE_VIEW_DESC d{};v->GetDesc(&d);
    return d.Format==fmt&&d.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&!d.Texture2D.MostDetailedMip&&d.Texture2D.MipLevels==1;
}
}
HRESULT D3DFrameExecutor::releaseInputStorage(bool graphicsQuiescent) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session||!graphicsQuiescent)
        return E_INVALIDARG;
    inputs_={};failedInputWidth_=failedInputHeight_=failedColorWidth_=failedColorHeight_=0;
    reconstructedMotionUav_.Reset();reconstructedMotion_.Reset();incomingDepthSrv_.Reset();incomingMotionSrv_.Reset();failedMotionWidth_=failedMotionHeight_=0;
    return S_OK;
}
HRESULT D3DFrameExecutor::ensureInputStorage(UINT w,UINT h,bool needColor) noexcept {
    if(inputs_.width==w&&inputs_.height==h){
        if(!needColor||inputs_.color)return S_OK;
        // Split capture does not need color until composition. Allocate the
        // optional fallback without replacing existing depth/motion identities.
        if(failedColorWidth_==w&&failedColorHeight_==h)return E_OUTOFMEMORY;
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        ComPtr<ID3D11Texture2D> color;const auto hr=device_->CreateTexture2D(&d,nullptr,color.GetAddressOf());
        if(FAILED(hr)){if(hr==E_OUTOFMEMORY){failedColorWidth_=w;failedColorHeight_=h;}return hr;}
        inputs_.color=std::move(color);failedColorWidth_=failedColorHeight_=0;return S_OK;
    }
    // Do not retry a large failed allocation on every subsequent frame.
    // Only an explicit storage release or a different requested extent
    // permits another attempt. Other HRESULTs retain their normal behavior.
    if(failedInputWidth_==w&&failedInputHeight_==h)return E_OUTOFMEMORY;
    D3DInputSnapshot next;next.width=w;next.height=h;
    D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    auto allocate=[&](DXGI_FORMAT format,ID3D11Texture2D** out) noexcept {
        d.Format=format;
        const auto hr=device_->CreateTexture2D(&d,nullptr,out);
        if(hr==E_OUTOFMEMORY){failedInputWidth_=w;failedInputHeight_=h;}
        return hr;
    };
    HRESULT hr=S_OK;
    if(needColor){hr=allocate(DXGI_FORMAT_R16G16B16A16_FLOAT,next.color.GetAddressOf());if(FAILED(hr))return hr;}
    hr=allocate(DXGI_FORMAT_R32_FLOAT,next.depth.GetAddressOf());if(FAILED(hr))return hr;
    hr=allocate(DXGI_FORMAT_R16G16_FLOAT,next.motion.GetAddressOf());if(FAILED(hr))return hr;
    inputs_=std::move(next);failedInputWidth_=failedInputHeight_=failedColorWidth_=failedColorHeight_=0;
    reconstructedMotionUav_.Reset();reconstructedMotion_.Reset();incomingDepthSrv_.Reset();incomingMotionSrv_.Reset();failedMotionWidth_=failedMotionHeight_=0;
    return S_OK;
}
HRESULT D3DFrameExecutor::ensureReconstructedMotion() noexcept {
    if(reconstructedMotion_&&incomingDepthSrv_&&incomingMotionSrv_&&reconstructedMotionUav_)return S_OK;
    if(!inputs_.width||!inputs_.height||!inputs_.depth||!inputs_.motion)return E_INVALIDARG;
    if(failedMotionWidth_==inputs_.width&&failedMotionHeight_==inputs_.height)return E_OUTOFMEMORY;
    ComPtr<ID3D11Texture2D> motion;
    ComPtr<ID3D11ShaderResourceView> depthSrv,motionSrv;
    // NGX's native motion input contract is RG16_FLOAT. Keep the full
    // precision computation in FP32; store in the native format once.
    UINT support=0;auto hr=device_->CheckFormatSupport(DXGI_FORMAT_R16G16_FLOAT,&support);
    constexpr UINT required=D3D11_FORMAT_SUPPORT_TEXTURE2D|D3D11_FORMAT_SUPPORT_SHADER_LOAD|D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW;
    if(FAILED(hr))return hr;if((support&required)!=required)return E_NOTIMPL;
    D3D11_TEXTURE2D_DESC md{};md.Width=inputs_.width;md.Height=inputs_.height;
    md.MipLevels=md.ArraySize=md.SampleDesc.Count=1;md.Format=DXGI_FORMAT_R16G16_FLOAT;
    md.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11UnorderedAccessView> uav;
    hr=device_->CreateTexture2D(&md,nullptr,motion.GetAddressOf());
    if(SUCCEEDED(hr))hr=device_->CreateUnorderedAccessView(motion.Get(),nullptr,uav.GetAddressOf());
    if(SUCCEEDED(hr))hr=device_->CreateShaderResourceView(inputs_.depth.Get(),nullptr,depthSrv.GetAddressOf());
    if(SUCCEEDED(hr))hr=device_->CreateShaderResourceView(inputs_.motion.Get(),nullptr,motionSrv.GetAddressOf());
    if(FAILED(hr)){
        if(hr==E_OUTOFMEMORY){failedMotionWidth_=inputs_.width;failedMotionHeight_=inputs_.height;}
        return hr;
    }
    reconstructedMotionUav_=std::move(uav);reconstructedMotion_=std::move(motion);incomingDepthSrv_=std::move(depthSrv);incomingMotionSrv_=std::move(motionSrv);
    return S_OK;
}
HRESULT D3DFrameExecutor::prepareNativeInputStorage(UINT w,UINT h,bool incomingMotion) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    if(w<64||h<36||w>16384||h>16384||
       (!inputs_.empty()&&(inputs_.width!=w||inputs_.height!=h)))return E_INVALIDARG;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    hr=ensureInputStorage(w,h,true);if(FAILED(hr))return hr;
    if(incomingMotion){
        hr=ensureReconstructedMotion();if(FAILED(hr))return hr;
        hr=ensureCameraMotionProgram();if(FAILED(hr))return hr;
    }
    return device_->GetDeviceRemovedReason();
}
HRESULT D3DFrameExecutor::snapshotInputs(const D3DFrameViews& views,UINT w,UINT h,D3DInputSnapshot& out) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    if(!out.empty()||out.width||out.height||w<64||h<36||w>16384||h>16384||!views.depth||
       !typedSrv(views.color,DXGI_FORMAT_R16G16B16A16_FLOAT)||!typedSrv(views.motion,DXGI_FORMAT_R16G16_FLOAT))return E_INVALIDARG;
    D3D11_UNORDERED_ACCESS_VIEW_DESC u{};views.depth->GetDesc(&u);
    if(u.Format!=DXGI_FORMAT_R32_FLOAT||u.ViewDimension!=D3D11_UAV_DIMENSION_TEXTURE2D||u.Texture2D.MipSlice)return E_INVALIDARG;
    D3DInputSnapshot source;
    if(!snapshotSource(views.color,device_.Get(),w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_TYPELESS,source.color)||
       !snapshotSource(views.depth,device_.Get(),w,h,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32_TYPELESS,source.depth)||
       !snapshotSource(views.motion,device_.Get(),w,h,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16_TYPELESS,source.motion))return E_INVALIDARG;
    ID3D11Texture2D* sources[]{source.color.Get(),source.depth.Get(),source.motion.Get()};
    for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<3;++j)if(sameObject(sources[i],sources[j]))return E_INVALIDARG;
    // No predicated copy. Stream-output state and active queries remain the
    // caller's safe-boundary responsibility; do not infer that from descriptors.
    ComPtr<ID3D11Predicate> predicate;BOOL value{};context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate)return E_INVALIDARG;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    hr=ensureInputStorage(w,h);if(FAILED(hr))return hr;
    ID3D11Texture2D* targets[]{inputs_.color.Get(),inputs_.depth.Get(),inputs_.motion.Get()};
    // Resolve each canonical identity once for the entire copy set.
    // Also refuse internal target aliases; no copy on unknown identity.
    ID3D11Texture2D* copySet[]{sources[0],sources[1],sources[2],targets[0],targets[1],targets[2]};
    if(!distinctResources(copySet))return E_INVALIDARG;
    if(!save())return E_UNEXPECTED;
    for(unsigned i=0;i<3;++i)context_->CopyResource(targets[i],sources[i]);
    restore();
    hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    out=inputs_;return S_OK;
}
Reply D3DFrameExecutor::renderDuniaSnapshot(FrameSession& session,D3DFrame f,const D3DFrameViews& views,
    const DuniaTemporalRaw& raw,const DuniaConvention& convention,const CameraTransforms& camera,const DuniaFrameEvidence& evidence){
    auto assembled=assembleDunia(session,f,raw,convention,camera,evidence);
    if(assembled.outcome!=Outcome::ready)return assembled;
    auto reject=[&](const char* stage){session.invalidateHistory();return Reply{Outcome::invalid_resources,sl::Result::eErrorInvalidParameter,stage};};
    if(f.color||f.depth||f.motion)return reject("snapshot requires views only");
    ComPtr<IDXGIResource> outputResource;DXGI_USAGE usage=0;
    if(FAILED(f.output->QueryInterface(IID_PPV_ARGS(outputResource.GetAddressOf())))||FAILED(outputResource->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return reject("snapshot output must not be backbuffer");
    // Output must be distinct from all original engine inputs, not merely
    // from the copies that will be tagged to the SDK.
    for(ID3D11View* view:{static_cast<ID3D11View*>(views.color),static_cast<ID3D11View*>(views.depth),static_cast<ID3D11View*>(views.motion)}){
        if(!view)return reject("missing input view");
        ComPtr<ID3D11Resource> res;view->GetResource(res.GetAddressOf());
        if(sameObject(res.Get(),f.output)||sameObject(res.Get(),f.exposure))return reject("engine resource alias");
    }
    D3DInputSnapshot snapshot;
    if(FAILED(snapshotInputs(views,evidence.renderWidth,evidence.renderHeight,snapshot)))return reject("snapshot input views");
    f.color=snapshot.color.Get();f.depth=snapshot.depth.Get();f.motion=snapshot.motion.Get();
    return renderImpl(session,f,nullptr);
}
Reply D3DFrameExecutor::renderDuniaTo(FrameSession& session,D3DFrame f,const DuniaTemporalRaw& raw,const DuniaConvention& convention,
    const CameraTransforms& camera,const DuniaFrameEvidence& evidence,ID3D11Texture2D* destination) {
    auto assembled=assembleDunia(session,f,raw,convention,camera,evidence);
    return assembled.outcome==Outcome::ready?renderTo(session,f,destination):assembled;
}
Reply D3DFrameExecutor::assembleDunia(FrameSession& session,D3DFrame& f,const DuniaTemporalRaw& raw,const DuniaConvention& convention,
    const CameraTransforms& camera,const DuniaFrameEvidence& evidence) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership or pending handoff"};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    sl::DLSSOptimalSettings optimal{};
    if(!session.preparedSettings(optimal))return reject(Outcome::disabled,"session not prepared");
    if(!f.semanticsVerified||!f.safeBoundary||!f.resolutionSeparated||!f.hudSeparate)return reject(Outcome::missing_evidence,"host evidence");
    if(f.index!=evidence.frame)return reject(Outcome::missing_evidence,"Dunia frame index");
    if(evidence.nativeResolution!=session.nativeResolutionMode())return reject(Outcome::invalid_resources,"Dunia mode geometry");
    TextureInfo output;
    if(!describe(f.output,device_.Get(),Role::output,output)||
       evidence.renderWidth!=optimal.optimalRenderWidth||evidence.renderHeight!=optimal.optimalRenderHeight||
       evidence.outputWidth!=output.desc.Width||evidence.outputHeight!=output.desc.Height)
        return reject(Outcome::invalid_resources,"Dunia frame extent");
    switch(assembleDuniaFrameConstants(raw,convention,camera,evidence,f.constants,f.cameraOnlyDiagnostic)){
    case TemporalAssembly::ready:break;
    case TemporalAssembly::missingEvidence:case TemporalAssembly::frameMismatch:return reject(Outcome::missing_evidence,"Dunia temporal evidence");
    case TemporalAssembly::geometryMismatch:return reject(Outcome::invalid_resources,"Dunia temporal geometry");
    default:return reject(Outcome::invalid_constants,"Dunia temporal constants");
    }
    return {Outcome::ready};
}
Reply D3DFrameExecutor::stageDuniaHandoff(FrameSession& session,D3DFrame f,const DuniaTemporalRaw& raw,const DuniaConvention& convention,
    const CameraTransforms& camera,const DuniaFrameEvidence& evidence,const D3DHandoffRoute& route) {
    auto assembled=assembleDunia(session,f,raw,convention,camera,evidence);
    return assembled.outcome==Outcome::ready?stageHandoff(session,f,route):assembled;
}
bool D3DFrameExecutor::cancelHandoff(FrameSession& session) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||(pending_.session&&pending_.session!=&session))return false;
    if(pending_.session){pending_={};session.invalidateHistory();}
    return true;
}
Reply D3DFrameExecutor::stageHandoff(FrameSession& session,const D3DFrame& f,const D3DHandoffRoute& route) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"handoff ownership or pending route"};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!route.routeVerified||!route.sameColorEncoding||!f.safeBoundary||!f.hudSeparate||!f.semanticsVerified||!f.resolutionSeparated)
        return reject(Outcome::missing_evidence,"handoff route evidence");
    if(!route.consumerShader||route.inputSlot>=D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT)
        return reject(Outcome::invalid_resources,"handoff shader or slot");
    ComPtr<ID3D11Device> shaderDevice;route.consumerShader->GetDevice(shaderDevice.GetAddressOf());
    TextureInfo native,destination,output,color;
    if(!sameObject(shaderDevice.Get(),device_.Get())||
       !describe(route.nativeTemporalOutput,device_.Get(),Role::destination,native)||
       !describe(route.destination,device_.Get(),Role::destination,destination)||
       !describe(f.output,device_.Get(),Role::output,output)||
       !describe(f.color,device_.Get(),Role::color,color)||
       !(native.desc.BindFlags&D3D11_BIND_SHADER_RESOURCE)||!(native.desc.BindFlags&D3D11_BIND_RENDER_TARGET)||
       !(destination.desc.BindFlags&D3D11_BIND_RENDER_TARGET)||
       native.desc.Width!=color.desc.Width||native.desc.Height!=color.desc.Height||
       destination.desc.Width!=output.desc.Width||destination.desc.Height!=output.desc.Height||
       !compatibleModeGeometry(native.desc.Width,native.desc.Height,destination.desc.Width,destination.desc.Height,session.nativeResolutionMode()))
        return reject(Outcome::invalid_resources,"handoff geometry or format");
    ID3D11Texture2D* resources[]{f.color,f.output,f.depth,f.motion,f.autoExposure?nullptr:f.exposure,route.nativeTemporalOutput,route.destination};
    if(!distinctResources(resources))
        return reject(Outcome::invalid_resources,"handoff resource alias");
    auto r=renderImpl(session,f,nullptr);
    if(r.outcome!=Outcome::rendered)return r;
    pending_.session=&session;pending_.index=f.index;pending_.slot=route.inputSlot;
    pending_.result=f.output;pending_.nativeOutput=route.nativeTemporalOutput;pending_.destination=route.destination;pending_.shader=route.consumerShader;
    // Ready is deliberately distinct from rendered: no native destination was changed.
    return {Outcome::ready};
}
Reply D3DFrameExecutor::publishHandoff(FrameSession& session,uint32_t index,bool nativeSubmitted,bool beforeHud) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session!=&session||pending_.postFx||pending_.splitInputs)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"handoff ownership or no pending route"};
    auto p=std::move(pending_);pending_={}; // consume once, even on rejection
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(index!=p.index||!session.currentEvaluatedFrame(index)||!nativeSubmitted||!beforeHud)
        return reject(Outcome::missing_evidence,"handoff frame or boundary");
    ComPtr<ID3D11PixelShader> shader;context_->PSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    if(!sameObject(shader.Get(),p.shader.Get()))return reject(Outcome::missing_evidence,"handoff consumer shader");
    ComPtr<ID3D11ShaderResourceView> srv;context_->PSGetShaderResources(p.slot,1,srv.GetAddressOf());
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};ComPtr<ID3D11Resource> source;
    if(srv){srv->GetDesc(&sv);srv->GetResource(source.GetAddressOf());}
    if(!sameObject(source.Get(),p.nativeOutput.Get())||sv.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)
        return reject(Outcome::invalid_resources,"handoff consumer input");
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> depth;
    context_->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,raw,depth.GetAddressOf());
    ComPtr<ID3D11RenderTargetView> views[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
    unsigned n=0;for(unsigned i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i){views[i].Attach(raw[i]);if(views[i])++n;}
    if(n!=1||!views[0]||depth)return reject(Outcome::invalid_resources,"handoff render targets");
    // CopyResource is a full overwrite, not a draw. Reject observable
    // side effects or conditional/partial writes before suppressing a consumer.
    ComPtr<ID3D11Predicate> predicate;BOOL predicateValue=FALSE;
    context_->GetPredication(predicate.GetAddressOf(),&predicateValue);
    if(predicate)return reject(Outcome::missing_evidence,"handoff predication");
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    context_->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool streamOutput=false;
    for(auto* b:so)if(b){streamOutput=true;b->Release();}
    if(streamOutput)return reject(Outcome::missing_evidence,"handoff stream output");
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT-1]{};
    const UINT uavSlots=device_->GetFeatureLevel()>=D3D_FEATURE_LEVEL_11_1?
        D3D11_1_UAV_SLOT_COUNT:D3D11_PS_CS_UAV_REGISTER_COUNT;
    context_->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,1,uavSlots-1,uavs);
    bool omWrites=false;
    for(UINT i=0;i<uavSlots-1;++i)if(uavs[i]){omWrites=true;uavs[i]->Release();}
    if(omWrites)return reject(Outcome::missing_evidence,"handoff OM UAV");
    ComPtr<ID3D11BlendState> blend;float factor[4]{};UINT mask=0;
    context_->OMGetBlendState(blend.GetAddressOf(),factor,&mask);
    if(!(mask&1))return reject(Outcome::missing_evidence,"handoff sample mask");
    if(blend){
        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);
        if(bd.AlphaToCoverageEnable||bd.RenderTarget[0].BlendEnable||
           bd.RenderTarget[0].RenderTargetWriteMask!=D3D11_COLOR_WRITE_ENABLE_ALL)
            return reject(Outcome::missing_evidence,"handoff blend or write mask");
        ComPtr<ID3D11BlendState1> blend1;
        if(SUCCEEDED(blend.As(&blend1))){
            D3D11_BLEND_DESC1 bd1{};blend1->GetDesc1(&bd1);
            if(bd1.RenderTarget[0].LogicOpEnable)return reject(Outcome::missing_evidence,"handoff logic operation");
        }
    }
    ComPtr<ID3D11RasterizerState> raster;context_->RSGetState(raster.GetAddressOf());
    if(raster){
        D3D11_RASTERIZER_DESC rd{};raster->GetDesc(&rd);
        if(rd.ScissorEnable||rd.FillMode!=D3D11_FILL_SOLID)
            return reject(Outcome::missing_evidence,"handoff scissor or wireframe");
    }
    D3D11_RENDER_TARGET_VIEW_DESC tv{};views[0]->GetDesc(&tv);
    ComPtr<ID3D11Resource> target;views[0]->GetResource(target.GetAddressOf());
    if(!sameObject(target.Get(),p.destination.Get())||tv.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       tv.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||tv.Texture2D.MipSlice)
        return reject(Outcome::invalid_resources,"handoff consumer target");
    D3D11_TEXTURE2D_DESC d{};p.destination->GetDesc(&d);
    D3D11_VIEWPORT viewport{};
    if(!fc4native::singleViewport(context_.Get(),viewport))return reject(Outcome::invalid_resources,"handoff viewport count");
    if(viewport.TopLeftX!=0||viewport.TopLeftY!=0||viewport.Width!=float(d.Width)||viewport.Height!=float(d.Height)||
       viewport.MinDepth!=0||viewport.MaxDepth!=1)
        return reject(Outcome::invalid_resources,"handoff viewport");
    if(FAILED(device_->GetDeviceRemovedReason())||!save())return reject(Outcome::api_failure,"handoff state");
    context_->CopyResource(p.destination.Get(),p.result.Get());
    restore();
    if(FAILED(device_->GetDeviceRemovedReason()))return reject(Outcome::api_failure,"handoff copy");
    return {Outcome::rendered};
}
Reply D3DFrameExecutor::stageDuniaPostFx(FrameSession& session,D3DFrame f,const D3DFrameViews& views,
    const DuniaTemporalRaw& raw,const DuniaConvention& convention,const CameraTransforms& camera,
    const DuniaFrameEvidence& evidence,ID3D11PixelShader* producer,bool routeVerified) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"postfx stage ownership"};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!routeVerified||!f.safeBoundary||!f.semanticsVerified||!f.resolutionSeparated||!f.hudSeparate)
        return reject(Outcome::missing_evidence,"postfx stage evidence");
    if(!producer||!views.color)return reject(Outcome::invalid_resources,"postfx stage source or shader");
    ComPtr<ID3D11Device> owner;producer->GetDevice(owner.GetAddressOf());
    ComPtr<ID3D11Resource> source;views.color->GetResource(source.GetAddressOf());
    ComPtr<ID3D11Texture2D> scene;TextureInfo sceneInfo,output;
    if(!sameObject(owner.Get(),device_.Get())||!source||FAILED(source.As(&scene))||
       !describe(scene.Get(),device_.Get(),Role::postFxSource,sceneInfo)||
       !describe(f.output,device_.Get(),Role::output,output)||sameObject(scene.Get(),f.output)||
       sceneInfo.desc.Width!=evidence.renderWidth||sceneInfo.desc.Height!=evidence.renderHeight)
        return reject(Outcome::invalid_resources,"postfx stage geometry or identity");
    // Use existing snapshot/temporal assembly and isolated evaluation. No
    // native target is touched, no producer is suppressed at this boundary.
    auto r=renderDuniaSnapshot(session,f,views,raw,convention,camera,evidence);
    if(r.outcome!=Outcome::rendered)return r;
    pending_.session=&session;pending_.index=f.index;pending_.postFx=true;
    pending_.nativeOutput=scene;pending_.result=f.output;pending_.shader=producer;
    return {Outcome::ready};
}
HRESULT D3DFrameExecutor::captureDuniaDepthMotion(FrameSession& session,uint32_t frame,
    ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion,bool routeVerified,bool safeBoundary,bool incomingMotion,bool preserveNativeBindings) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return E_UNEXPECTED;
    auto reject=[&](HRESULT hr){session.invalidateHistory();return hr;};
    sl::DLSSOptimalSettings optimal{};
    if(!routeVerified||!safeBoundary||(incomingMotion&&!frame)||!session.preparedSettings(optimal)||!depth||
       !typedSrv(motion,DXGI_FORMAT_R16G16_FLOAT))return reject(E_INVALIDARG);
    const UINT w=optimal.optimalRenderWidth,h=optimal.optimalRenderHeight;
    if(w<64||h<36||w>16384||h>16384)return reject(E_INVALIDARG);
    D3D11_UNORDERED_ACCESS_VIEW_DESC u{};depth->GetDesc(&u);
    if(u.Format!=DXGI_FORMAT_R32_FLOAT||u.ViewDimension!=D3D11_UAV_DIMENSION_TEXTURE2D||u.Texture2D.MipSlice)
        return reject(E_INVALIDARG);
    ComPtr<ID3D11Texture2D> d,m;
    if(!snapshotSource(depth,device_.Get(),w,h,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32_TYPELESS,d)||
       !snapshotSource(motion,device_.Get(),w,h,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16_TYPELESS,m)||
       sameObject(d.Get(),m.Get()))return reject(E_INVALIDARG);
    ComPtr<ID3D11Predicate> predicate;BOOL value{};context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate)return reject(E_INVALIDARG);
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return reject(hr);
    hr=ensureInputStorage(w,h,false);if(FAILED(hr))return reject(hr);
    ID3D11Texture2D* copySet[]{d.Get(),m.Get(),inputs_.color.Get(),inputs_.depth.Get(),inputs_.motion.Get()};
    if(!distinctResources(copySet))return reject(E_INVALIDARG);
    // A dedicated native executor owns these destination textures and
    // never exports/binds them in the game pipeline. CopyResource reads
    // the validated source without modifying its bindings; swapping the
    // entire immediate context for two copies is unnecessary here.
    // Other callers retain the previous isolated path by default.
    if(!preserveNativeBindings&&!save())return reject(E_UNEXPECTED);
    context_->CopyResource(inputs_.depth.Get(),d.Get());context_->CopyResource(inputs_.motion.Get(),m.Get());
    if(!preserveNativeBindings)restore();
    hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return reject(hr);
    pending_.session=&session;pending_.index=frame;pending_.splitInputs=true;pending_.incomingMotion=incomingMotion;
    pending_.preserveNativeBindings=preserveNativeBindings;
    pending_.originalDepth=d;pending_.originalMotion=m;return S_OK;
}
HRESULT D3DFrameExecutor::refreshDuniaSplitDepth(FrameSession& session,uint32_t frame,ID3D11UnorderedAccessView* depth) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session!=&session||!pending_.splitInputs||
       !pending_.incomingMotion||pending_.index!=frame||pending_.depthRefreshed||!depth||!inputs_.depth)return E_INVALIDARG;
    D3D11_UNORDERED_ACCESS_VIEW_DESC u{};depth->GetDesc(&u);
    if(u.Format!=DXGI_FORMAT_R32_FLOAT||u.ViewDimension!=D3D11_UAV_DIMENSION_TEXTURE2D||u.Texture2D.MipSlice)return E_INVALIDARG;
    ComPtr<ID3D11Texture2D> d;
    if(!snapshotSource(depth,device_.Get(),inputs_.width,inputs_.height,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32_TYPELESS,d))return E_INVALIDARG;
    ID3D11Texture2D* resources[]{d.Get(),pending_.originalDepth.Get(),pending_.originalMotion.Get(),inputs_.color.Get(),inputs_.depth.Get(),inputs_.motion.Get()};
    if(!distinctResources(resources))return E_INVALIDARG;
    ComPtr<ID3D11Predicate> predicate;BOOL value{};context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate)return E_INVALIDARG;
    auto hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    context_->CopyResource(inputs_.depth.Get(),d.Get());
    hr=device_->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    pending_.depthRefreshed=true;return S_OK;
}
Reply D3DFrameExecutor::stageDuniaSplitPostFx(FrameSession& session,D3DFrame f,ID3D11ShaderResourceView* color,
    const DuniaTemporalRaw& raw,const DuniaConvention& convention,const CameraTransforms& camera,
    const DuniaFrameEvidence& evidence,ID3D11PixelShader* producer,bool routeVerified,const DuniaIncomingMotionEvidence* incoming,bool allowDirectScene) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session!=&session||!pending_.splitInputs)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"split snapshot ownership"};
    auto p=std::move(pending_);pending_={};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!routeVerified||(p.depthRefreshed&&!(incoming&&incoming->cameraOnly))||p.incomingMotion!=(incoming!=nullptr)||f.cameraOnlyDiagnostic!=(incoming&&incoming->cameraOnly)||
       p.index!=f.index||f.index!=evidence.frame||inputs_.width!=evidence.renderWidth||inputs_.height!=evidence.renderHeight)
        return reject(Outcome::missing_evidence,"split snapshot frame or route");
    auto assembled=assembleDunia(session,f,raw,convention,camera,evidence);
    if(assembled.outcome!=Outcome::ready)return assembled;
    if(f.color||f.depth||f.motion||!producer||!typedSrv(color,DXGI_FORMAT_R16G16B16A16_FLOAT))
        return reject(Outcome::invalid_resources,"split snapshot source");
    ComPtr<ID3D11Texture2D> scene;ComPtr<ID3D11Device> shaderDevice;
    producer->GetDevice(shaderDevice.GetAddressOf());
    TextureInfo sceneInfo;
    if(!sameObject(shaderDevice.Get(),device_.Get())||
       !snapshotSource(color,device_.Get(),inputs_.width,inputs_.height,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_TYPELESS,scene)||
       !describe(scene.Get(),device_.Get(),Role::postFxSource,sceneInfo))
        return reject(Outcome::invalid_resources,"split snapshot geometry");
    // Direct input is explicit, limited to the exact currently bound scene
    // and producer at synchronous same-context evaluation. No typeless or
    // incompatible native texture is passed to the SDK. Other hosts retain
    // the isolated copy; an ineligible direct request uses that same fallback.
    bool direct=false,boundSource=false;
    if(allowDirectScene||p.preserveNativeBindings){
        ComPtr<ID3D11PixelShader> boundPs;context_->PSGetShader(boundPs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11ShaderResourceView> boundScene;context_->PSGetShaderResources(0,1,boundScene.GetAddressOf());
        boundSource=sameObject(boundPs.Get(),producer)&&sameObject(boundScene.Get(),color);
        TextureInfo directInfo;
        direct=allowDirectScene&&boundSource&&describe(scene.Get(),device_.Get(),Role::color,directInfo)&&
            directInfo.desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&directInfo.desc.SampleDesc.Quality==0;
    }
    if(!direct&&FAILED(ensureInputStorage(inputs_.width,inputs_.height,true)))
        return reject(Outcome::api_failure,"split color allocation");
    // Retain original identities until evaluation. Reject aliases even if
    // the private copies themselves would not alias the supplied output.
    ID3D11Texture2D* resources[]{scene.Get(),p.originalDepth.Get(),p.originalMotion.Get(),
        inputs_.color.Get(),inputs_.depth.Get(),inputs_.motion.Get(),f.output,f.exposure};
    if(!distinctResources(resources))return reject(Outcome::invalid_resources,"split snapshot alias");
    ComPtr<IDXGIResource> outputResource;DXGI_USAGE usage=0;
    if(FAILED(f.output->QueryInterface(IID_PPV_ARGS(outputResource.GetAddressOf())))||
       FAILED(outputResource->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))
        return reject(Outcome::invalid_resources,"split snapshot output");
    ComPtr<ID3D11Predicate> predicate;BOOL value{};context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate||FAILED(device_->GetDeviceRemovedReason()))
        return reject(Outcome::api_failure,"split snapshot state");
    if(!direct){
        // As for the depth/motion copies, a dedicated native executor owns
        // the unbound destination. Exact current producer/t0 plus the
        // descriptor/alias/predication gates permit a read-only native copy.
        // Default hosts or unmatched bindings keep the isolated copy path.
        const bool preserve=p.preserveNativeBindings&&boundSource;
        if(!preserve&&!save())return reject(Outcome::api_failure,"split snapshot state");
        context_->CopyResource(inputs_.color.Get(),scene.Get());
        if(!preserve)restore();
        if(FAILED(device_->GetDeviceRemovedReason()))return reject(Outcome::api_failure,"split snapshot copy");
    }
    f.color=direct?scene.Get():inputs_.color.Get();f.depth=inputs_.depth.Get();f.motion=inputs_.motion.Get();
    if(incoming){
        // The raw snapshot must never be tagged as completed motion.
        if((!incoming->objectMotionVerified&&!incoming->cameraOnly)||!incoming->denseValid||
           incoming->cameraOnly!=evidence.cameraOnlyDiagnostic||(incoming->cameraOnly&&incoming->objectMotionVerified)||
           convention.storage!=MatrixStorage::columnMajor||convention.jitterUnits!=JitterUnits::verifiedRaster||
           evidence.motionUnits!=MotionUnits::normalized||!evidence.previousMinusCurrent||!evidence.motionYDown||
           evidence.motionJittered!=sl::Boolean::eFalse||evidence.cameraMotionIncluded!=sl::Boolean::eTrue)
            return reject(Outcome::missing_evidence,"incoming motion semantics");
        if(FAILED(ensureReconstructedMotion()))return reject(Outcome::api_failure,"incoming motion allocation");
        for(auto* other:resources)if(sameObject(reconstructedMotion_.Get(),other))
            return reject(Outcome::invalid_resources,"reconstructed motion alias");
        DuniaCameraMotion proof{};
        proof.camera=camera;proof.nativeMatrixColumnMajor=raw.currentToPrev;
        proof.rasterJitter=f.constants.jitterOffset;
        proof.frame=evidence.frame;proof.depthFrame=evidence.depthFrame;proof.motionFrame=evidence.motionFrame;
        proof.routeVerified=routeVerified;proof.rasterVerified=evidence.rasterProjectionVerified&&evidence.jitterAppliedVerified;
        proof.objectMotionVerified=incoming->objectMotionVerified;proof.depthVerified=evidence.depthVerified;
        proof.denseValid=incoming->denseValid;proof.safeBoundary=f.safeBoundary;
        proof.objectConvention=incoming->objectConvention;proof.zeroSentinelPreserved=incoming->zeroSentinelPreserved;proof.cameraOnly=incoming->cameraOnly;
        // assembleDunia above derived and verified this exact FP32 matrix
        // from the same camera and raw column-major witness. Reuse it only
        // for this synchronous reconstruction, never across frames.
        if(reconstructDuniaCameraMotionImpl(incomingDepthSrv_.Get(),incomingMotionSrv_.Get(),
             reconstructedMotion_.Get(),proof,&f.constants.clipToPrevClip)!=S_OK)
            return reject(Outcome::api_failure,"incoming motion reconstruction");
        f.motion=reconstructedMotion_.Get();
    }
    auto r=renderImpl(session,f,nullptr);
    if(r.outcome!=Outcome::rendered)return r;
    pending_.session=&session;pending_.index=f.index;pending_.postFx=true;
    pending_.nativeOutput=scene;pending_.result=f.output;pending_.shader=producer;
    return {Outcome::ready};
}
Reply D3DFrameExecutor::publishPostFx(FrameSession& session,uint32_t index,const D3DPostFxRoute& route,
    bool nativeSceneUnchanged,bool beforeHud) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session!=&session||!pending_.postFx)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"postfx publication ownership"};
    auto p=std::move(pending_);pending_={};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(index!=p.index||!session.currentEvaluatedFrame(index)||!nativeSceneUnchanged||!beforeHud||
       !sameObject(p.shader.Get(),route.producer))
        return reject(Outcome::missing_evidence,"postfx deferred provenance");
    D3DFrame f{};f.index=index;f.color=p.nativeOutput.Get();f.output=p.result.Get();
    f.safeBoundary=f.semanticsVerified=f.resolutionSeparated=f.hudSeparate=true;
    // Current bindings and all route attestations are revalidated by the same
    // path as immediate publication; never evaluate or tag a second time.
    return renderPostFxImpl(session,f,route,true);
}
Reply D3DFrameExecutor::renderPostFx(FrameSession& session,const D3DFrame& f,const D3DPostFxRoute& route) {
    return renderPostFxImpl(session,f,route,false);
}
Reply D3DFrameExecutor::validatePostFx(FrameSession& session,const D3DFrame& f,const D3DPostFxRoute& route) noexcept {
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!route.routeVerified||!route.geometryVerified||!route.sameColorEncoding||!route.auxiliaryInputsVerified||
       !f.safeBoundary||!f.semanticsVerified||!f.resolutionSeparated||!f.hudSeparate)
        return reject(Outcome::missing_evidence,"postfx host evidence");
    if(!route.producer||!route.reconstructed||!route.targets||!route.vertexCount||
       route.startVertex>UINT(-1)-route.vertexCount)
        return reject(Outcome::invalid_resources,"postfx route");
    TextureInfo input,output;
    if(!describe(f.color,device_.Get(),Role::postFxSource,input)||
       !describe(f.output,device_.Get(),Role::output,output)||sameObject(f.color,f.output))
        return reject(Outcome::invalid_resources,"postfx FP16 resources");
    // A valid output-sized MRT pair does not prove the scene is rendered
    // at the SDK's input extent. Reject wrong-resolution inputs before
    // evaluation or publication, for SR as well as native DLAA.
    sl::DLSSOptimalSettings optimal{};
    if(!session.preparedSettings(optimal))
        return reject(Outcome::disabled,"postfx session not prepared");
    if(input.desc.Width!=optimal.optimalRenderWidth||input.desc.Height!=optimal.optimalRenderHeight||
       !compatibleModeGeometry(input.desc.Width,input.desc.Height,output.desc.Width,output.desc.Height,session.nativeResolutionMode()))
        return reject(Outcome::invalid_resources,"postfx render/output extent");
    auto fp16View=[&](ID3D11ShaderResourceView* view,ID3D11Texture2D* expected){
        if(!view)return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};view->GetDesc(&vd);
        ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        return sameObject(resource.Get(),expected)&&vd.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&
            vd.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&vd.Texture2D.MostDetailedMip==0&&vd.Texture2D.MipLevels==1;
    };
    ComPtr<ID3D11PixelShader> ps;context_->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    ComPtr<ID3D11ShaderResourceView> original;context_->PSGetShaderResources(0,1,original.GetAddressOf());
    if(!sameObject(ps.Get(),route.producer)||!fp16View(original.Get(),f.color)||!fp16View(route.reconstructed,f.output))
        return reject(Outcome::invalid_resources,"postfx shader or t0 identity");
    const auto& targets=*route.targets;
    const bool redirect=route.privateOutput!=nullptr;
    if(redirect!=route.privateOutputVerified||
       (redirect&&(session.nativeResolutionMode()||route.preserveNativeMsaaVerified||
          !route.viewport0OnlyVerified||!route.viewport0Vertex)))
        return reject(Outcome::missing_evidence,"postfx private SR contract");
    const UINT targetWidth=redirect?input.desc.Width:output.desc.Width;
    const UINT targetHeight=redirect?input.desc.Height:output.desc.Height;
    const UINT samples=route.preserveNativeMsaaVerified?2u:1u;
    D3D11_TEXTURE2D_DESC nativeColorDesc{};
    if(targets.color)targets.color->GetDesc(&nativeColorDesc);
    const UINT quality=samples==2?nativeColorDesc.SampleDesc.Quality:0u;
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> depth;
    context_->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,raw,depth.GetAddressOf());
    ComPtr<ID3D11RenderTargetView> views[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
    unsigned n=0;for(unsigned i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i){views[i].Attach(raw[i]);if(views[i])++n;}
    auto attachment=[&](ID3D11RenderTargetView* v,ID3D11RenderTargetView* expected,ID3D11Texture2D* texture,DXGI_FORMAT format,UINT width,UINT height){
        if(!v||!texture||!sameObject(v,expected))return false;
        ComPtr<ID3D11Resource> resource;v->GetResource(resource.GetAddressOf());
        ComPtr<ID3D11Device> owner;texture->GetDevice(owner.GetAddressOf());
        D3D11_TEXTURE2D_DESC td{};texture->GetDesc(&td);
        D3D11_RENDER_TARGET_VIEW_DESC vd{};v->GetDesc(&vd);
        // The native single-sample publication gate already admits these
        // exact typeless families with typed UNORM views. Keep the legacy
        // preserved-MSAA allocation contract unchanged.
        const bool compatibleBase=td.Format==format||(samples==1&&
            ((format==DXGI_FORMAT_B8G8R8A8_UNORM&&td.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS)||
             (format==DXGI_FORMAT_R8_UNORM&&td.Format==DXGI_FORMAT_R8_TYPELESS)));
        return sameObject(owner.Get(),device_.Get())&&sameObject(resource.Get(),texture)&&
            td.Width==width&&td.Height==height&&td.MipLevels==1&&td.ArraySize==1&&
            td.SampleDesc.Count==samples&&td.SampleDesc.Quality==quality&&compatibleBase&&td.Usage==D3D11_USAGE_DEFAULT&&
            !td.CPUAccessFlags&&!td.MiscFlags&&vd.Format==format&&
            (samples==2?vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS:
                vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&vd.Texture2D.MipSlice==0);
    };
    if(depth||n!=2||!attachment(views[0].Get(),targets.colorRtv.Get(),targets.color.Get(),DXGI_FORMAT_B8G8R8A8_UNORM,targetWidth,targetHeight)||
       !attachment(views[1].Get(),targets.luminanceRtv.Get(),targets.luminance.Get(),DXGI_FORMAT_R8_UNORM,targetWidth,targetHeight))
        return reject(Outcome::invalid_resources,"postfx MRT pair");
    if(redirect){
        const auto& dest=*route.privateOutput;
        if(!attachment(dest.colorRtv.Get(),dest.colorRtv.Get(),dest.color.Get(),DXGI_FORMAT_B8G8R8A8_UNORM,output.desc.Width,output.desc.Height)||
           !attachment(dest.luminanceRtv.Get(),dest.luminanceRtv.Get(),dest.luminance.Get(),DXGI_FORMAT_R8_UNORM,output.desc.Width,output.desc.Height))
            return reject(Outcome::invalid_resources,"postfx private MRT pair");
        for(auto* texture:{dest.color.Get(),dest.luminance.Get()}){
            if(sameObject(texture,targets.color.Get())||sameObject(texture,targets.luminance.Get())||
               sameObject(texture,f.color)||sameObject(texture,f.output))
                return reject(Outcome::invalid_resources,"postfx private MRT alias");
            ComPtr<IDXGIResource> dx;DXGI_USAGE usage{};
            if(FAILED(texture->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||FAILED(dx->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))
                return reject(Outcome::invalid_resources,"postfx private backbuffer");
        }
        // Binding a private RTV must not implicitly unbind a game SRV.
        // Inspect all shader stages, only on this explicit redirected path.
        auto aliases=[&](auto getter){
            ID3D11ShaderResourceView* bound[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
            (context_.Get()->*getter)(0,D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT,bound);
            bool alias=false;
            for(auto* raw:bound)if(raw){
                ComPtr<ID3D11ShaderResourceView> view;view.Attach(raw);
                ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
                if(sameObject(resource.Get(),dest.color.Get())||sameObject(resource.Get(),dest.luminance.Get()))alias=true;
            }
            return alias;
        };
        if(aliases(&ID3D11DeviceContext::VSGetShaderResources)||aliases(&ID3D11DeviceContext::HSGetShaderResources)||
           aliases(&ID3D11DeviceContext::DSGetShaderResources)||aliases(&ID3D11DeviceContext::GSGetShaderResources)||
           aliases(&ID3D11DeviceContext::PSGetShaderResources)||aliases(&ID3D11DeviceContext::CSGetShaderResources))
            return reject(Outcome::invalid_resources,"postfx private MRT bound as input");
        // No UAV alias: private attachments must be conventional RTV/SRV
        // allocations, not UAV-capable resources.
        for(auto* texture:{dest.color.Get(),dest.luminance.Get()}){
            D3D11_TEXTURE2D_DESC td{};texture->GetDesc(&td);
            if(td.BindFlags!=(D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE))
                return reject(Outcome::invalid_resources,"postfx private MRT bind flags");
        }
    }
    // Full overwrite is required for both the native 1x DLAA route and the
    // preserved 2x MSAA route. Never override the engine's OM state.
    {
        ComPtr<ID3D11BlendState> blend;float factors[4]{};UINT mask=0;
        context_->OMGetBlendState(blend.GetAddressOf(),factors,&mask);
        const UINT requiredSamples=(1u<<samples)-1u; // validated 1 or 2
        if((mask&requiredSamples)!=requiredSamples)
            return reject(Outcome::missing_evidence,"postfx sample mask");
        if(blend){
            D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);
            if(bd.AlphaToCoverageEnable)return reject(Outcome::missing_evidence,"postfx alpha coverage");
            for(UINT i=0;i<2;++i){
                const auto& rt=bd.RenderTarget[bd.IndependentBlendEnable?i:0];
                const UINT required=i?D3D11_COLOR_WRITE_ENABLE_RED:D3D11_COLOR_WRITE_ENABLE_ALL;
                if(rt.BlendEnable||(rt.RenderTargetWriteMask&required)!=required)
                    return reject(Outcome::missing_evidence,"postfx blend or write mask");
            }
            ComPtr<ID3D11BlendState1> blend1;
            if(SUCCEEDED(blend.As(&blend1))){
                D3D11_BLEND_DESC1 bd1{};blend1->GetDesc1(&bd1);
                for(UINT i=0;i<2;++i)if(bd1.RenderTarget[bd1.IndependentBlendEnable?i:0].LogicOpEnable)
                    return reject(Outcome::missing_evidence,"postfx logic operation");
            }
        }
    }
    // Multiple bound viewports do not imply multiple rasterized regions.
    // Never guess a selected index from extent or rewrite the viewport array.
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT count=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    context_->RSGetViewports(&count,vps);
    if(!count||count>D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE)
        return reject(Outcome::missing_evidence,"postfx viewport count");
    // An explicit final-stage attestation is a contract even with one
    // viewport. A single viewport cannot prove the expected producer or
    // rule out a downstream stage changing the actual raster geometry.
    if(count>1||route.viewport0OnlyVerified||route.viewport0Vertex){
        if(!route.viewport0OnlyVerified||!route.viewport0Vertex)
            return reject(Outcome::missing_evidence,"postfx viewport routing");
        ComPtr<ID3D11VertexShader> vs;context_->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11HullShader> hs;context_->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11DomainShader> ds;context_->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11GeometryShader> gs;context_->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        if(!sameObject(vs.Get(),route.viewport0Vertex)||hs||ds||gs)
            return reject(Outcome::missing_evidence,"postfx viewport shader stages");
    }
    const auto& vp=vps[0];
    if(vp.TopLeftX!=0||vp.TopLeftY!=0||vp.Width!=float(targetWidth)||
       vp.Height!=float(targetHeight)||vp.MinDepth!=0||vp.MaxDepth!=1)
        return reject(Outcome::missing_evidence,"postfx viewport");
    // This route expects full target coverage. Do not accept a clipped or
    // wireframe draw just because the selected viewport has full extent.
    ComPtr<ID3D11RasterizerState> raster;context_->RSGetState(raster.GetAddressOf());
    if(raster){
        D3D11_RASTERIZER_DESC rd{};raster->GetDesc(&rd);
        if(rd.FillMode!=D3D11_FILL_SOLID||
           (rd.ScissorEnable&&(redirect||samples!=1||!fc4native::fullScissorRects(context_.Get(),targetWidth,targetHeight,1))))
            return reject(Outcome::missing_evidence,"postfx scissor or wireframe");
    }
    ComPtr<ID3D11Predicate> predicate;BOOL value=FALSE;context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate)return reject(Outcome::missing_evidence,"postfx predication");
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};context_->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool sideEffects=false;for(auto* b:so)if(b){sideEffects=true;b->Release();}
    const UINT slots=device_->GetFeatureLevel()>=D3D_FEATURE_LEVEL_11_1?D3D11_1_UAV_SLOT_COUNT:D3D11_PS_CS_UAV_REGISTER_COUNT;
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT-2]{};
    context_->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,2,slots-2,uavs);
    for(auto* u:uavs)if(u){sideEffects=true;u->Release();}
    if(sideEffects)return reject(Outcome::missing_evidence,"postfx side effects");
    return {Outcome::ready};
}
Reply D3DFrameExecutor::preflightSplitPostFx(FrameSession& session,uint32_t frame,ID3D11ShaderResourceView* scene,
    ID3D11Texture2D* output,const D3DPostFxRoute& route) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session!=&session||
       !pending_.splitInputs||pending_.index!=frame)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"split preflight ownership or frame"};
    ComPtr<ID3D11Resource> resource;ComPtr<ID3D11Texture2D> texture;
    if(scene)scene->GetResource(resource.GetAddressOf());
    if(!resource||FAILED(resource.As(&texture))){
        session.invalidateHistory();return {Outcome::invalid_resources,sl::Result::eErrorInvalidParameter,"split scene resource"};
    }
    D3D11_TEXTURE2D_DESC sceneDesc{};texture->GetDesc(&sceneDesc);
    if(sceneDesc.Width!=inputs_.width||sceneDesc.Height!=inputs_.height){
        session.invalidateHistory();
        return {Outcome::invalid_resources,sl::Result::eErrorInvalidParameter,"split scene/temporal extent"};
    }
    D3DFrame f{};f.index=frame;f.color=texture.Get();f.output=output;
    f.safeBoundary=f.semanticsVerified=f.resolutionSeparated=f.hudSeparate=true;
    // The managed caller has independently checked these four flags.
    return validatePostFx(session,f,route);
}
Reply D3DFrameExecutor::renderPostFxImpl(FrameSession& session,const D3DFrame& f,const D3DPostFxRoute& route,bool alreadyEvaluated) {
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)
        return {Outcome::api_failure,sl::Result::eErrorInvalidState,"postfx ownership or pending handoff"};
    const auto valid=validatePostFx(session,f,route);
    if(valid.outcome!=Outcome::ready)return valid;
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    ComPtr<ID3D11ShaderResourceView> original;context_->PSGetShaderResources(0,1,original.GetAddressOf());
    // Evaluation occurs in the existing isolated state scope. A failure
    // does not execute the post-FX draw and never writes these MRTs.
    if(!alreadyEvaluated){
        auto result=renderImpl(session,f,nullptr);
        if(result.outcome!=Outcome::rendered)return result;
        // The direct route evaluated since its initial validation. Recheck
        // the attested producer and bindings before any native MRT writes.
        // The split route already validates after its separate evaluation.
        if(route.viewport0OnlyVerified){
            const auto restored=validatePostFx(session,f,route);
            if(restored.outcome!=Outcome::ready)return restored;
        }
    }
    if(!session.currentEvaluatedFrame(f.index)||FAILED(device_->GetDeviceRemovedReason()))
        return reject(Outcome::api_failure,"postfx evaluation state");
    auto* replacement=route.reconstructed;context_->PSSetShaderResources(0,1,&replacement);
    ComPtr<ID3D11ShaderResourceView> bound;context_->PSGetShaderResources(0,1,bound.GetAddressOf());
    if(!sameObject(bound.Get(),replacement)){
        auto* restore=original.Get();context_->PSSetShaderResources(0,1,&restore);
        return reject(Outcome::invalid_resources,"postfx SRV binding conflict");
    }
    if(route.privateOutput){
        // The original render-sized targets must remain available for the
        // real native compose. Temporarily redirect the same verified draw
        // to private output-sized MRTs and viewport 0. Preserve the entire
        // viewport array, rasterizer, samplers, shaders and other inputs.
        D3D11_VIEWPORT saved[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        UINT count=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        context_->RSGetViewports(&count,saved);
        D3D11_TEXTURE2D_DESC extent{};f.output->GetDesc(&extent);
        const D3D11_VIEWPORT full{0,0,float(extent.Width),float(extent.Height),0,1};
        ID3D11RenderTargetView* privateViews[]{route.privateOutput->colorRtv.Get(),route.privateOutput->luminanceRtv.Get()};
        ID3D11RenderTargetView* nativeViews[]{route.targets->colorRtv.Get(),route.targets->luminanceRtv.Get()};
        context_->OMSetRenderTargets(2,privateViews,nullptr);
        context_->RSSetViewports(1,&full);
        ID3D11RenderTargetView* raw[2]{};context_->OMGetRenderTargets(2,raw,nullptr);
        ComPtr<ID3D11RenderTargetView> a,b;a.Attach(raw[0]);b.Attach(raw[1]);
        const bool bound=sameObject(a.Get(),privateViews[0])&&sameObject(b.Get(),privateViews[1]);
        if(bound)context_->Draw(route.vertexCount,route.startVertex);
        context_->OMSetRenderTargets(2,nativeViews,nullptr);
        context_->RSSetViewports(count,saved);
        auto* restore=original.Get();context_->PSSetShaderResources(0,1,&restore);
        if(!bound)return reject(Outcome::invalid_resources,"postfx private MRT binding");
        return {Outcome::rendered}; // only private draw submitted
    }
    // No CopyResource, new shader, viewport change or override of other inputs.
    context_->Draw(route.vertexCount,route.startVertex);
    auto* restore=original.Get();context_->PSSetShaderResources(0,1,&restore);
    return {Outcome::rendered}; // submitted; a later device loss cannot be rolled back
}
Reply D3DFrameExecutor::renderImpl(FrameSession& session,const D3DFrame& f,ID3D11Texture2D* destination) {
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!context_||GetCurrentThreadId()!=owner_||active_||pending_.session)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership or pending handoff"};
    if(!f.safeBoundary||!f.semanticsVerified||!f.resolutionSeparated||!f.hudSeparate)return reject(Outcome::missing_evidence,"host evidence");
    TextureInfo color,output,depth,motion,exposure;
    if(!describe(f.color,device_.Get(),Role::color,color)||!describe(f.output,device_.Get(),Role::output,output)||
       !describe(f.depth,device_.Get(),Role::depth,depth)||!describe(f.motion,device_.Get(),Role::motion,motion)||
       (!f.autoExposure&&!describe(f.exposure,device_.Get(),Role::exposure,exposure)))return reject(Outcome::invalid_resources,"D3D11 descriptors");
    ID3D11Texture2D* textures[]{f.color,f.output,f.depth,f.motion,f.autoExposure?nullptr:f.exposure};
    if(!distinctResources(textures))return reject(Outcome::invalid_resources,"resource alias");
    if(destination){
        TextureInfo target;
        if(!describe(destination,device_.Get(),Role::destination,target)||
           target.desc.Width!=output.desc.Width||target.desc.Height!=output.desc.Height||
           target.desc.SampleDesc.Quality!=output.desc.SampleDesc.Quality)
            return reject(Outcome::invalid_resources,"scene destination descriptors");
        for(auto* resource:textures)if(sameObject(destination,resource))return reject(Outcome::invalid_resources,"scene destination alias");
    }
    Frame frame{};frame.color=color.view();frame.output=output.view();frame.depth=depth.view();frame.motion=motion.view();frame.exposure=exposure.view();
    // Pass the base immediate context interface, not an arbitrary native pointer.
    frame.context=static_cast<ID3D11DeviceContext*>(context_.Get());frame.index=f.index;frame.constants=f.constants;
    frame.semanticsVerified=frame.resolutionSeparated=frame.stateRestoreReady=frame.hudSeparate=true;
    frame.colorHDR=f.hdr;frame.autoExposure=f.autoExposure;frame.preExposure=f.preExposure;
    auto* base=static_cast<ID3D11DeviceContext*>(context_.Get());
    if(timingEnabled_)timing_.Poll(base);
    FC5::GPUProbe::Scope timer(timing_,device_.Get(),base,timingEnabled_);
    struct Publication {D3DFrameExecutor* exec;ID3D11Texture2D* source;ID3D11Texture2D* destination;FC5::GPUProbe::Scope* timer;FC5::PerfCounter::Clock::time_point start{};bool saved{},restored{},published{},fault{};};
    Publication publication{this,f.output,destination,&timer};
    FrameHooks hooks{&publication,
      [](void* p) noexcept{
          auto& r=*static_cast<Publication*>(p);
          if(r.saved||r.fault){r.fault=true;return false;}
          if(!r.exec->save())return false;
          r.saved=true;r.timer->Mark(1);
          if(r.exec->timingEnabled_)r.start=FC5::PerfCounter::Clock::now();
          return true;
      },
      [](void* p) noexcept{
          auto& r=*static_cast<Publication*>(p);
          if(!r.saved||r.restored||!r.exec->active_){r.fault=true;return;}
          if(r.exec->timingEnabled_)r.exec->evaluationWall_.Add(r.start);
          r.timer->Mark(2);r.exec->restore();r.restored=true;
      },
      [](void* p) noexcept{
          auto& request=*static_cast<Publication*>(p);auto& exec=*request.exec;
          if(request.fault||!request.saved||!request.restored||request.published||exec.active_){request.fault=true;return false;}
          if(FAILED(exec.device_->GetDeviceRemovedReason()))return false;
          if(!request.destination){request.published=true;return true;}
          // Same immediate context orders the copy after evaluation. Clear
          // bindings in isolated context state before touching destination.
          if(!exec.save())return false;
          exec.context_->CopyResource(request.destination,request.source);
          exec.restore();
          request.published=SUCCEEDED(exec.device_->GetDeviceRemovedReason());return request.published;
      },
      [](void*) noexcept{}};
    // Native callback deliberately does not render: caller runs its original
    // rendering path on every non-rendered result. Publication is opt-in and
    // only executes after successful evaluation and original state restoration.
    try{
        auto result=session.render(frame,hooks);
        // A backend may return normally after saving state but before
        // restoring it. Never leak the scratch context into native fallback.
        const bool invalid=active_||publication.fault||
            (result.outcome==Outcome::rendered&&(!publication.saved||!publication.restored||!publication.published));
        if(invalid){restore();timer.Cancel();session.invalidateHistory();return {Outcome::api_failure,sl::Result::eErrorInvalidState,"evaluation callback sequence"};}
        if(result.outcome!=Outcome::rendered)timer.Cancel();
        return result;
    }catch(...){timer.Cancel();restore();session.invalidateHistory();return {Outcome::api_failure,sl::Result::eErrorInvalidState,"evaluation exception"};}
}
}
#endif
