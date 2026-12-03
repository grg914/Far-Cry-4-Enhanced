#include "reflex_session.hpp"
namespace fc4 {
namespace {
constexpr sl::PCLMarker ordered[]{sl::PCLMarker::eSimulationStart,sl::PCLMarker::eSimulationEnd,
    sl::PCLMarker::eRenderSubmitStart,sl::PCLMarker::eRenderSubmitEnd,
    sl::PCLMarker::ePresentStart,sl::PCLMarker::ePresentEnd};
using R=sl::Result;
}
void ReflexSession::invalidate() noexcept {token_=nullptr;stage_=0;valid_.fill(false);}
bool ReflexSession::fail() noexcept {invalidate();failed_=true;return false;}
bool ReflexSession::initialize(ReflexApi api){
    if(available_||failed_||!api.token||!api.state||!api.options||!api.sleep||!api.marker||!api.pclState)return false;
    sl::ReflexState state{};sl::PCLState pcl{};
    if(api.state(state)!=R::eOk||!state.lowLatencyAvailable||api.pclState(pcl)!=R::eOk)return false;
    api_=api;available_=true;message_=pcl.statsWindowMessage;
    return configure(sl::ReflexMode::eOff);
}
bool ReflexSession::configure(sl::ReflexMode mode){
    if(!available()||active()||(mode!=sl::ReflexMode::eOff&&mode!=sl::ReflexMode::eLowLatency&&mode!=sl::ReflexMode::eLowLatencyWithBoost))return false;
    sl::ReflexOptions options{};options.mode=mode;
    // No implicit FPS limiter, marker optimization or custom hotkey.
    if(api_.options(options)!=R::eOk)return fail();
    configured_=true;valid_.fill(false);return true;
}
bool ReflexSession::begin(uint32_t frame,bool verified){
    if(!available()||!configured_)return false;
    if(!verified||active()||(seen_&&frame<=lastIndex_)){invalidate();return false;}
    seen_=true;lastIndex_=index_=frame;
    valid_[frame%valid_.size()]=false;
    sl::FrameToken* token=nullptr;
    if(api_.token(token,&frame)!=R::eOk||!token||uint32_t(*token)!=frame)return fail();
    // NVIDIA specifies the call even when Reflex mode is Off.
    if(api_.sleep(*token)!=R::eOk)return fail();
    token_=token;stage_=0;return true;
}
bool ReflexSession::marker(uint32_t frame,sl::PCLMarker mark,bool verified){
    if(!available()||!active())return false;
    if(!verified||frame!=index_){invalidate();return false;}
    if(mark==sl::PCLMarker::ePCLatencyPing){
        // A real ping consumed by this simulation, never generated per frame.
        if(api_.marker(mark,*token_)!=R::eOk)return fail();
        return true;
    }
    if(stage_>=6||ordered[stage_]!=mark){invalidate();return false;}
    if(api_.marker(mark,*token_)!=R::eOk)return fail();
    if(++stage_==6){
        completed_[frame%completed_.size()]=frame;valid_[frame%valid_.size()]=true;
        token_=nullptr;stage_=0;
    }
    return true;
}
const sl::FrameToken* ReflexSession::currentToken(uint32_t frame)const noexcept{
    // Only while actual rendering is in progress.
    return available()&&active()&&frame==index_&&stage_==3?token_:nullptr;
}
bool ReflexSession::readTiming(ReflexTiming& out){
    out={};if(!available()||!seen_)return false;
    sl::ReflexState state{};
    if(api_.state(state)!=R::eOk)return false;
    if(!state.latencyReportAvailable||!state.lowLatencyAvailable)return false;
    bool found=false;uint32_t best=0;uint64_t elapsed=0;
    for(const auto& report:state.frameReport){
        if(report.frameID>lastIndex_||lastIndex_-report.frameID>8)continue;
        auto i=static_cast<uint32_t>(report.frameID);
        if(!valid_[i%valid_.size()]||completed_[i%completed_.size()]!=i)continue;
        if(!report.simStartTime||report.simEndTime<report.simStartTime||
           report.renderSubmitStartTime<report.simEndTime||report.renderSubmitEndTime<report.renderSubmitStartTime||
           report.presentStartTime<report.renderSubmitEndTime||report.presentEndTime<report.presentStartTime||
           report.gpuRenderStartTime<report.simStartTime||report.gpuRenderEndTime<=report.gpuRenderStartTime||
           report.gpuRenderEndTime<=report.simStartTime)continue;
        auto us=report.gpuRenderEndTime-report.simStartTime;
        if(us>2000000)continue;
        if(!found||i>best){found=true;best=i;elapsed=us;}
    }
    if(found)out={best,double(elapsed)/1000.};
    return found;
}
bool ReflexSession::stop(){
    invalidate();
    if(!available_)return true;
    sl::ReflexOptions off{};
    if(api_.options(off)!=R::eOk)return false;
    available_=configured_=false;api_={};return true;
}
}
