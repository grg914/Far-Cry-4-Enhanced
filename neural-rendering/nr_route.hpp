#pragma once
// Internal route admission; never a vendor capability probe or a live setting.
#include "nr_official_gate.hpp"
namespace fc4nr {
enum class Route { off, nativeD3D11, sharedD3D12 };
struct InteropEvidence {
    bool authorizedSdk{}, officialD3D12{}, deviceSupported{},
         compatibleSessions{}, transportQualified{}, integrationQualified{};
};
constexpr OfficialReason routeAdmission(Route route, int mode, bool copy,
    OfficialEvidence native = {}, InteropEvidence interop = {}) noexcept {
    if (route == Route::off) return OfficialReason::disabled;
    if (route == Route::nativeD3D11)
        return officialD3D11Admission(true, mode, copy, native);
    if (route != Route::sharedD3D12) return OfficialReason::disabled;
    if (mode < 0 || mode > 4) return OfficialReason::native_mode;
    if (copy) return OfficialReason::diagnostic_copy;
    if (!interop.authorizedSdk) return OfficialReason::sdk_missing;
    if (!interop.officialD3D12) return OfficialReason::api_unconfirmed;
    if (!interop.deviceSupported) return OfficialReason::unsupported_device;
    if (!interop.compatibleSessions) return OfficialReason::session_conflict;
    if (!interop.transportQualified || !interop.integrationQualified)
        return OfficialReason::integration_unqualified;
    return OfficialReason::ready;
}
// No silent fallback to a different backend. A single immutable choice per
// session; a failed route returns off and the existing DLSS stays authoritative.
constexpr Route admittedRoute(Route requested, int mode, bool copy,
    OfficialEvidence native = {}, InteropEvidence interop = {}) noexcept {
    return routeAdmission(requested,mode,copy,native,interop) == OfficialReason::ready
        ? requested : Route::off;
}
}
