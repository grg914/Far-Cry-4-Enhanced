#pragma once
#ifdef _WIN32
#include "d3d11_bridge.hpp"
#include "session.hpp"
#include "dunia_conversion.hpp"
namespace fc4 {
// All resources and constants must be supplied by a verified host. This is not
// a shader discovery routine. Output is isolated, caller publishes only on success.
struct D3DFrame {
    ID3D11Texture2D* color{},*output{},*depth{},*motion{},*exposure{};
    sl::Constants constants{};
    uint32_t index{};
    bool semanticsVerified{},resolutionSeparated{},hudSeparate{},safeBoundary{};
    bool hdr{},autoExposure{};
    float preExposure{1.f};
};
HRESULT createDlssOutput(ID3D11Device*,UINT width,UINT height,ID3D11Texture2D**) noexcept;
// Optional controlled-host resources. No engine allocations are intercepted.
// All resources are created transactionally; existing bundles are not overwritten.
struct D3DRenderTargets {
    ComPtr<ID3D11Texture2D> color,depth,motion,output;
    ComPtr<ID3D11RenderTargetView> colorRtv,motionRtv;
    ComPtr<ID3D11DepthStencilView> depthDsv;
    ComPtr<ID3D11ShaderResourceView> colorSrv,depthSrv,motionSrv,outputSrv;
    bool empty() const noexcept {
        return !color&&!depth&&!motion&&!output&&!colorRtv&&!motionRtv&&!depthDsv&&!colorSrv&&!depthSrv&&!motionSrv&&!outputSrv;
    }
};
HRESULT createRenderTargets(ID3D11Device*,UINT renderWidth,UINT renderHeight,UINT outputWidth,UINT outputHeight,D3DRenderTargets&) noexcept;
class D3DFrameExecutor {
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext1> context_;
    ComPtr<ID3DDeviceContextState> scratch_,previous_;
    DWORD owner_{};
    bool active_{};
    bool save() noexcept;
    void restore() noexcept;
    Reply renderImpl(Session&,const D3DFrame&,ID3D11Texture2D* destination);
public:
    D3DFrameExecutor()=default;
    D3DFrameExecutor(const D3DFrameExecutor&)=delete;
    D3DFrameExecutor& operator=(const D3DFrameExecutor&)=delete;
    ~D3DFrameExecutor(){restore();}
    HRESULT initialize(ID3D11DeviceContext*,ID3D11Device* expected) noexcept;
    Reply render(Session&,const D3DFrame&);
    // Optional controlled-host scene publication, same-size FP16 copy only.
    // Destination must be independently verified as safe before HUD, not a guessed game target.
    Reply renderTo(Session&,const D3DFrame&,ID3D11Texture2D* destination);
    Reply renderDuniaTo(Session&,D3DFrame,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&,ID3D11Texture2D* destination);
    bool matches(ID3D11DeviceContext* c) const noexcept;
};
}
#endif
