// SDK-free backend for hosted CI builds of the direct proxy. prepare() fails,
// so the controller never arms and the game always renders natively.
#include "direct_dlaa_backend.hpp"
#include <new>
namespace fc4direct {
namespace {
class NullBackend final : public Backend {
public:
    HRESULT prepare(ID3D11DeviceContext*, UINT, UINT, UINT, UINT) noexcept override { return E_NOTIMPL; }
    HRESULT evaluate(ID3D11DeviceContext*, const BackendInputs&) noexcept override { return E_NOTIMPL; }
    void release(ID3D11DeviceContext*) noexcept override {}
};
}
Backend* createBackend(bool) noexcept { return new (std::nothrow) NullBackend(); }
}
