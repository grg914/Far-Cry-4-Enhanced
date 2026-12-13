#pragma once
#include "nr_official_gate.hpp"
namespace fc4nr {
// User requests are not capability evidence. DLAA uses Enhanced (route
// selector does not change the DLAA pipeline); each SR route is independent.
enum class Method { enhanced, motor };
enum class Request { off, preSR, postSR };
struct Preferences { int enhanced{}, motor{}; };
// Reflex 2 Frame Warp is independent from NR and from ordinary Reflex.
// This selector returns a REQUEST, never a claim of Latewarp availability.
constexpr bool latewarpRequested(int mode, int route, bool diagnostic, Preferences p) noexcept {
    return !diagnostic && mode >= 0 && mode <= 4 && route >= 0 && route <= 1 &&
        (mode != 0 && route == 1 ? p.motor : p.enhanced) == 1;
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
    if (mode < 0 || mode > 4 || route < 0 || route > 1) {
        s.reason = OfficialReason::native_mode; return s;
    }
    s.method = mode != 0 && route == 1 ? Method::motor : Method::enhanced;
    const int raw = s.method == Method::motor ? p.motor : p.enhanced;
    if (raw < 1 || raw > 2) return s;
    s.requested = static_cast<Request>(raw);
    const auto e = s.method == Method::motor ? motor : enhanced;
    s.reason = officialD3D11Admission(true, mode, copy, raw == 1 ? e.pre : e.post);
    if (s.reason == OfficialReason::ready) s.effective = s.requested;
    return s;
}
}
