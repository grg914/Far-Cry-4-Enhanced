#include "adapter.hpp"
#include <cassert>
#include <iostream>
using namespace fc4;
using R=sl::Result;
static unsigned calls=0, evals=0, tagCount=0; static bool failEval=false; static sl::DLSSOptions last{};
struct Token:sl::FrameToken{ uint32_t n{}; operator uint32_t()const override{return n;} };static Token tok;
static R optimal(const sl::DLSSOptions& o,sl::DLSSOptimalSettings& s){++calls;if(o.mode==sl::DLSSMode::eDLAA){s.optimalRenderWidth=o.outputWidth;s.optimalRenderHeight=o.outputHeight;}else if(o.mode==sl::DLSSMode::eMaxPerformance){s.optimalRenderWidth=o.outputWidth/2;s.optimalRenderHeight=o.outputHeight/2;}
else {assert(o.mode==sl::DLSSMode::eMaxQuality||o.mode==sl::DLSSMode::eBalanced);s.optimalRenderWidth=o.outputWidth*2/3;s.optimalRenderHeight=o.outputHeight*2/3;}return R::eOk;}
static R opts(const sl::ViewportHandle&,const sl::DLSSOptions& o){++calls;last=o;return R::eOk;}
static R token(sl::FrameToken*& t,const uint32_t* i){++calls;tok.n=*i;t=&tok;return R::eOk;}
static R constants(const sl::Constants&,const sl::FrameToken& t,const sl::ViewportHandle&){++calls;assert(uint32_t(t)==tok.n);return R::eOk;}
static R tag(const sl::FrameToken& t,const sl::ViewportHandle&,const sl::ResourceTag* a,uint32_t n,sl::CommandBuffer* c){++calls;tagCount=n;assert(c&&uint32_t(t)==tok.n&&a[0].extent.width==(last.mode==sl::DLSSMode::eDLAA?last.outputWidth:(last.mode==sl::DLSSMode::eMaxPerformance?last.outputWidth/2:last.outputWidth*2/3))&&a[1].extent.width==last.outputWidth&&a[3].type==sl::kBufferTypeMotionVectors);for(uint32_t i=0;i<n;i++)assert(a[i].resource->state==0&&a[i].resource->native);return R::eOk;}
static R evaluate(sl::Feature feature,const sl::FrameToken& t,const sl::BaseStructure**,uint32_t n,sl::CommandBuffer*){++calls;++evals;assert(feature==sl::kFeatureDLSS&&uint32_t(t)==tok.n&&n==1);return failEval?R::eErrorNGXFailed:R::eOk;}
static R freeR(sl::Feature,const sl::ViewportHandle&){++calls;return R::eOk;}
static int handles[6];
static Frame frame(){Frame f;f.color={&handles[0],2560,1440,1};f.output={&handles[1],3840,2160,1};f.depth={&handles[2],2560,1440,1};f.motion={&handles[3],2560,1440,1};f.exposure={&handles[4],1,1,1};f.context=&handles[5];f.semanticsVerified=f.resolutionSeparated=f.stateRestoreReady=f.hudSeparate=true;f.colorHDR=true;f.autoExposure=false;auto& c=f.constants;for(auto m:{&c.cameraViewToClip,&c.clipToCameraView,&c.clipToPrevClip,&c.prevClipToClip})for(unsigned i=0;i<4;i++)(*m)[i]={float(i==0),float(i==1),float(i==2),float(i==3)};c.jitterOffset={0.25f,-0.25f};c.mvecScale={1,1};c.cameraPos={0,0,0};c.cameraUp={0,1,0};c.cameraRight={1,0,0};c.cameraFwd={0,0,1};c.cameraNear=.1f;c.cameraFar=1000;c.cameraFOV=1;c.cameraAspectRatio=16.f/9;c.depthInverted=sl::Boolean::eFalse;c.cameraMotionIncluded=sl::Boolean::eTrue;c.motionVectors3D=sl::Boolean::eFalse;c.reset=sl::Boolean::eTrue;return f;}
#include "session.hpp"
#include <string>
#include <stdexcept>
#include <initializer_list>
static std::string trace; static bool failSupport=false, failSave=false, failPublish=false, failFree=false, throwEval=false;
static bool expectProject=false,throwFree=false,throwShutdown=false;
static constexpr char project[]="e86ff07d-5c71-4016-9195-54c21d097336";
static R init(const sl::Preferences& p,uint64_t version){trace+='I';assert(version==sl::kSDKVersion&&p.numPathsToPlugins==1);
    if(expectProject)assert(p.applicationId==0&&p.projectId&&std::string(p.projectId)==project&&p.engineVersion&&std::string(p.engineVersion)=="FC4Enhanced-Smoke/1.0"&&p.engine==sl::EngineType::eCustom);
    else assert(p.applicationId==1&&!p.projectId&&!p.engineVersion);
    return R::eOk;}
