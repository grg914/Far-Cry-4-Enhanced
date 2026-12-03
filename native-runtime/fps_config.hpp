#pragma once
#include <string>
#include <string_view>
#include <cstdint>

namespace fc4native {
// Byte-preserving edit of the existing Enhanced.cfg. No other settings
// are interpreted, activated or changed. Explicit off/fps only: do not
// silently downgrade diagnostic frametime or pending PC latency.
constexpr std::size_t maxFpsConfig=16384;
enum class FpsConfigResult {ok,invalid,unsupported};
struct FpsConfigField {std::size_t start{},length{};std::uint32_t mode{};};
inline FpsConfigResult findFpsConfigField(std::string_view raw,FpsConfigField& out) noexcept {
    if(raw.empty()||raw.size()>maxFpsConfig)return FpsConfigResult::invalid;
    for(unsigned char c:raw)
        if(c==0||(c<32&&c!='\r'&&c!='\n'&&c!='\t')||c==127)return FpsConfigResult::invalid;
    auto trim=[](std::string_view v) noexcept {
        while(!v.empty()&&(v.front()==' '||v.front()=='\t'))v.remove_prefix(1);
        while(!v.empty()&&(v.back()==' '||v.back()=='\t'))v.remove_suffix(1);
        return v;
    };
    bool found=false;FpsConfigField field{};FpsConfigResult result=FpsConfigResult::invalid;
    for(std::size_t pos=0;pos<raw.size();){
        auto end=raw.find('\n',pos);
        if(end==std::string_view::npos)end=raw.size();
        auto line=raw.substr(pos,end-pos);
        if(!line.empty()&&line.back()=='\r'&&end<raw.size())line.remove_suffix(1);
        if(line.find('\r')!=std::string_view::npos)return FpsConfigResult::invalid;
        line=trim(line);
        if(!line.empty()&&line.front()!='#'){
            const auto equal=line.find('=');
            if(equal==std::string_view::npos||trim(line.substr(0,equal)).empty())return FpsConfigResult::invalid;
            const auto key=trim(line.substr(0,equal));
            const auto value=trim(line.substr(equal+1));
            if(key=="fps_overlay"){
                if(found||value.empty())return FpsConfigResult::invalid;
                found=true;
                field.start=static_cast<std::size_t>(value.data()-raw.data());field.length=value.size();
                if(value=="off"||value=="fps"){
                    field.mode=value=="fps"?1u:0u;result=FpsConfigResult::ok;
                }else if(value=="on"||value=="fps_latency")result=FpsConfigResult::unsupported;
                else result=FpsConfigResult::invalid;
            }
        }
        pos=end<raw.size()?end+1:end;
    }
    if(result==FpsConfigResult::ok)out=field;
    return result;
}
inline FpsConfigResult editFpsConfig(std::string_view raw,std::uint32_t mode,std::string& out){
    if(mode>1)return FpsConfigResult::unsupported;
    FpsConfigField field{};
    const auto result=findFpsConfigField(raw,field);
    if(result!=FpsConfigResult::ok)return result;
    std::string edited(raw);
    edited.replace(field.start,field.length,mode?"fps":"off");
    out.swap(edited);return FpsConfigResult::ok;
}
}
