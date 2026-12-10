#pragma once
#ifdef _WIN32
#include <windows.h>
namespace fc4native {
// Only the standalone private NGX build can enable this gate.
static constexpr bool privatePermissiveBuilt() noexcept {
#ifdef FC4_PRIVATE_PERMISSIVE_DIAGNOSTIC
    return true;
#else
    return false;
#endif
}
// This define exists only on the prototype-live branch, and only in
// the private opt-in build. Ordinary and public builds remain strict.
static constexpr bool privatePrototypeLiveBuilt() noexcept {
#if defined(FC4_PRIVATE_PERMISSIVE_DIAGNOSTIC) && defined(FC4_PRIVATE_PROTOTYPE_LIVE)
    return true;
#else
    return false;
#endif
}
inline bool privatePermissiveRequested() noexcept {
    wchar_t flag[2]{};
    return GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_PERMISSIVE_DIAGNOSTIC",flag,2)==1&&flag[0]==L'1';
}
// Only a private, explicitly requested prototype may use the existing
// positive structural scene-writer proof in place of the archived digest.
constexpr bool prototypeStructuralSceneWriterAllowed(bool built,bool diagnostic,bool externalAdmission,bool archivedTrial) noexcept {
    return built&&diagnostic&&!externalAdmission&&archivedTrial;
}
// Retention is not permission for GPU intervention under a query.
constexpr bool prototypePendingQueryWait(bool prototype,bool knownActive,bool withinWindow,bool routePass) noexcept {
    return prototype&&knownActive&&withinWindow&&!routePass;
}
// Relax only pre-submission classification/admission refusals. No API/device
// failure, issued/repeated draw, or boundary loss becomes a soft refusal.
constexpr bool privateDiagnosticSoftRefusal(HRESULT hr,bool issued,bool consistent,bool boundary) noexcept {
    return !issued&&consistent&&!boundary&&(hr==S_FALSE||hr==E_INVALIDARG);
}
static_assert(privateDiagnosticSoftRefusal(S_FALSE,false,true,false));
static_assert(privateDiagnosticSoftRefusal(E_INVALIDARG,false,true,false));
static_assert(!privateDiagnosticSoftRefusal(E_FAIL,false,true,false));
static_assert(!privateDiagnosticSoftRefusal(E_OUTOFMEMORY,false,true,false));
static_assert(!privateDiagnosticSoftRefusal(S_FALSE,true,true,false));
static_assert(!privateDiagnosticSoftRefusal(S_FALSE,false,false,false));
static_assert(!privateDiagnosticSoftRefusal(S_FALSE,false,true,true));
}
#endif