static R shutdownSDK(){trace+='X';if(throwShutdown)throw std::runtime_error("mock shutdown exception");return R::eOk;}
static R device(void* p){trace+='D';assert(p);return R::eOk;}
static R supported(sl::Feature f,const sl::AdapterInfo& i){trace+='S';assert(f==sl::kFeatureDLSS&&i.deviceLUIDSizeInBytes==8);return failSupport?R::eErrorAdapterNotSupported:R::eOk;}
static R upgrade(void** p){trace+='U';assert(*p);*p=&handles[1];return R::eOk;}
static R feature(sl::Feature f,const char* name,void*& ptr){trace+='F';assert(f==sl::kFeatureDLSS);std::string n(name);if(n=="slDLSSGetOptimalSettings")ptr=reinterpret_cast<void*>(optimal);else if(n=="slDLSSSetOptions")ptr=reinterpret_cast<void*>(opts);else return R::eErrorFeatureMissing;return R::eOk;}
static R trackedEvaluate(sl::Feature f,const sl::FrameToken& t,const sl::BaseStructure** s,uint32_t n,sl::CommandBuffer* c){trace+='E';if(throwEval)throw std::runtime_error("mock SDK exception");return evaluate(f,t,s,n,c);}
static R trackedFree(sl::Feature f,const sl::ViewportHandle& v){trace+='R';if(throwFree)throw std::runtime_error("mock free exception");return failFree?R::eErrorInvalidState:freeR(f,v);}
static bool save(void*) noexcept{trace+='A';return !failSave;}
static void restore(void*) noexcept{trace+='B';}
static bool publish(void*) noexcept{trace+='P';return !failPublish;}
static void native(void*) noexcept{trace+='N';}
static SessionApi sessionApi(){SessionApi a{};a.core.init=init;a.core.shutdown=shutdownSDK;a.core.device=device;a.core.supported=supported;a.core.upgrade=upgrade;a.feature=feature;a.core.token=token;a.core.constants=constants;a.core.tag=tag;a.core.evaluate=trackedEvaluate;a.core.freeResources=trackedFree;return a;}
static const wchar_t* path[]={L"trusted-sdk"}; static uint8_t luid[8]={};
static sl::AdapterInfo info(){sl::AdapterInfo i{};i.deviceLUID=luid;i.deviceLUIDSizeInBytes=8;return i;}
static void setup(Session& s){assert(trace.empty());assert(s.start(path,1,1,nullptr,true).outcome==Outcome::ready);assert(s.bindDevice(&handles[0],info()).outcome==Outcome::ready);Presentation p{&handles[0]};assert(s.bindPresentation(p,true).outcome==Outcome::ready&&p.upgraded&&p.nativeInterface==&handles[1]);assert(s.prepare(true,false,1).outcome==Outcome::ready);assert(trace=="IDSUFF");trace.clear();}
static unsigned reflexTokenCalls=0,reflexSleeps=0,reflexMarks=0,reflexOptions=0;
static bool reflexSupport=true;
static R rxToken(sl::FrameToken*& t,const uint32_t* i){++reflexTokenCalls;return token(t,i);}
static R rxSupport(sl::Feature f,const sl::AdapterInfo& i){
    if(f==sl::kFeatureDLSS)return supported(f,i);
    assert(f==sl::kFeatureReflex||f==sl::kFeaturePCL);
    return reflexSupport?R::eOk:R::eErrorAdapterNotSupported;
}
static R rxState(sl::ReflexState& s){s.lowLatencyAvailable=true;return R::eOk;}
static R rxPcl(sl::PCLState& s){s.statsWindowMessage=0xc123;return R::eOk;}
static R rxOptions(const sl::ReflexOptions&){++reflexOptions;return R::eOk;}
static R rxSleep(const sl::FrameToken&){++reflexSleeps;return R::eOk;}
static R rxMark(sl::PCLMarker,const sl::FrameToken& t){assert(&t==&tok);++reflexMarks;return R::eOk;}
static R rxFeature(sl::Feature f,const char* name,void*& ptr){
    if(f==sl::kFeatureDLSS)return feature(f,name,ptr);
    std::string n(name);
    if(f==sl::kFeatureReflex&&n=="slReflexGetState")ptr=reinterpret_cast<void*>(rxState);
    else if(f==sl::kFeatureReflex&&n=="slReflexSetOptions")ptr=reinterpret_cast<void*>(rxOptions);
    else if(f==sl::kFeatureReflex&&n=="slReflexSleep")ptr=reinterpret_cast<void*>(rxSleep);
    else if(f==sl::kFeaturePCL&&n=="slPCLSetMarker")ptr=reinterpret_cast<void*>(rxMark);
    else if(f==sl::kFeaturePCL&&n=="slPCLGetState")ptr=reinterpret_cast<void*>(rxPcl);
    else return R::eErrorFeatureMissing;
    return R::eOk;
}
static void sharedReflexTest(Config cfg,const FrameHooks& hooks){
    auto api=sessionApi();api.core.supported=rxSupport;api.core.token=rxToken;api.feature=rxFeature;cfg.reflex=true;
    {Session s(api,cfg);setup(s);assert(s.reflex().available()&&reflexOptions==1);
      auto f=frame();f.index=7;assert(s.reflex().begin(7,true)&&reflexTokenCalls==1&&reflexSleeps==1);
      for(unsigned i=0;i<3;++i)assert(s.reflex().marker(7,static_cast<sl::PCLMarker>(i),true));
      assert(s.render(f,hooks).outcome==Outcome::rendered&&trace=="AEBP"&&reflexTokenCalls==1);trace.clear();
      for(unsigned i=3;i<6;++i)assert(s.reflex().marker(7,static_cast<sl::PCLMarker>(i),true));
      assert(reflexMarks==6&&!s.reflex().active());
      assert(s.reflex().begin(8,true));f.index=9;
      assert(s.render(f,hooks).outcome==Outcome::api_failure&&trace=="N"&&!s.reflex().active()&&reflexTokenCalls==2);trace.clear();
      assert(s.shutdown().outcome==Outcome::ready&&reflexOptions==2&&trace=="RX");trace.clear();}
    reflexSupport=false;
    {Session s(api,cfg);setup(s);assert(!s.reflex().available());auto f=frame();
      assert(s.render(f,hooks).outcome==Outcome::rendered&&trace=="AEBP"&&reflexTokenCalls==3);trace.clear();
      assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    reflexSupport=true;
}
int main(){Config cfg;FrameHooks hooks{nullptr,save,restore,publish,native};auto f=frame();
    {Session s(sessionApi(),cfg);assert(s.start(path,1,1,nullptr,true).outcome==Outcome::disabled);assert(s.render(f,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();}
    cfg.enabled=true;
    {Config deferred=cfg;deferred.width=deferred.height=0;Session s(sessionApi(),deferred);
      assert(s.setInitialOutput(3840,2160).outcome==Outcome::api_failure&&trace.empty());
      assert(s.start(path,1,1,nullptr,true).outcome==Outcome::ready&&trace=="I");
      assert(s.bindDevice(&handles[0],info()).outcome==Outcome::ready&&trace=="IDS");
      Presentation p{&handles[0]};sl::DLSSOptimalSettings sz{};
      assert(s.queryOptimal(true,false,1,sz).outcome==Outcome::api_failure&&trace=="IDS");
      assert(s.bindPresentation(p,true).outcome==Outcome::api_failure&&!p.upgraded&&trace=="IDS");
      assert(s.setInitialOutput(0,2160).outcome==Outcome::api_failure);
      assert(s.setInitialOutput(20000,2160).outcome==Outcome::api_failure);
      assert(s.setInitialOutput(3840,2160).outcome==Outcome::ready&&trace=="IDS");
      assert(s.setInitialOutput(1920,1080).outcome==Outcome::api_failure&&trace=="IDS");
      assert(s.bindPresentation(p,true).outcome==Outcome::ready&&p.upgraded&&trace=="IDSU");
      assert(s.prepare(true,false,1).outcome==Outcome::ready&&trace=="IDSUFF");
      assert(s.preparedSettings(sz)&&sz.optimalRenderWidth==2560&&sz.optimalRenderHeight==1440);
      float bias=0;assert(s.preparedSceneMipBias(0,bias)&&bias<-1.58f&&bias>-1.59f);
      assert(s.shutdown().outcome==Outcome::ready&&trace=="IDSUFFRX");trace.clear();}
    {Config oversized=cfg;oversized.width=16385;Session s(sessionApi(),oversized);
      assert(s.start(path,1,1,nullptr,true).outcome==Outcome::api_failure&&trace.empty());}
    {Config partial=cfg;partial.width=0;Session s(sessionApi(),partial);
      assert(s.start(path,1,1,nullptr,true).outcome==Outcome::api_failure&&trace.empty());}

    {Session s(sessionApi(),cfg);assert(s.start(path,1,0,nullptr,true).outcome==Outcome::api_failure&&trace.empty());}
    {Session s(sessionApi(),cfg);assert(s.start(path,1,0,"not-a-guid",true,"test").outcome==Outcome::api_failure&&trace.empty());}
    {Session s(sessionApi(),cfg);assert(s.start(path,1,0,project,true).outcome==Outcome::api_failure&&trace.empty());}
    {Session s(sessionApi(),cfg);assert(s.start(path,1,1,project,true,"test").outcome==Outcome::api_failure&&trace.empty());}
    {Session s(sessionApi(),cfg);expectProject=true;
      assert(s.start(path,1,0,project,true,"FC4Enhanced-Smoke/1.0").outcome==Outcome::ready);
      assert(s.shutdown().outcome==Outcome::ready&&trace=="IX");trace.clear();expectProject=false;}
    {Session s(sessionApi(),cfg);assert(s.start(path,1,1,nullptr,false).outcome==Outcome::api_failure&&trace.empty());assert(s.shutdown().outcome==Outcome::ready&&trace.empty());}
    {Session s(sessionApi(),cfg);assert(s.start(path,1,1,nullptr,true).outcome==Outcome::ready);failSupport=true;assert(s.bindDevice(&handles[0],info()).result==R::eErrorAdapterNotSupported);assert(s.render(f,hooks).outcome==Outcome::disabled);assert(s.shutdown().outcome==Outcome::ready&&trace=="IDSNX");trace.clear();failSupport=false;}
    {Session s(sessionApi(),cfg);setup(s);auto bad=f;bad.semanticsVerified=false;assert(s.render(bad,hooks).outcome==Outcome::missing_evidence&&trace=="N");trace.clear();auto noReset=f;noReset.constants.reset=sl::Boolean::eFalse;assert(s.render(noReset,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();failSave=true;assert(s.render(f,hooks).outcome==Outcome::api_failure&&trace=="AN");trace.clear();failSave=false;assert(s.render(f,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();f.index=1;failEval=true;assert(s.render(f,hooks).result==R::eErrorNGXFailed&&trace=="AEBN");trace.clear();failEval=false;f.index=2;assert(s.render(f,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();failFree=true;assert(s.shutdown().outcome==Outcome::api_failure&&trace=="R");trace.clear();failFree=false;assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);failPublish=true;assert(s.render(f,hooks).outcome==Outcome::api_failure&&trace=="AEBPN");trace.clear();failPublish=false;assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);auto original=frame();original.index=10;
     assert(s.render(original,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.beginResize(false).outcome==Outcome::api_failure&&s.phase()==Phase::prepared&&trace.empty());
     assert(s.beginResize(true).outcome==Outcome::ready&&s.phase()==Phase::resize_pending&&trace=="R");trace.clear();
     sl::DLSSOptimalSettings size{};assert(!s.preparedSettings(size));
     float bias=1;assert(!s.preparedSceneMipBias(0,bias)&&bias==0);
     assert(s.render(original,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();
     assert(s.finishResize(0,1080,true,false,1).outcome==Outcome::api_failure&&s.phase()==Phase::resize_pending);
     assert(s.finishResize(16385,1080,true,false,1).outcome==Outcome::api_failure&&s.phase()==Phase::resize_pending&&trace.empty());
     assert(s.finishResize(1920,1080,true,false,1).outcome==Outcome::ready&&trace=="FF");trace.clear();
     assert(s.preparedSettings(size)&&size.optimalRenderWidth==1280&&size.optimalRenderHeight==720);
     assert(s.render(original,hooks).outcome==Outcome::invalid_resources&&trace=="N");trace.clear();
     auto resized=original;resized.color.width=resized.depth.width=resized.motion.width=1280;
     resized.color.height=resized.depth.height=resized.motion.height=720;
     resized.output.width=1920;resized.output.height=1080;
     assert(s.render(resized,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();
     resized.index=11;resized.constants.reset=sl::Boolean::eFalse;
     assert(s.render(resized,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();
     resized.constants.reset=sl::Boolean::eTrue;
     assert(s.render(resized,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);failFree=true;
     assert(s.beginResize(true).outcome==Outcome::api_failure&&s.phase()==Phase::failed&&trace=="R");trace.clear();
     failFree=false;assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);auto input=frame();throwEval=true;
     assert(s.render(input,hooks).outcome==Outcome::api_failure&&s.phase()==Phase::failed&&trace=="AEBN");trace.clear();
     throwEval=false;assert(s.render(input,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();
     assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);auto input=frame();input.index=100;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.beginResize(true).outcome==Outcome::ready&&trace=="R");trace.clear();
     assert(s.finishResizeMode(3840,2160,static_cast<QualityMode>(99),true,false,1).outcome==Outcome::api_failure&&s.phase()==Phase::resize_pending&&trace.empty());
     assert(s.finishResizeMode(3840,2160,QualityMode::performance,true,false,1).outcome==Outcome::ready&&trace=="FF");trace.clear();
     assert(last.mode==sl::DLSSMode::eMaxPerformance&&last.performancePreset==sl::DLSSPreset::ePresetM);
     sl::DLSSOptimalSettings size{};assert(s.preparedSettings(size)&&size.optimalRenderWidth==1920&&size.optimalRenderHeight==1080);
     assert(s.render(input,hooks).outcome==Outcome::invalid_resources&&trace=="N");trace.clear();
     input.color.width=input.depth.width=input.motion.width=1920;
     input.color.height=input.depth.height=input.motion.height=1080;
     assert(s.render(input,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();
     input.index=101;input.constants.reset=sl::Boolean::eFalse;
     assert(s.render(input,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();
     input.constants.reset=sl::Boolean::eTrue;assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.beginResize(true).outcome==Outcome::ready&&trace=="R");trace.clear();
     assert(s.finishResize(1920,1080,true,false,1).outcome==Outcome::ready&&trace=="FF");trace.clear();
     assert(last.mode==sl::DLSSMode::eMaxPerformance&&s.preparedSettings(size)&&size.optimalRenderWidth==960);
     assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    {Session s(sessionApi(),cfg);setup(s);auto input=frame();
     assert(s.beginResize(true).outcome==Outcome::ready&&trace=="R");trace.clear();
     assert(s.finishResizeMode(3840,2160,QualityMode::dlaa,true,false,1).outcome==Outcome::ready&&trace=="FF");trace.clear();
     sl::DLSSOptimalSettings size{};assert(s.nativeResolutionMode()&&s.preparedSettings(size)&&size.optimalRenderWidth==3840&&size.optimalRenderHeight==2160);
     float bias=0;assert(s.preparedSceneMipBias(0,bias)&&bias==-1.f);
     assert(last.mode==sl::DLSSMode::eDLAA&&last.dlaaPreset==sl::DLSSPreset::ePresetK);
     assert(s.render(input,hooks).outcome==Outcome::invalid_resources&&trace=="N");trace.clear();
     input.color.width=input.depth.width=input.motion.width=3840;input.color.height=input.depth.height=input.motion.height=2160;
     auto bad=input;bad.resolutionSeparated=false;assert(s.render(bad,hooks).outcome==Outcome::missing_evidence&&trace=="N");trace.clear();
     bad=input;bad.output.native=bad.color.native;assert(s.render(bad,hooks).outcome==Outcome::invalid_resources&&trace=="N");trace.clear();
     assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    // Loss of the selected primary presentation is terminal for this
    // session, even if the next frame has valid descriptors and reset=true.
    {Session s(sessionApi(),cfg);setup(s);auto input=frame();input.index=200;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP"&&s.currentEvaluatedFrame(200));trace.clear();
     s.invalidatePresentation();
     assert(s.phase()==Phase::failed&&!s.currentEvaluatedFrame(200)&&trace.empty());
     sl::DLSSOptimalSettings size{};assert(!s.preparedSettings(size));
     assert(s.beginResize(true).outcome==Outcome::api_failure&&trace.empty());
     assert(s.finishResize(3840,2160,true,false,1).outcome==Outcome::api_failure&&trace.empty());
     input.index=201;assert(s.render(input,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();
     failFree=true;assert(s.shutdown().outcome==Outcome::api_failure&&trace=="R");trace.clear();
     failFree=false;assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();
     s.invalidatePresentation();assert(s.phase()==Phase::stopped&&trace.empty());}
    // Skipped frame IDs require an explicit reset, even without a prior
    // host fallback. An invalid fallback callback poisons publication too.
    {Session s(sessionApi(),cfg);setup(s);auto input=frame();input.index=300;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&s.currentEvaluatedFrame(300));trace.clear();
     input.index=302;input.constants.reset=sl::Boolean::eFalse;
     assert(s.render(input,hooks).outcome==Outcome::api_failure&&trace=="N"&&s.historyResetRequired()&&!s.currentEvaluatedFrame(300));trace.clear();
     input.constants.reset=sl::Boolean::eTrue;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     input.index=303;input.constants.reset=sl::Boolean::eFalse;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&s.currentEvaluatedFrame(303)&&trace=="AEBP");trace.clear();
     auto broken=hooks;broken.native=nullptr;input.index=304;
     assert(s.render(input,broken).outcome==Outcome::api_failure&&trace.empty()&&s.historyResetRequired()&&!s.currentEvaluatedFrame(303));
     assert(s.render(input,hooks).outcome==Outcome::api_failure&&trace=="N");trace.clear();
     input.constants.reset=sl::Boolean::eTrue;
     assert(s.render(input,hooks).outcome==Outcome::rendered&&trace=="AEBP");trace.clear();
     assert(s.shutdown().outcome==Outcome::ready&&trace=="RX");trace.clear();}
    // An exception during teardown must leave no renderable session. Retry
    // only unfinished steps, and do not free a successfully released feature twice.
    for(bool resize:{false,true}){
        Session s(sessionApi(),cfg);setup(s);auto input=frame();input.index=400;
        assert(s.render(input,hooks).outcome==Outcome::rendered);trace.clear();
        throwFree=true;
        auto result=resize?s.beginResize(true):s.shutdown();
        assert(result.outcome==Outcome::api_failure&&s.phase()==Phase::failed&&trace=="R");
        assert(s.historyResetRequired()&&!s.currentEvaluatedFrame(400));trace.clear();
        throwFree=false;input.index=401;
        assert(s.render(input,hooks).outcome==Outcome::disabled&&trace=="N");trace.clear();
        throwShutdown=true;
        assert(s.shutdown().outcome==Outcome::api_failure&&s.phase()==Phase::failed&&trace=="RX");trace.clear();
        throwShutdown=false;
        assert(s.shutdown().outcome==Outcome::ready&&s.phase()==Phase::stopped&&trace=="X");trace.clear();
        assert(s.shutdown().outcome==Outcome::disabled&&trace.empty());
    }
    sharedReflexTest(cfg,hooks);
    std::cout<<"PASS session: lifecycle, disabled mode, GPU support, callback ordering, native fallback, failed release retry. MOCK ONLY\n";
}
