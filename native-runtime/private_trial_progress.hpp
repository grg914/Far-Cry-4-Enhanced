#pragma once
#include <windows.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <cwchar>
namespace fc4native {
// Private trial, selected owner only. Fixed memory and bounded disk use.
enum class TrialStep { present, publication_ready, depth_shader, depth_candidate, motion_shader, motion_candidate, depth_pair, depth_selected, main_draw, vertex_rejected, binding_rejected, begin_rejected, buffer_rejected, preflight_ok, preflight_rejected, preflight_ready, jitter_ok, jitter_rejected, opaque_draw, geometry_rejected, seal_ok, seal_rejected, depth_route, motion_captured, copy_joined, compose_attempt, compose_ok, present_join, history_discard, alternate_ignored, present_failed, command_list, upload_missing, motion_upload_missing, vs_null, vs_unknown, vs_layout, vs_analysis, vs_projection, vs_extra_rows, vs_no_identity, non_camera_exempt, non_camera_state_rejected, camera_candidate, compose_seen, compose_pub_blocked, compose_route_blocked, compose_geom_blocked, compose_depth_blocked, bind_viewport, bind_source, bind_depth_class, bind_material, bind_pixel, bind_late, material_viewport, material_reflect, material_camera, material_slots, material_link, material_raster, material_ok, material_xy_ok, count };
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
        constexpr const char* labels[]{"present","publication_ready","depth_shader","depth_candidate","motion_shader","motion_candidate","depth_pair","depth_selected","main_draw","vertex_rejected","binding_rejected","begin_rejected","buffer_rejected","preflight_ok","preflight_rejected","preflight_ready","jitter_ok","jitter_rejected","opaque_draw","geometry_rejected","seal_ok","seal_rejected","depth_route","motion_captured","copy_joined","compose_attempt","compose_ok","present_join","history_discard","alternate_ignored","present_failed","command_list","upload_missing","motion_upload_missing","vs_null","vs_unknown","vs_layout","vs_analysis","vs_projection","vs_extra_rows","vs_no_identity","non_camera_exempt","non_camera_state_rejected","camera_candidate","compose_seen","compose_pub_blocked","compose_route_blocked","compose_geom_blocked","compose_depth_blocked","bind_viewport","bind_source","bind_depth_class","bind_material","bind_pixel","bind_late","material_viewport","material_reflect","material_camera","material_slots","material_link","material_raster","material_ok","material_xy_ok"};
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
