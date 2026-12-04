#include "reflex_session.hpp"
#include "adapter.hpp"
#include <cassert>
#include <string>
using namespace fc4;
using R=sl::Result;
static std::string trace;
static bool supported=true,reportReady=true,failSleep=false,failMarker=false;
static sl::ReflexMode mode=sl::ReflexMode::eOff;
struct Token:sl::FrameToken{uint32_t index{};operator uint32_t()const override{return index;}};
static Token tok;
static R token(sl::FrameToken*& out,const uint32_t* i){trace+='T';tok.index=*i;out=&tok;return R::eOk;}
static R options(const sl::ReflexOptions& o){trace+='O';mode=o.mode;assert(!o.frameLimitUs&&!o.useMarkersToOptimize);return R::eOk;}
static R sleep(const sl::FrameToken& f){trace+='S';assert(uint32_t(f)==tok.index);return failSleep?R::eErrorInvalidState:R::eOk;}
static R marker(sl::PCLMarker m,const sl::FrameToken& f){trace+=char('0'+uint32_t(m));assert(uint32_t(f)==tok.index);return failMarker?R::eErrorInvalidState:R::eOk;}
static R state(sl::ReflexState& s){s.lowLatencyAvailable=supported;s.latencyReportAvailable=reportReady;
    auto& r=s.frameReport[0];r.frameID=100;r.simStartTime=100000;r.simEndTime=102000;r.renderSubmitStartTime=102001;r.renderSubmitEndTime=104000;
    r.presentStartTime=104001;r.presentEndTime=105000;r.gpuRenderStartTime=103000;r.gpuRenderEndTime=112500;return R::eOk;}
static R pcl(sl::PCLState& s){s.statsWindowMessage=0xc123;return R::eOk;}
int main(){
    const wchar_t* paths[]={L"trusted"};auto base=preferences(paths,1,1,nullptr);auto with=preferences(paths,1,1,nullptr,nullptr,true);
    assert(base.numFeaturesToLoad==1&&with.numFeaturesToLoad==2&&with.featuresToLoad[1]==sl::kFeatureReflex);
    ReflexApi a{token,state,options,sleep,marker,pcl};ReflexSession r;
    supported=false;assert(!r.initialize(a)&&!r.available()&&trace.empty());supported=true;
    assert(r.initialize(a)&&r.available()&&mode==sl::ReflexMode::eOff&&r.pingMessage()==0xc123&&trace=="O");
    trace.clear();assert(!r.begin(99,false)&&trace.empty());assert(r.begin(100,true)&&trace=="TS");
    assert(!r.configure(sl::ReflexMode::eLowLatency)&&!r.currentToken(100));
    assert(r.marker(100,sl::PCLMarker::ePCLatencyPing,true));
    for(unsigned i=0;i<6;++i){assert(r.marker(100,static_cast<sl::PCLMarker>(i),true));if(i==2)assert(r.currentToken(100)==&tok&&!r.currentToken(101));}
    assert(trace=="TS8012345"&&!r.active());ReflexTiming sample{};
    assert(r.readTiming(sample)&&sample.frame==100&&sample.simulationToGpuEndMs==12.5);
    reportReady=false;assert(!r.readTiming(sample)&&sample.simulationToGpuEndMs==0);reportReady=true;
    assert(r.configure(sl::ReflexMode::eLowLatencyWithBoost)&&mode==sl::ReflexMode::eLowLatencyWithBoost&&!r.readTiming(sample));
    assert(r.begin(101,true));assert(!r.marker(101,sl::PCLMarker::ePresentStart,true)&&!r.active());
    assert(!r.begin(101,true));assert(r.begin(102,true));assert(!r.marker(103,sl::PCLMarker::eSimulationStart,true));
    assert(r.configure(sl::ReflexMode::eOff));assert(r.begin(103,true));
    assert(!r.marker(103,sl::PCLMarker::eSimulationStart,false)&&!r.active());
    assert(r.begin(104,true));assert(r.marker(104,sl::PCLMarker::eSimulationStart,true));
    assert(!r.marker(104,sl::PCLMarker::eSimulationStart,true)&&!r.active());
    assert(r.begin(105,true));failMarker=true;
    assert(!r.marker(105,sl::PCLMarker::eSimulationStart,true)&&!r.available());assert(!r.readTiming(sample));
    assert(r.stop()&&mode==sl::ReflexMode::eOff);failMarker=false;
    ReflexSession sleepFailure;assert(sleepFailure.initialize(a));failSleep=true;
    assert(!sleepFailure.begin(106,true)&&!sleepFailure.available());assert(sleepFailure.stop());
}
