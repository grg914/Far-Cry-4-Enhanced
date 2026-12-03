#include "adapter.hpp"
#include "render_geometry.hpp"
#include <cmath>
namespace fc4 {
namespace {
bool finite(float f){return std::isfinite(f)&&f!=sl::INVALID_FLOAT;}
bool valid(sl::float2 v){return finite(v.x)&&finite(v.y);}
bool valid(sl::float3 v){return finite(v.x)&&finite(v.y)&&finite(v.z);}
bool valid(const sl::float4x4& m){for(unsigned i=0;i<4;i++){auto v=m[i];if(!finite(v.x)||!finite(v.y)||!finite(v.z)||!finite(v.w))return false;}return true;}
bool boolean(sl::Boolean x){return x==sl::Boolean::eTrue||x==sl::Boolean::eFalse;}
bool texture(Texture t,uint32_t w,uint32_t h){return t.native&&t.width==w&&t.height==h&&t.samples==1;}
Reply fail(sl::Result r,const char* stage){return {Outcome::api_failure,r,stage};}
}
sl::Preferences preferences(const wchar_t** paths,uint32_t count,uint32_t appId,const char* projectId,const char* engineVersion,bool reflex){
    static const sl::Feature features[]={sl::kFeatureDLSS};
    static const sl::Feature withReflex[]={sl::kFeatureDLSS,sl::kFeatureReflex};
    sl::Preferences p{};p.renderAPI=sl::RenderAPI::eD3D11;p.featuresToLoad=reflex?withReflex:features;p.numFeaturesToLoad=reflex?2u:1u;
    p.pathsToPlugins=paths;p.numPathsToPlugins=count;p.applicationId=appId;p.projectId=projectId;p.engine=sl::EngineType::eCustom;p.engineVersion=engineVersion;
    p.flags=sl::PreferenceFlags::eUseManualHooking|sl::PreferenceFlags::eUseFrameBasedResourceTagging|sl::PreferenceFlags::eDisableCLStateTracking;
    return p; // OTA and downloaded plugins are explicitly NOT enabled.
}
sl::DLSSOptions optionsFor(const Config& c,bool hdr,bool automatic,float exposure){
    sl::DLSSOptions o{};o.outputWidth=c.width;o.outputHeight=c.height;
    switch(c.mode){
    case QualityMode::quality:o.mode=sl::DLSSMode::eMaxQuality;o.qualityPreset=c.experimentalM?sl::DLSSPreset::ePresetM:sl::DLSSPreset::ePresetK;break;
    case QualityMode::balanced:o.mode=sl::DLSSMode::eBalanced;o.balancedPreset=sl::DLSSPreset::ePresetK;break;
    case QualityMode::performance:o.mode=sl::DLSSMode::eMaxPerformance;o.performancePreset=sl::DLSSPreset::ePresetM;break;
    case QualityMode::dlaa:o.mode=sl::DLSSMode::eDLAA;o.dlaaPreset=sl::DLSSPreset::ePresetK;break;
    default:break; // invalid modes rejected before SDK call
    }
    o.colorBuffersHDR=hdr?sl::Boolean::eTrue:sl::Boolean::eFalse;
    o.useAutoExposure=automatic?sl::Boolean::eTrue:sl::Boolean::eFalse;o.preExposure=exposure;
    return o;
}
Reply validate(const Config& c,const Frame& f,const sl::DLSSOptimalSettings& s){
    if(!c.enabled)return {Outcome::disabled};
    if(!f.semanticsVerified||!f.resolutionSeparated||!f.stateRestoreReady||!f.hudSeparate)return {Outcome::missing_evidence};
    auto w=s.optimalRenderWidth,h=s.optimalRenderHeight;
    if(!validMode(c.mode)||!compatibleModeGeometry(w,h,c.width,c.height,c.mode==QualityMode::dlaa)||!f.context||!texture(f.color,w,h)||!texture(f.output,c.width,c.height)||!texture(f.depth,w,h)||!texture(f.motion,w,h)||(!f.autoExposure&&!texture(f.exposure,1,1)))return {Outcome::invalid_resources};
    const void* ptrs[]={f.color.native,f.output.native,f.depth.native,f.motion.native,f.autoExposure?nullptr:f.exposure.native};
    for(unsigned i=0;i<5;i++)for(unsigned j=i+1;j<5;j++)if(ptrs[i]&&ptrs[i]==ptrs[j])return {Outcome::invalid_resources};
    auto& k=f.constants;
    if(!valid(k.cameraViewToClip)||!valid(k.clipToCameraView)||!valid(k.clipToPrevClip)||!valid(k.prevClipToClip)||!valid(k.jitterOffset)||!valid(k.mvecScale)||k.mvecScale.x==0||k.mvecScale.y==0||!valid(k.cameraPos)||!valid(k.cameraUp)||!valid(k.cameraRight)||!valid(k.cameraFwd)||!finite(k.cameraNear)||!finite(k.cameraFar)||k.cameraNear<=0||k.cameraFar<=k.cameraNear||!finite(k.cameraFOV)||k.cameraFOV<=0||!finite(k.cameraAspectRatio)||k.cameraAspectRatio<=0||!finite(f.preExposure)||f.preExposure<=0||!boolean(k.depthInverted)||!boolean(k.cameraMotionIncluded)||!boolean(k.motionVectors3D)||!boolean(k.reset)||!boolean(k.motionVectorsDilated)||!boolean(k.motionVectorsJittered)||!boolean(k.orthographicProjection)||(k.cameraMotionIncluded==sl::Boolean::eFalse&&!finite(k.motionVectorsInvalidValue)))return {Outcome::invalid_constants};
    if(!compatibleCameraGeometry(k.cameraAspectRatio,k.cameraFOV,c.width,c.height))return {Outcome::invalid_constants};
    return {Outcome::ready}; // validation only; no GPU work at this stage
}
Reply Adapter::prepare(bool hdr,bool automatic,float exposure){
    if(!cfg_.enabled)return {Outcome::disabled};
    if(ready_)return fail(sl::Result::eErrorInvalidState,"already prepared");
    if(!validMode(cfg_.mode)||!api_.optimal||!api_.options||!api_.token||!api_.constants||!api_.tag||!api_.evaluate||!api_.freeResources||!cfg_.width||!cfg_.height||cfg_.width>16384||cfg_.height>16384||!finite(exposure)||exposure<=0)return fail(sl::Result::eErrorInvalidParameter,"prepare");
    auto o=optionsFor(cfg_,hdr,automatic,exposure);auto r=api_.optimal(o,optimal_);
    if(r!=sl::Result::eOk)return fail(r,"optimal");
    if(!compatibleModeGeometry(optimal_.optimalRenderWidth,optimal_.optimalRenderHeight,cfg_.width,cfg_.height,cfg_.mode==QualityMode::dlaa))return fail(sl::Result::eErrorInvalidParameter,"optimal resolution");
    r=api_.options(viewport_,o);if(r!=sl::Result::eOk)return fail(r,"options");
    ready_=true;hdr_=hdr;autoExposure_=automatic;optionsKnown_=true;appliedExposure_=exposure;return {Outcome::ready};
}
Reply Adapter::evaluate(const Frame& f,const sl::FrameToken* sharedToken){
    if(!cfg_.enabled)return {Outcome::disabled};
    if(!ready_)return fail(sl::Result::eErrorNotInitialized,"prepare first");
    auto v=validate(cfg_,f,optimal_);if(v.outcome!=Outcome::ready)return v;
    if(f.colorHDR!=hdr_||f.autoExposure!=autoExposure_||(evaluated_&&f.index<=lastIndex_))return fail(sl::Result::eErrorInvalidParameter,"frame order or options mismatch");
    // Reject a mismatched host/Reflex token before touching viewport options.
    // In particular, a rejected frame must not change exposure or invalidate the cache.
    if(sharedToken&&uint32_t(*sharedToken)!=f.index)return fail(sl::Result::eErrorInvalidParameter,"token index");
    // Pinned Streamline sl.dlss stores options per viewport with frame index 0.
    // Only exposure can change in a prepared Adapter. Do not skip an actual
    // exposure update, and resubmit options after any failed SDK submission.
    auto r=sl::Result::eOk;
    const bool update=!optionsKnown_||appliedExposure_!=f.preExposure;
    optionsKnown_=false;
    if(update){
        auto o=optionsFor(cfg_,hdr_,autoExposure_,f.preExposure);
        r=api_.options(viewport_,o);if(r!=sl::Result::eOk)return fail(r,"frame options");
        appliedExposure_=f.preExposure;
    }
    sl::FrameToken* acquired=nullptr;
    if(!sharedToken){r=api_.token(acquired,&f.index);if(r!=sl::Result::eOk||!acquired)return fail(r==sl::Result::eOk?sl::Result::eErrorInvalidState:r,"token");}
    const auto* token=sharedToken?sharedToken:acquired;
    if(uint32_t(*token)!=f.index)return fail(sl::Result::eErrorInvalidParameter,"token index");
    evaluated_=true;lastIndex_=f.index; // do not resubmit a partially submitted frame
    r=api_.constants(f.constants,*token,viewport_);if(r!=sl::Result::eOk)return fail(r,"constants");
    auto w=optimal_.optimalRenderWidth,h=optimal_.optimalRenderHeight;
    sl::Extent in{0,0,w,h},out{0,0,cfg_.width,cfg_.height},one{0,0,1,1};
    sl::Resource a{sl::ResourceType::eTex2d,f.color.native,0u},b{sl::ResourceType::eTex2d,f.output.native,0u},d{sl::ResourceType::eTex2d,f.depth.native,0u},m{sl::ResourceType::eTex2d,f.motion.native,0u},e{sl::ResourceType::eTex2d,f.exposure.native,0u};
    sl::ResourceTag tags[]={{&a,sl::kBufferTypeScalingInputColor,sl::eValidUntilEvaluate,&in},{&b,sl::kBufferTypeScalingOutputColor,sl::eValidUntilEvaluate,&out},{&d,sl::kBufferTypeDepth,sl::eValidUntilEvaluate,&in},{&m,sl::kBufferTypeMotionVectors,sl::eValidUntilEvaluate,&in},{&e,sl::kBufferTypeExposure,sl::eValidUntilEvaluate,&one}};
    r=api_.tag(*token,viewport_,tags,f.autoExposure?4u:5u,f.context);if(r!=sl::Result::eOk)return fail(r,"tags");
    const sl::BaseStructure* inputs[]={&viewport_};r=api_.evaluate(sl::kFeatureDLSS,*token,inputs,1,f.context);if(r!=sl::Result::eOk)return fail(r,"evaluate");
    optionsKnown_=true;return {Outcome::rendered};
}
Reply Adapter::release(){if(!ready_)return {Outcome::disabled};auto r=api_.freeResources(sl::kFeatureDLSS,viewport_);if(r!=sl::Result::eOk)return fail(r,"free");ready_=false;evaluated_=false;optionsKnown_=false;appliedExposure_=0;return {Outcome::ready};}
}
