#include "d3d11_frame.hpp"
#include "render_geometry.hpp"
#ifdef _WIN32
namespace fc4 {
namespace {
bool sameObject(IUnknown* a,IUnknown* b) noexcept {
    ComPtr<IUnknown> x,y;
    return a&&b&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(x.GetAddressOf())))&&SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(y.GetAddressOf())))&&x.Get()==y.Get();
}
enum class Role { color,output,depth,motion,exposure,destination };
bool describe(ID3D11Texture2D* texture,ID3D11Device* device,Role role,TextureInfo& out) noexcept {
    if(!texture||!describeTexture(texture,out))return false;
    ComPtr<ID3D11Device> owner;texture->GetDevice(owner.GetAddressOf());
    const auto& d=out.desc;
    if(!sameObject(owner.Get(),device)||d.ArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count!=1||
       d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags)return false;
    if(role==Role::destination)return d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT;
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
HRESULT createRenderTargets(ID3D11Device* d,UINT rw,UINT rh,UINT ow,UINT oh,D3DRenderTargets& out) noexcept {
    if(!d||!out.empty()||!compatibleRenderGeometry(rw,rh,ow,oh)||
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
Reply D3DFrameExecutor::render(Session& session,const D3DFrame& f) {
    return renderImpl(session,f,nullptr);
}
Reply D3DFrameExecutor::renderTo(Session& session,const D3DFrame& f,ID3D11Texture2D* destination) {
    if(!context_||GetCurrentThreadId()!=owner_||active_)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership"};
    if(!destination){session.invalidateHistory();return {Outcome::invalid_resources,sl::Result::eErrorInvalidParameter,"missing scene destination"};}
    return renderImpl(session,f,destination);
}
Reply D3DFrameExecutor::renderDuniaTo(Session& session,D3DFrame f,const DuniaTemporalRaw& raw,const DuniaConvention& convention,
    const CameraTransforms& camera,const DuniaFrameEvidence& evidence,ID3D11Texture2D* destination) {
    if(!context_||GetCurrentThreadId()!=owner_||active_)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership"};
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    sl::DLSSOptimalSettings optimal{};
    if(!session.preparedSettings(optimal))return reject(Outcome::disabled,"session not prepared");
    if(!f.semanticsVerified||!f.safeBoundary||!f.resolutionSeparated||!f.hudSeparate)return reject(Outcome::missing_evidence,"host evidence");
    if(f.index!=evidence.frame)return reject(Outcome::missing_evidence,"Dunia frame index");
    TextureInfo output;
    if(!describe(f.output,device_.Get(),Role::output,output)||
       evidence.renderWidth!=optimal.optimalRenderWidth||evidence.renderHeight!=optimal.optimalRenderHeight||
       evidence.outputWidth!=output.desc.Width||evidence.outputHeight!=output.desc.Height)
        return reject(Outcome::invalid_resources,"Dunia frame extent");
    switch(assembleDuniaFrameConstants(raw,convention,camera,evidence,f.constants)){
    case TemporalAssembly::ready:break;
    case TemporalAssembly::missingEvidence:case TemporalAssembly::frameMismatch:return reject(Outcome::missing_evidence,"Dunia temporal evidence");
    case TemporalAssembly::geometryMismatch:return reject(Outcome::invalid_resources,"Dunia temporal geometry");
    default:return reject(Outcome::invalid_constants,"Dunia temporal constants");
    }
    return renderTo(session,f,destination);
}
Reply D3DFrameExecutor::renderImpl(Session& session,const D3DFrame& f,ID3D11Texture2D* destination) {
    auto reject=[&](Outcome o,const char* stage){session.invalidateHistory();return Reply{o,sl::Result::eErrorInvalidParameter,stage};};
    if(!context_||GetCurrentThreadId()!=owner_||active_)return {Outcome::api_failure,sl::Result::eErrorInvalidState,"context ownership"};
    if(!f.safeBoundary||!f.semanticsVerified||!f.resolutionSeparated||!f.hudSeparate)return reject(Outcome::missing_evidence,"host evidence");
    TextureInfo color,output,depth,motion,exposure;
    if(!describe(f.color,device_.Get(),Role::color,color)||!describe(f.output,device_.Get(),Role::output,output)||
       !describe(f.depth,device_.Get(),Role::depth,depth)||!describe(f.motion,device_.Get(),Role::motion,motion)||
       (!f.autoExposure&&!describe(f.exposure,device_.Get(),Role::exposure,exposure)))return reject(Outcome::invalid_resources,"D3D11 descriptors");
    ID3D11Texture2D* textures[]{f.color,f.output,f.depth,f.motion,f.autoExposure?nullptr:f.exposure};
    for(unsigned i=0;i<5;++i)for(unsigned j=i+1;j<5;++j)if(sameObject(textures[i],textures[j]))return reject(Outcome::invalid_resources,"resource alias");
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
    struct Publication {D3DFrameExecutor* exec;ID3D11Texture2D* source;ID3D11Texture2D* destination;};
    Publication publication{this,f.output,destination};
    FrameHooks hooks{&publication,
      [](void* p) noexcept{return static_cast<Publication*>(p)->exec->save();},
      [](void* p) noexcept{static_cast<Publication*>(p)->exec->restore();},
      [](void* p) noexcept{
          auto& request=*static_cast<Publication*>(p);auto& exec=*request.exec;
          if(FAILED(exec.device_->GetDeviceRemovedReason()))return false;
          if(!request.destination)return true;
          // Same immediate context orders the copy after evaluation. Clear
          // bindings in isolated context state before touching destination.
          if(!exec.save())return false;
          exec.context_->CopyResource(request.destination,request.source);
          exec.restore();
          return SUCCEEDED(exec.device_->GetDeviceRemovedReason());
      },
      [](void*) noexcept{}};
    // Native callback deliberately does not render: caller runs its original
    // rendering path on every non-rendered result. Publication is opt-in and
    // only executes after successful evaluation and original state restoration.
    try{return session.render(frame,hooks);}catch(...){restore();session.invalidateHistory();return {Outcome::api_failure,sl::Result::eErrorInvalidState,"evaluation exception"};}
}
}
#endif
