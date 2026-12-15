#pragma once
// Internal admission only. Never infer NR support from SR, RTX family,
// Streamline's generic D3D11 support, or a DLL name. No SDK calls here.
namespace fc4nr {
enum class OfficialReason {
    disabled, native_mode, diagnostic_copy, sdk_missing, api_unconfirmed,
    unsupported_device, session_conflict, integration_unqualified, ready
};
struct OfficialEvidence {
    bool authorizedSdk{}, nativeD3D11{}, deviceSupported{},
         sameSessionSupported{}, integrationQualified{};
};
constexpr OfficialReason officialD3D11Admission(bool requested, int mode,
    bool copyStage, OfficialEvidence e = {}) noexcept {
    if (!requested) return OfficialReason::disabled;
    // Main Pass257 menu: 0..4 temporal, 5 native. Unknown is native/refused.
    if (mode < 0 || mode > 4) return OfficialReason::native_mode;
    if (copyStage) return OfficialReason::diagnostic_copy;
    if (!e.authorizedSdk) return OfficialReason::sdk_missing;
    if (!e.nativeD3D11) return OfficialReason::api_unconfirmed;
    if (!e.deviceSupported) return OfficialReason::unsupported_device;
    if (!e.sameSessionSupported) return OfficialReason::session_conflict;
    if (!e.integrationQualified) return OfficialReason::integration_unqualified;
    return OfficialReason::ready;
}
// Menu is not allowed to advertise an operational toggle until the exact
// official path is qualified. These inputs are not user-settable settings.
constexpr bool officialMenuAvailable(OfficialEvidence e = {}) noexcept {
    return officialD3D11Admission(true,0,false,e) == OfficialReason::ready;
}
}
