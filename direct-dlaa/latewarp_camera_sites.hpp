#pragma once
#include "../native-runtime/startup_identity.hpp"
#include <cstring>
namespace fc4direct {
// One bounded read-only comparison of historical instruction encodings
// from the 2018 FransBouma camera table. Not executable function addresses,
// producer proof or a hook. Do not scan arbitrary pages or export bytes.
// Call only within the existing exact-game-build capture opt-in.
inline void observeHistoricalCameraSites(void(*log)(const char*) noexcept) noexcept {
    if(!log)return;
    const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"FC64.dll"));
    if(!base)return;
    struct Site {unsigned rva,size;unsigned char bytes[6];};
    // Independently encoded single x64 instructions described in the source.
    constexpr Site sites[]{
        {0x29b0c6,5,{0xf3,0x0f,0x10,0x41,0x14}},
        {0x1eba1c,3,{0x89,0x41,0x4c}},
        {0x1eba22,3,{0x89,0x41,0x50}},
        {0x1eba28,3,{0x89,0x41,0x54}},
        {0x890cdb,6,{0xf3,0x41,0x0f,0x11,0x46,0x54}},
        {0x890ce7,6,{0xf3,0x41,0x0f,0x11,0x4e,0x58}},
        {0x890cf3,6,{0xf3,0x41,0x0f,0x11,0x46,0x5c}}
    };
    for(const auto& s:sites){
        if(base>UINTPTR_MAX-s.rva)continue;
        const auto* pc=reinterpret_cast<const void*>(base+s.rva);
        const auto caller=fc4native::startupCaller(pc);
        MEMORY_BASIC_INFORMATION mem{};unsigned char bytes[6]{};SIZE_T count=0;
        const bool executable=caller.rva==s.rva&&!std::strcmp(caller.module,"fc64")&&
            VirtualQuery(pc,&mem,sizeof(mem))==sizeof(mem);
        const auto off=reinterpret_cast<std::uintptr_t>(pc)-reinterpret_cast<std::uintptr_t>(mem.BaseAddress);
        const bool readable=executable&&off<=mem.RegionSize&&s.size<=mem.RegionSize-off&&
            ReadProcessMemory(GetCurrentProcess(),pc,bytes,s.size,&count)&&count==s.size;
        const bool match=readable&&!std::memcmp(bytes,s.bytes,s.size);
        char line[224];std::snprintf(line,sizeof(line),"latewarp_historical_camera_site rva=%u executable=%d readable=%d opcode_match=%d begin_rva=%u end_rva=%u candidate_only\r\n",
            s.rva,executable?1:0,readable?1:0,match?1:0,caller.beginRva,caller.endRva);log(line);
    }
}
}
