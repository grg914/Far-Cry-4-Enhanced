#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include "temporal_registry.hpp"
namespace fc4 {
// Host callback contract: call immediately after successful CreatePixelShader with the
// actual creation arguments, then observe before a draw on the owning render thread.
// No hooks are installed here. No pixels, constants or game memory are copied.
class TemporalShaderProbe {
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader_;
    const TemporalSlots* slots_{};
public:
    bool identify(ID3D11PixelShader*, const void* bytecode, size_t size) noexcept;
    ObservationStatus observe(ID3D11DeviceContext*, TemporalObservation&) const noexcept;
};
}
#endif
