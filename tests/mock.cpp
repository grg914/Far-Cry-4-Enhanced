#include "adapter.hpp"
#include <cassert>
#include <iostream>
using namespace fc4;
using R=sl::Result;
static unsigned calls=0, evals=0, tagCount=0, optionCalls=0; static bool failEval=false,failOptions=false; static sl::DLSSOptions last{};
struct Token:sl::FrameToken{ uint32_t n{}; operator uint32_t()const override{return n;} };static Token tok;
static R optimal(const sl::DLSSOptions& o,sl::DLSSOptimalSettings& s){++calls;assert(o.mode==sl::DLSSMode::eMaxQuality);s.optimalRenderWidth=2560;s.optimalRenderHeight=1440;return R::eOk;}
static R opts(const sl::ViewportHandle&,const sl::DLSSOptions& o){++calls;++optionCalls;if(failOptions)return R::eErrorInvalidState;last=o;return R::eOk;}
static R token(sl::FrameToken*& t,const uint32_t* i){++calls;tok.n=*i;t=&tok;return R::eOk;}
static R constants(const sl::Constants&,const sl::FrameToken& t,const sl::ViewportHandle&){++calls;assert(uint32_t(t)==tok.n);return R::eOk;}
static R tag(const sl::FrameToken& t,const sl::ViewportHandle&,const sl::ResourceTag* a,uint32_t n,sl::CommandBuffer* c){++calls;tagCount=n;assert(c&&uint32_t(t)==tok.n&&a[0].extent.width==2560&&a[1].extent.width==3840&&a[3].type==sl::kBufferTypeMotionVectors);for(uint32_t i=0;i<n;i++)assert(a[i].resource->state==0&&a[i].resource->native);return R::eOk;}
static R evaluate(sl::Feature feature,const sl::FrameToken& t,const sl::BaseStructure**,uint32_t n,sl::CommandBuffer*){++calls;++evals;assert(feature==sl::kFeatureDLSS&&uint32_t(t)==tok.n&&n==1);return failEval?R::eErrorNGXFailed:R::eOk;}
static R freeR(sl::Feature,const sl::ViewportHandle&){++calls;return R::eOk;}
static int handles[6];
static Frame frame(){Frame f;f.color={&handles[0],2560,1440,1};f.output={&handles[1],3840,2160,1};f.depth={&handles[2],2560,1440,1};f.motion={&handles[3],2560,1440,1};f.exposure={&handles[4],1,1,1};f.context=&handles[5];f.semanticsVerified=f.resolutionSeparated=f.stateRestoreReady=f.hudSeparate=true;f.colorHDR=true;f.autoExposure=false;auto& c=f.constants;for(auto m:{&c.cameraViewToClip,&c.clipToCameraView,&c.clipToPrevClip,&c.prevClipToClip})for(unsigned i=0;i<4;i++)(*m)[i]={float(i==0),float(i==1),float(i==2),float(i==3)};c.jitterOffset={0.25f,-0.25f};c.mvecScale={1,1};c.cameraPos={0,0,0};c.cameraUp={0,1,0};c.cameraRight={1,0,0};c.cameraFwd={0,0,1};c.cameraNear=.1f;c.cameraFar=1000;c.cameraFOV=1;c.cameraAspectRatio=16.f/9;c.depthInverted=sl::Boolean::eFalse;c.cameraMotionIncluded=sl::Boolean::eTrue;c.motionVectors3D=sl::Boolean::eFalse;c.reset=sl::Boolean::eTrue;return f;}
int main(){Config modes; modes.mode=QualityMode::balanced; auto balanced=optionsFor(modes,true,true,1);assert(balanced.mode==sl::DLSSMode::eBalanced&&balanced.balancedPreset==sl::DLSSPreset::ePresetK); modes.mode=QualityMode::performance;auto perf=optionsFor(modes,true,true,1);assert(perf.mode==sl::DLSSMode::eMaxPerformance&&perf.performancePreset==sl::DLSSPreset::ePresetM);modes.mode=QualityMode::dlaa;auto aa=optionsFor(modes,true,true,1);assert(aa.mode==sl::DLSSMode::eDLAA&&aa.dlaaPreset==sl::DLSSPreset::ePresetK);assert(validMode(QualityMode::dlaa)&&!validMode(static_cast<QualityMode>(4)));Api a{};a.optimal=optimal;a.options=opts;a.token=token;a.constants=constants;a.tag=tag;a.evaluate=evaluate;a.freeResources=freeR;Config c;auto p=preferences(nullptr,0,0,nullptr);assert(p.numFeaturesToLoad==1&&p.featuresToLoad[0]==sl::kFeatureDLSS&&p.renderAPI==sl::RenderAPI::eD3D11);assert((uint64_t(p.flags)&uint64_t(sl::PreferenceFlags::eAllowOTA))==0&&(uint64_t(p.flags)&uint64_t(sl::PreferenceFlags::eLoadDownloadedPlugins))==0);Adapter off(a,c);assert(off.prepare(true,false,1).outcome==Outcome::disabled&&calls==0);c.enabled=true;Adapter b(a,c);assert(b.prepare(true,false,1).outcome==Outcome::ready&&last.qualityPreset==sl::DLSSPreset::ePresetK);auto f=frame();auto bad=f;bad.semanticsVerified=false;unsigned before=calls;assert(b.evaluate(bad).outcome==Outcome::missing_evidence&&calls==before);bad=f;bad.color.samples=2;assert(b.evaluate(bad).outcome==Outcome::invalid_resources&&calls==before);bad=f;bad.output.native=bad.color.native;assert(b.evaluate(bad).outcome==Outcome::invalid_resources&&calls==before);bad=f;bad.constants.jitterOffset={};assert(b.evaluate(bad).outcome==Outcome::invalid_constants&&calls==before);bad=f;bad.resolutionSeparated=false;assert(b.evaluate(bad).outcome==Outcome::missing_evidence&&calls==before);bad=f;bad.exposure.native=nullptr;assert(b.evaluate(bad).outcome==Outcome::invalid_resources&&calls==before);bad=f;bad.constants.cameraAspectRatio=4.f/3;if(b.evaluate(bad).outcome!=Outcome::invalid_constants||calls!=before)return 2;bad=f;bad.constants.cameraFOV=100.f;if(b.evaluate(bad).outcome!=Outcome::invalid_constants||calls!=before)return 3;assert(b.evaluate(f).outcome==Outcome::rendered&&evals==1&&tagCount==5);assert(b.evaluate(f).outcome==Outcome::api_failure&&evals==1);f.index=1;failEval=true;assert(b.evaluate(f).result==R::eErrorNGXFailed&&evals==2);assert(b.evaluate(f).outcome==Outcome::api_failure&&evals==2);assert(b.release().outcome==Outcome::ready);c.experimentalM=true;Adapter m(a,c);assert(m.prepare(true,true,1).outcome==Outcome::ready&&last.qualityPreset==sl::DLSSPreset::ePresetM);f=frame();f.autoExposure=true;f.exposure={};failEval=false;assert(m.evaluate(f).outcome==Outcome::rendered&&tagCount==4);assert(m.release().outcome==Outcome::ready);// Per-viewport options persist; exposure remains dynamic.
c.experimentalM=false;Adapter cached(a,c);unsigned startOptions=optionCalls;
assert(cached.prepare(true,false,1).outcome==Outcome::ready&&optionCalls==startOptions+1);
f=frame();assert(cached.evaluate(f).outcome==Outcome::rendered&&optionCalls==startOptions+1);
// Invalid shared tokens must not touch SDK state, including the options cache.
Token wrong;wrong.n=99;
f.index=1;unsigned beforeWrong=calls;
auto wrongReply=cached.evaluate(f,&wrong);
assert(wrongReply.result==R::eErrorInvalidParameter&&calls==beforeWrong);
assert(cached.evaluate(f).outcome==Outcome::rendered&&optionCalls==startOptions+1);
f.index=2;f.preExposure=2;beforeWrong=calls;
wrongReply=cached.evaluate(f,&wrong);
assert(wrongReply.result==R::eErrorInvalidParameter&&calls==beforeWrong&&last.preExposure==1);
tok.n=f.index;beforeWrong=calls;
assert(cached.evaluate(f,&tok).outcome==Outcome::rendered&&optionCalls==startOptions+2&&last.preExposure==2&&calls==beforeWrong+4);
f.index=3;f.preExposure=3;failOptions=true;unsigned beforeEval=evals;
assert(cached.evaluate(f).outcome==Outcome::api_failure&&optionCalls==startOptions+3&&evals==beforeEval);
failOptions=false;assert(cached.evaluate(f).outcome==Outcome::rendered&&optionCalls==startOptions+4&&last.preExposure==3);
f.index=4;failEval=true;assert(cached.evaluate(f).outcome==Outcome::api_failure&&optionCalls==startOptions+4);
f.index=5;failEval=false;assert(cached.evaluate(f).outcome==Outcome::rendered&&optionCalls==startOptions+5);
assert(cached.release().outcome==Outcome::ready);
assert(cached.prepare(true,false,3).outcome==Outcome::ready&&optionCalls==startOptions+6);
assert(cached.release().outcome==Outcome::ready);
std::cout<<"PASS: disabled, OTA off, K/M options, semantic gate, MSAA rejection, alias rejection, constants, resolution gate, exposure, frame sequencing, error propagation, resource release, autoexposure. Mock only; no GPU.\n";}
