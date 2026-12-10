#pragma once
#include <windows.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <cwchar>
namespace fc4native {
// Private trial, selected owner only. Fixed memory and bounded disk use.
enum class TrialStep { present, publication_ready, depth_shader, depth_candidate, motion_shader, motion_candidate, depth_pair, depth_selected, main_draw, vertex_rejected, binding_rejected, begin_rejected, buffer_rejected, preflight_ok, preflight_rejected, preflight_ready, jitter_ok, jitter_rejected, opaque_draw, geometry_rejected, seal_ok, seal_rejected, depth_route, motion_captured, copy_joined, compose_attempt, compose_ok, present_join, history_discard, alternate_ignored, present_failed, command_list, upload_missing, motion_upload_missing, vs_null, vs_unknown, vs_layout, vs_analysis, vs_projection, vs_extra_rows, vs_no_identity, non_camera_exempt, non_camera_state_rejected, camera_candidate, compose_seen, compose_pub_blocked, compose_route_blocked, compose_geom_blocked, compose_depth_blocked, bind_viewport, bind_source, bind_depth_class, bind_material, bind_pixel, bind_late, material_viewport, material_reflect, material_camera, material_slots, material_link, material_raster, material_ok, material_xy_ok, hooked_draw_immediate, hooked_draw_other, present_owner_mismatch, present_selected_chain_mismatch, present_legacy_thread_mismatch, present_legacy_chain_mismatch, coverage_scene_present, coverage_sealed_present, jitter_only_native_frames, jitter_only_shifted_frames, jitter_only_failed, query_loss, query_blocked_samples, raster_abort, diagnostic_seal, diagnostic_compose, diagnostic_present, prototype_retry, count };
enum class PreflightRefusalStage : unsigned { callbackHresult=0, forbiddenSubmit=1, rasterCommit=2, vertexUnregistered=3, candidateRejected=4, frameIdentity=5, rasterWitness=6 };
// Detect a real coverage stall, distinct from a swapchain that stops drawing.
// Require 60 consecutive selected Presents with draws advancing but no new seal.
class PrivateCoverageStall {
    UINT64 previousDraws_{},previousSeals_{};
    unsigned stagnantPresents_{};
    bool initialized_{},reported_{};
public:
    static constexpr unsigned requiredPresents=60;
    void reset() noexcept {*this={};}
    bool observe(UINT64 draws,UINT64 sealed) noexcept {
        if(!initialized_){previousDraws_=draws;previousSeals_=sealed;initialized_=true;return false;}
        if(draws<previousDraws_||sealed<previousSeals_)stagnantPresents_=0;
        else if(draws>previousDraws_&&sealed==previousSeals_){
            if(stagnantPresents_<requiredPresents)++stagnantPresents_;
        }else stagnantPresents_=0;
        previousDraws_=draws;previousSeals_=sealed;
        if(!reported_&&stagnantPresents_>=requiredPresents){reported_=true;return true;}
        return false;
    }
    unsigned stagnantPresents()const noexcept{return stagnantPresents_;}
};
// Aggregate every observer-mode refusal, not disk I/O per draw.
// Fixed capacity, saturating counts and explicit overflow.
// The owner render thread is the only caller.
class PrivatePreflightRefusals {
    struct Entry {
        char vs[65]{},ps[65]{};
        unsigned vertexClass{},vertexReason{},materialReason{},materialRefusal{},stage{};
        bool depthOnly{},material{};
        HRESULT hr{};
        UINT64 count{};
    };
    std::array<Entry,512> entries_{};
    UINT used_{};
    UINT64 total_{},overflow_{};
    HANDLE file_=INVALID_HANDLE_VALUE;
    bool tried_{};
    static void inc(UINT64& n) noexcept {if(n!=UINT64(-1))++n;}
    static const char* materialRefusalName(unsigned r) noexcept {
        constexpr const char* names[]{"none","unavailable","descriptor","output","input","screenMask","screenProof","resource","cameraBuffer"};
        return r<sizeof(names)/sizeof(names[0])?names[r]:"unknown";
    }
    static const char* stageName(unsigned r) noexcept {
        constexpr const char* names[]{"callback_hresult","forbidden_submit","raster_commit","vertex_unregistered","candidate_rejected","frame_identity","raster_witness"};
        return r<sizeof(names)/sizeof(names[0])?names[r]:"unknown";
    }
    static const char* vertexReasonName(unsigned r) noexcept {
        constexpr const char* names[]{"none","missing_shader","unregistered","layout","dependency_analysis","missing_projection_rows","additional_rows"};
        return r<sizeof(names)/sizeof(names[0])?names[r]:"unknown";
    }
public:
    void hit(const char* vs,const char* ps,unsigned cls,bool depthOnly,bool material,
        unsigned materialReason,unsigned materialRefusal,HRESULT hr,unsigned stage,unsigned vertexReason=0) noexcept {
        inc(total_);
        for(UINT i=0;i<used_;++i){
            auto& e=entries_[i];
            if(e.vertexClass==cls&&e.vertexReason==vertexReason&&e.depthOnly==depthOnly&&e.material==material&&
               e.materialReason==materialReason&&e.materialRefusal==materialRefusal&&
               e.hr==hr&&e.stage==stage&&!std::memcmp(e.vs,vs,65)&&!std::memcmp(e.ps,ps,65)){
                inc(e.count);return;
            }
        }
        if(used_==entries_.size()){inc(overflow_);return;}
        auto& e=entries_[used_++];
        std::memcpy(e.vs,vs,65);std::memcpy(e.ps,ps,65);
        e.vertexClass=cls;e.vertexReason=vertexReason;e.depthOnly=depthOnly;e.material=material;
        e.materialReason=materialReason;e.materialRefusal=materialRefusal;e.hr=hr;e.stage=stage;e.count=1;
    }
    UINT64 total()const noexcept{return total_;}
    UINT64 overflow()const noexcept{return overflow_;}
    UINT64 countAt(unsigned i)const noexcept{return i<used_?entries_[i].count:0;}
    void snapshot(UINT64 present) noexcept {
        if(!tried_){
            tried_=true;
            wchar_t path[1024]{};
            const DWORD len=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
            constexpr wchar_t suffix[]=L".ngx-refusals.log";
            if(len>=4&&len<1024&&len+sizeof(suffix)/sizeof(wchar_t)<=1024&&path[1]==L':'&&path[2]==L'\\'){
                std::wmemcpy(path+len,suffix,sizeof(suffix)/sizeof(wchar_t));
                file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            }
        }
        if(file_==INVALID_HANDLE_VALUE)return;
        LARGE_INTEGER zero{};if(!SetFilePointerEx(file_,zero,nullptr,FILE_BEGIN))return;
        char line[384]{};
        const auto write=[&](int n) noexcept {
            DWORD written=0;
            return n>0&&n<int(sizeof(line))&&WriteFile(file_,line,static_cast<DWORD>(n),&written,nullptr)&&written==static_cast<DWORD>(n);
        };
        if(!write(std::snprintf(line,sizeof(line),"present=%llu total=%llu overflow=%llu\n",
            static_cast<unsigned long long>(present),static_cast<unsigned long long>(total_),static_cast<unsigned long long>(overflow_))))return;
        for(UINT i=0;i<used_;++i){
            const auto& e=entries_[i];
            if(!write(std::snprintf(line,sizeof(line),"vs=%.64s ps=%.64s class=%u vertexReason=%u vertexReasonName=%s depthOnly=%u material=%u materialReason=%u materialRefusal=%s hr=0x%08lx stage=%u reason=%s count=%llu\n",
                e.vs,e.ps,e.vertexClass,e.vertexReason,vertexReasonName(e.vertexReason),unsigned(e.depthOnly),unsigned(e.material),
                e.materialReason,materialRefusalName(e.materialRefusal),static_cast<unsigned long>(e.hr),e.stage,stageName(e.stage),
                static_cast<unsigned long long>(e.count))))return;
        }
        SetEndOfFile(file_);
    }
};
class PrivateTrialProgress {
    static constexpr unsigned count=static_cast<unsigned>(TrialStep::count);
    std::array<UINT64,count> totals_{};
    HANDLE file_=INVALID_HANDLE_VALUE;
    bool tried_{};
    UINT64 samples_{};
public:
    static constexpr unsigned recordBytes=3072, slots=64, initialSlots=8;
    void hit(TrialStep step) noexcept {
        const auto i=static_cast<unsigned>(step);
        if(i<count&&totals_[i]!=UINT64(-1))++totals_[i];
    }
    void sampleAbsolute(TrialStep step,UINT64 value) noexcept {
        const auto i=static_cast<unsigned>(step);
        if(i<count)totals_[i]=value;
    }
    UINT64 value(TrialStep step)const noexcept {
        const auto i=static_cast<unsigned>(step);
        return i<count?totals_[i]:0;
    }
    static constexpr bool due(UINT64 n) noexcept {return n&&(n<=initialSlots||n%60==0);}
    static constexpr unsigned slot(UINT64 sample) noexcept {
        return sample<initialSlots?static_cast<unsigned>(sample):initialSlots+static_cast<unsigned>((sample-initialSlots)%(slots-initialSlots));
    }
    void snapshot() noexcept {
        if(!due(value(TrialStep::present))||samples_==UINT64(-1))return;
        if(!tried_){
            tried_=true;
            wchar_t path[1024]{};
            const DWORD len=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
            constexpr wchar_t suffix[]=L".ngx-progress.log";
            if(len>=4&&len<1024&&len+sizeof(suffix)/sizeof(wchar_t)<=1024&&path[1]==L':'&&path[2]==L'\\'){
                std::wmemcpy(path+len,suffix,sizeof(suffix)/sizeof(wchar_t));
                file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            }
        }
        if(file_==INVALID_HANDLE_VALUE)return;
        constexpr const char* labels[]{"present","publication_ready","depth_shader","depth_candidate","motion_shader","motion_candidate","depth_pair","depth_selected","main_draw","vertex_rejected","binding_rejected","begin_rejected","buffer_rejected","preflight_ok","preflight_rejected","preflight_ready","jitter_ok","jitter_rejected","opaque_draw","geometry_rejected","seal_ok","seal_rejected","depth_route","motion_captured","copy_joined","compose_attempt","compose_ok","present_join","history_discard","alternate_ignored","present_failed","command_list","upload_missing","motion_upload_missing","vs_null","vs_unknown","vs_layout","vs_analysis","vs_projection","vs_extra_rows","vs_no_identity","non_camera_exempt","non_camera_state_rejected","camera_candidate","compose_seen","compose_pub_blocked","compose_route_blocked","compose_geom_blocked","compose_depth_blocked","bind_viewport","bind_source","bind_depth_class","bind_material","bind_pixel","bind_late","material_viewport","material_reflect","material_camera","material_slots","material_link","material_raster","material_ok","material_xy_ok","hooked_draw_immediate","hooked_draw_other","present_owner_mismatch","present_selected_chain_mismatch","present_legacy_thread_mismatch","present_legacy_chain_mismatch","coverage_scene_present","coverage_sealed_present","jitter_only_native_frames","jitter_only_shifted_frames","jitter_only_failed","query_loss","query_blocked_samples","raster_abort","diagnostic_seal","diagnostic_compose","diagnostic_present","prototype_retry"};
        static_assert(sizeof(labels)/sizeof(labels[0])==count);
        // Each unsigned 64-bit decimal counter can occupy 20 digits.
        // Include separators, sample prefix, newline and terminator.
        constexpr auto worstCase=[](const auto& names) constexpr {
            unsigned bytes=7+20+2;
            for(const char* name:names){while(*name++){++bytes;}bytes+=22;}
            return bytes;
        };
        static_assert(worstCase(labels)<=recordBytes,"private progress record too small");
        char line[recordBytes]{};
        int used=std::snprintf(line,sizeof(line),"sample=%llu",static_cast<unsigned long long>(samples_));
        for(unsigned i=0;i<count&&used>0&&used<int(sizeof(line));++i){
            const int added=std::snprintf(line+used,sizeof(line)-used," %s=%llu",labels[i],static_cast<unsigned long long>(totals_[i]));
            if(added<0||added>=int(sizeof(line))-used)return;
            used+=added;
        }
        if(used<=0||used>=int(sizeof(line)))return;
        std::memset(line+used,' ',sizeof(line)-used);line[sizeof(line)-1]='\n';
        LARGE_INTEGER offset{};offset.QuadPart=UINT64(slot(samples_))*recordBytes;
        DWORD written=0;
        if(SetFilePointerEx(file_,offset,nullptr,FILE_BEGIN)&&WriteFile(file_,line,sizeof(line),&written,nullptr)&&written==sizeof(line))++samples_;
    }
};
}
