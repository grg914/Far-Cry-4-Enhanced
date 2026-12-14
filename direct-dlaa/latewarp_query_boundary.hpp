#pragma once
#include "../native-runtime/native_active_queries.hpp"
namespace fc4direct {
// Reuse the native runtime's exact Begin/End observer. A clear witness is
// only for the hooked immediate context, not a GPU retirement fence or
// proof of submissions predating hook installation. Serial owner required.
inline bool latewarpQueryBoundary(ID3D11DeviceContext* c,ID3D11DeviceContext* observed,
    const fc4native::NativeActiveQueries& queries,std::uint64_t& epoch) noexcept {
    if(!c||c!=observed||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||queries.lossMask())return false;
    const auto candidate=queries.beginEpoch();
    if(!queries.clearSince(candidate))return false;
    Microsoft::WRL::ComPtr<ID3D11Predicate> predicate;BOOL value=FALSE;
    c->GetPredication(predicate.GetAddressOf(),&value);
    // A private draw/dispatch must not depend on the game's predication.
    // Do not clear or modify the application's predicate.
    if(predicate||!queries.clearSince(candidate)||queries.lossMask())return false;
    epoch=candidate;return true;
}
}
