#pragma once
#include <d3d11.h>

namespace fc4native {
using QueryGuardCallback=HRESULT (*)(void*) noexcept;
// Execute one owner-thread private draw while the native immediate-context
// query observer is known clear and locked against Begin/End/command-list calls.
HRESULT withNativeQueryGuard(ID3D11DeviceContext*,QueryGuardCallback,void*) noexcept;
}
