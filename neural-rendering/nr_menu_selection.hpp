#pragma once
#include "nr_official_gate.hpp"
namespace fc4nr {
// User requests are not capability evidence. DLAA uses Enhanced (route
// selector does not change the DLAA pipeline); each SR route is independent.
enum class Method { enhanced, motor, hybrid };
enum class Request { off, preSR, postSR };
struct Preferences { int enhanced{}, motor{}, hybrid{}; };
constexpr int methodPreference(int mode,int route,Preferences p) noexcept {
    return mode<0||mode>4||route<0||route>2?0:mode==0||route==0?p.enhanced:route==1?p.motor:p.hybrid;
}
// Reflex 2 Frame Warp is independent from NR and from ordinary Reflex.
// This selector returns a REQUEST, never a claim of Latewarp availability.
constexpr bool latewarpRequested(int mode, int route, bool diagnostic, Preferences p) noexcept {
    return !diagnostic && mode >= 0 && mode <= 4 && route >= 0 && route <= 2 &&
        methodPreference(mode,route,p) == 1;
}
// Read-only developer capture is explicit and independent of a live
// Frame Warp preference. Native/final-only and diagnostic copy routes
// do not expose the full temporal input hooks.
constexpr bool latewarpCaptureAllowed(int mode,int route,bool incompatible,bool explicitCapture) noexcept {
    return explicitCapture&&!incompatible&&mode>=0&&mode<=4&&route>=0&&route<=2;
}
// Frame Warp request raises the classic Reflex floor to Low Latency.
 // Retain the user's original classic preference, including Boost; removing
 // the Frame Warp request restores it. Native mode keeps classic Reflex only.
constexpr int reflexLevel(int mode, int route, bool diagnostic, int classic, Preferences warp) noexcept {
    if (mode < 0 || mode > 5) return 0;
    const int level = classic < 0 ? 0 : classic > 2 ? 2 : classic;
    return level == 0 && latewarpRequested(mode, route, diagnostic, warp) ? 1 : level;
}
struct MethodEvidence { OfficialEvidence pre{}, post{}; };
struct MenuSelection {
    Method method{Method::enhanced};
    Request requested{Request::off}, effective{Request::off};
    OfficialReason reason{OfficialReason::disabled};
};
constexpr MenuSelection selectMenu(int mode, int route, bool copy, Preferences p,
    MethodEvidence enhanced = {}, MethodEvidence motor = {}) noexcept {
    MenuSelection s{};
    if (mode < 0 || mode > 4 || route < 0 || route > 2) {
        s.reason = OfficialReason::native_mode; return s;
    }
    s.method = mode == 0 || route == 0 ? Method::enhanced : route == 1 ? Method::motor : Method::hybrid;
    const int raw = methodPreference(mode,route,p);
    if (raw < 1 || raw > 2) return s;
    s.requested = static_cast<Request>(raw);
    if(s.method==Method::hybrid)return s; // no D3D11 claim for D3D12 backend
    const auto e = s.method == Method::motor ? motor : enhanced;
    s.reason = officialD3D11Admission(true, mode, copy, raw == 1 ? e.pre : e.post);
    if (s.reason == OfficialReason::ready) s.effective = s.requested;
    return s;
}
}
