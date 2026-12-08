#include "session.hpp"
#include "render_geometry.hpp"
#include <cmath>
#include <type_traits>
namespace fc4 {
namespace {
using R=sl::Result;
Reply error(R r,const char* s){return {Outcome::api_failure,r,s};}
bool projectIdentity(const char* id,const char* version) noexcept {
    if(!id||!version||!*version)return false;
    bool nonzero=false;
    for(unsigned i=0;i<36;++i){
        const char c=id[i];if(!c)return false;
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else {if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
              if(c!='0')nonzero=true;}
    }
    if(id[36]||!nonzero)return false;
    unsigned n=0;for(;version[n];++n)if(n>=127||version[n]<32||version[n]>126)return false;
    return n!=0;
}
}
Reply Session::reject(R r,const char* s) noexcept{phase_=Phase::failed;return error(r,s);}
Reply Session::start(const wchar_t** paths,uint32_t count,uint32_t appId,const char* projectId,bool beforeGraphics,const char* engineVersion){
    if(!cfg_.enabled)return {Outcome::disabled};
    if(phase_!=Phase::idle)return error(R::eErrorInvalidState,"start phase");
    // Explicit mutually exclusive identity modes. Never use the SDK's temporary
    // numeric ID as an application identity or borrow another title's ID.
    const bool identity=appId?(!projectId&&!engineVersion):projectIdentity(projectId,engineVersion);
    if((!cfg_.width!=!cfg_.height)||cfg_.width>16384||cfg_.height>16384||!validMode(cfg_.mode)||!beforeGraphics||!identity||!count||!paths||!api_.core.init||!api_.core.shutdown||!api_.core.device||!api_.core.supported||!api_.core.upgrade||!api_.feature)return reject(R::eErrorInvalidParameter,"init prerequisites");
    for(uint32_t i=0;i<count;++i)if(!paths[i]||!*paths[i])return reject(R::eErrorInvalidParameter,"plugin path");
    auto p=preferences(paths,count,appId,projectId,engineVersion,cfg_.reflex);
    auto r=api_.core.init(p,sl::kSDKVersion);
    if(r!=R::eOk)return reject(r,"slInit");
    initialized_=true; phase_=Phase::initialized;return {Outcome::ready};
}
Reply Session::bindDevice(void* device,const sl::AdapterInfo& info){
    if(phase_!=Phase::initialized)return error(R::eErrorInvalidState,"device phase");
    if(!device||!info.deviceLUID||info.deviceLUIDSizeInBytes!=8||info.vkPhysicalDevice)return reject(R::eErrorInvalidParameter,"D3D adapter LUID");
    auto r=api_.core.device(device);if(r!=R::eOk)return reject(r,"slSetD3DDevice");
    r=api_.core.supported(sl::kFeatureDLSS,info);if(r!=R::eOk)return reject(r,"slIsFeatureSupported");
    if(cfg_.reflex&&api_.core.supported(sl::kFeatureReflex,info)==R::eOk&&api_.core.supported(sl::kFeaturePCL,info)==R::eOk){
        ReflexApi a{};a.token=api_.core.token;
        auto resolve=[&](sl::Feature feature,const char* name,auto& function){
            void* p=nullptr;if(api_.feature(feature,name,p)!=R::eOk||!p)return false;
            function=reinterpret_cast<std::remove_reference_t<decltype(function)>>(p);return true;
        };
        if(resolve(sl::kFeatureReflex,"slReflexGetState",a.state)&&resolve(sl::kFeatureReflex,"slReflexSetOptions",a.options)&&
           resolve(sl::kFeatureReflex,"slReflexSleep",a.sleep)&&resolve(sl::kFeaturePCL,"slPCLSetMarker",a.marker)&&
           resolve(sl::kFeaturePCL,"slPCLGetState",a.pclState))reflex_.initialize(a);
    }
    phase_=Phase::device_bound;return {Outcome::ready};
}
Reply Session::setInitialOutput(uint32_t w,uint32_t h) noexcept {
    if(phase_!=Phase::device_bound||cfg_.width||cfg_.height||!w||!h||w>16384||h>16384)
        return error(R::eErrorInvalidParameter,"initial output extent");
    cfg_.width=w;cfg_.height=h;return {Outcome::ready};
}
Reply Session::bindPresentation(Presentation& p,bool beforeFirstUse){
    if(phase_!=Phase::device_bound)return error(R::eErrorInvalidState,"presentation phase");
    if(!cfg_.width||!cfg_.height)return error(R::eErrorInvalidState,"initial output not configured");
    if(!p.nativeInterface||p.upgraded||!beforeFirstUse)return reject(R::eErrorInvalidParameter,"swapchain prerequisites");
    // In/out pointer must be returned to caller; SDK defines COM ownership. Never substitute guessed proxy.
    auto r=api_.core.upgrade(&p.nativeInterface);if(r!=R::eOk)return reject(r,"slUpgradeInterface");
    if(!p.nativeInterface)return reject(R::eErrorInvalidState,"null upgraded swapchain");
    p.upgraded=true;phase_=Phase::presentation_bound;return {Outcome::ready};
}
Reply Session::queryOptimal(bool hdr,bool autoExposure,float preExposure,sl::DLSSOptimalSettings& out){
    out={};
    if(phase_!=Phase::device_bound&&phase_!=Phase::presentation_bound)return error(R::eErrorInvalidState,"query phase");
    if(!cfg_.width||!cfg_.height||!std::isfinite(preExposure)||preExposure<=0||preExposure==sl::INVALID_FLOAT)
        return error(R::eErrorInvalidParameter,"query options");
    void* ptr=nullptr;auto r=api_.feature(sl::kFeatureDLSS,"slDLSSGetOptimalSettings",ptr);
    if(r!=R::eOk||!ptr)return error(r==R::eOk?R::eErrorMissingOrInvalidAPI:r,"optimal export");
    auto fn=reinterpret_cast<PFun_slDLSSGetOptimalSettings*>(ptr);
    sl::DLSSOptimalSettings s{};
    auto options=optionsFor(cfg_,hdr,autoExposure,preExposure);
    r=fn(options,s);if(r!=R::eOk)return error(r,"optimal");
    if(!compatibleModeGeometry(s.optimalRenderWidth,s.optimalRenderHeight,cfg_.width,cfg_.height,cfg_.mode==QualityMode::dlaa))
        return error(R::eErrorInvalidParameter,"optimal resolution");
    out=s;return {Outcome::ready};
}
Reply Session::beginResize(bool graphicsQuiescent){
    if(phase_!=Phase::prepared||!adapter_||!graphicsQuiescent)
        return error(R::eErrorInvalidState,"resize prerequisites");
    historyResetRequired_=true;reflex_.invalidate();
    // Fail closed before SDK teardown; an exception must not leave an
    // apparently prepared session whose feature is partially released.
    phase_=Phase::failed;
    try{
        auto r=adapter_->release();
        if(r.outcome!=Outcome::ready)return reject(r.result,"resize release");
        adapter_.reset();phase_=Phase::resize_pending;return {Outcome::ready};
    }catch(...){return reject(R::eErrorInvalidState,"resize release exception");}
}
Reply Session::finishResize(uint32_t w,uint32_t h,bool hdr,bool automatic,float exposure){
    return finishResizeMode(w,h,cfg_.mode,hdr,automatic,exposure);
}
Reply Session::finishResizeMode(uint32_t w,uint32_t h,QualityMode mode,bool hdr,bool automatic,float exposure){
    if(phase_!=Phase::resize_pending)return error(R::eErrorInvalidState,"resize phase");
    if(!validMode(mode)||!w||!h||w>16384||h>16384||!std::isfinite(exposure)||exposure<=0||exposure==sl::INVALID_FLOAT)
        return error(R::eErrorInvalidParameter,"resize dimensions or exposure");
    cfg_.width=w;cfg_.height=h;cfg_.mode=mode;
    phase_=Phase::presentation_bound;
    return prepare(hdr,automatic,exposure);
}
bool Session::preparedSettings(sl::DLSSOptimalSettings& out) const noexcept {
    out={};if(phase_!=Phase::prepared||!adapter_)return false;
    out=adapter_->settings();return true;
}
bool Session::preparedSceneMipBias(float nativeBias,float& out) const noexcept {
    out=0;sl::DLSSOptimalSettings settings{};
    if(!preparedSettings(settings))return false;
    return sceneMipBiasCandidate(nativeBias,settings.optimalRenderWidth,settings.optimalRenderHeight,
                                 cfg_.width,cfg_.height,cfg_.mode==QualityMode::dlaa,out);
}
Reply Session::prepare(bool hdr,bool autoExposure,float preExposure){
    if(phase_!=Phase::presentation_bound)return error(R::eErrorInvalidState,"prepare phase");
    void* ptr=nullptr; auto r=api_.feature(sl::kFeatureDLSS,"slDLSSGetOptimalSettings",ptr);
    if(r!=R::eOk||!ptr)return reject(r==R::eOk?R::eErrorMissingOrInvalidAPI:r,"optimal export");
    api_.core.optimal=reinterpret_cast<PFun_slDLSSGetOptimalSettings*>(ptr);
    ptr=nullptr;r=api_.feature(sl::kFeatureDLSS,"slDLSSSetOptions",ptr);
    if(r!=R::eOk||!ptr)return reject(r==R::eOk?R::eErrorMissingOrInvalidAPI:r,"options export");
    api_.core.options=reinterpret_cast<PFun_slDLSSSetOptions*>(ptr);
    adapter_=std::make_unique<Adapter>(api_.core,cfg_);
    auto reply=adapter_->prepare(hdr,autoExposure,preExposure);
    if(reply.outcome!=Outcome::ready){phase_=Phase::failed;return reply;}
    phase_=Phase::prepared;return reply;
}
Reply Session::render(const Frame& f,const FrameHooks& h){
    if(!h.native){invalidateHistory();return error(R::eErrorInvalidParameter,"native fallback missing");}
    auto fallback=[&](Reply r){historyResetRequired_=true;h.native(h.user);return r;};
    if(phase_!=Phase::prepared||!adapter_)return fallback({Outcome::disabled});
    if(!h.save||!h.restore||!h.publish)return fallback(error(R::eErrorInvalidParameter,"frame callbacks"));
    auto v=validate(cfg_,f,adapter_->settings());if(v.outcome!=Outcome::ready)return fallback(v);
    if(submitted_&&f.index<=lastSubmitted_)return fallback(error(R::eErrorInvalidParameter,"session frame order"));
    // Even a host that omits the skipped-frame callback cannot reuse
    // temporal history across a gap without explicitly resetting it.
    const bool discontinuity=submitted_&&f.index-lastSubmitted_>1;
    if((historyResetRequired_||discontinuity)&&f.constants.reset!=sl::Boolean::eTrue)
        return fallback(error(R::eErrorInvalidParameter,"temporal history reset required"));
    const auto* shared=reflex_.currentToken(f.index);
    if(reflex_.active()&&!shared){reflex_.invalidate();return fallback(error(R::eErrorInvalidState,"Reflex frame or render boundary mismatch"));}
    if(!h.save(h.user))return fallback(error(R::eErrorInvalidState,"state save failed"));
    submitted_=true;lastSubmitted_=f.index;
    Reply r{Outcome::api_failure,R::eErrorInvalidState,"evaluation exception"};
    try{r=adapter_->evaluate(f,shared);}catch(...){h.restore(h.user);phase_=Phase::failed;return fallback(r);}
    h.restore(h.user);
    if(r.outcome!=Outcome::rendered){phase_=Phase::failed;return fallback(r);}
    if(!h.publish(h.user)){phase_=Phase::failed;return fallback(error(R::eErrorInvalidState,"publish failed"));}
    historyResetRequired_=false;return r;
}
Reply Session::shutdown(){
    if(phase_==Phase::stopped)return {Outcome::disabled};
    // Poison publication and render eligibility before the first SDK call.
    // Keep each remaining owner until that cleanup step reports success.
    historyResetRequired_=true;reflex_.invalidate();phase_=Phase::failed;
    try{
        if(adapter_){auto r=adapter_->release();if(r.outcome==Outcome::api_failure)return reject(r.result,"free resources before shutdown");adapter_.reset();}
        if(initialized_&&!reflex_.stop())return reject(R::eErrorInvalidState,"Reflex stop");
        if(initialized_){auto r=api_.core.shutdown();if(r!=R::eOk)return reject(r,"slShutdown");initialized_=false;}
        phase_=Phase::stopped;return {Outcome::ready};
    }catch(...){return reject(R::eErrorInvalidState,"shutdown exception");}
}
}
