#pragma once
#ifdef _WIN32
#include "d3d11_bridge.hpp"
#include "dunia_conversion.hpp"
#include "../native-runtime/native_hooks.hpp"
#include <array>
namespace fc4 {
// Explicit controlled geometry path. One upload per verified source generation,
// reused for multiple draws. No game hooks, no GPU readback or global mutation.
// Caller must independently verify all shader uses of the substituted fields,
// exact fresh CPU mirror, main scene depth, and coverage across the frame.
class DuniaJitterDraw {
public:
    // Explicit caller-attested offline/controlled path. Caller must prove
    // VS/HS/DS linkage, invariant upstream outputs, patch topology and
    // exact DS-local camera dependencies; not a native-hook admission.
    struct DomainProof {
        ID3D11HullShader* hull{};
        ID3D11DomainShader* domain{};
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        bool motion{}; // separately verified previous clip and archived PS
        bool finalGeometry{}; // exact upstream HS/DS; patch GS b0
        bool coveragePixel{}; // exact registered no-output PS and invariant linked varyings
    };
private:
    ComPtr<ID3D11DeviceContext1> context_;
    ComPtr<ID3D11Buffer> scratch_,source_,pixelScratch_;
    UINT64 pixelScratchEpoch_{};
    sl::float2 pixelScratchJitter_{};
    bool pixelScratchMaterialXY_{};
    ComPtr<ID3D11VertexShader> vertex_;
    ComPtr<ID3D11PixelShader> pixel_;
    ComPtr<ID3D11DepthStencilView> depth_;
    DWORD owner_{};
    UINT width_{},height_{},bytes_{};
    UINT64 epoch_{},explicitHighWater_{},preparedInterval_{};
    bool ready_{},submitting_{}; // render-owner only, synchronous substitution scope
    sl::float2 jitter_{};
    DuniaProjectionWitness witness_;
    DuniaRasterJitterCache projectionMath_;
    const char* refusal_{}; // static reason, render owner only; no shader data
    DuniaProjectionMismatch mismatch_{};
    DuniaCameraPair cameraPair_{};
    DuniaPatchAudit patchAudit_{},preparedAudit_{}; // last successful call vs reusable prepared payload
    HRESULT reject(const char* reason) noexcept {refusal_=reason;return E_INVALIDARG;}
    HRESULT prepareCurrent(ID3D11Buffer*,const float*,UINT,ID3D11VertexShader*,ID3D11PixelShader*,
        ID3D11DepthStencilView*,UINT,UINT,UINT64,sl::float2,bool,bool validateOnly=false) noexcept;
    HRESULT drawCurrent(UINT64,void (*)(void*) noexcept,void*,bool,bool,bool,ID3D11Buffer*,ID3D11GeometryShader* expectedGeometry=nullptr,ID3D11Buffer* pixelReplacement=nullptr,bool materialPixel=false,const DomainProof* domainProof=nullptr,bool coverageOutputProof=false,UINT materialSlots=0,bool materialCameraB0=false,bool materialCompensatedXY=false,bool materialBeforeSeal=false) noexcept;
public:
    HRESULT initialize(ID3D11DeviceContext*,UINT allocationBytes) noexcept;
    // CPU mirror is the entire original allocation; no truncated tail.
    HRESULT prepare(ID3D11Buffer*,const float* words,UINT allocationBytes,
        ID3D11VertexShader*,ID3D11PixelShader*,ID3D11DepthStencilView*,UINT width,UINT height,
        UINT64 epoch,sl::float2 jitter,bool sourceFreshAndRouteVerified) noexcept;
    // Exact source binding/viewport/shaders/depth checked again. Callback
    // submits exactly one geometry draw, no state changes or reentrancy.
    // S_OK means draw submitted with scratch constants; failure means no draw.
    HRESULT draw(UINT64 epoch,void (*submit)(void*) noexcept,void* user,bool viewportZeroVerified=false,bool depthOnlyVerified=false,bool validateOnly=false) noexcept;
    // Direct adapter for FC4ReadNativeUploadCandidate. The caller must
    // independently establish complete writer, shader and geometry coverage.
    // A nonnull verifiedGeometry selects GS b0 rather than VS b0. Caller
    // must additionally certify the exact VS-GS linkage and emitted raster
    // projection; VS constants remain untouched. Never infer this from a
    // bound GS alone. The native hook supplies the exact pointer only for
    // the guarded private depth-only class.
    using UploadRead=HRESULT (WINAPI*)(ID3D11DeviceContext*,ID3D11Buffer*,float*,UINT,UINT64*) noexcept;
    HRESULT drawFromUpload(ID3D11DeviceContext*,UploadRead,ID3D11Buffer*,
        ID3D11VertexShader*,ID3D11PixelShader*,ID3D11DepthStencilView*,UINT,UINT,
        sl::float2,bool coverageVerified,void (*submit)(void*) noexcept,void*,bool viewportZeroVerified=false,bool depthOnlyVerified=false,bool validateOnly=false,bool allowEquivalentPixelSource=false,
        ID3D11GeometryShader* verifiedGeometry=nullptr,UINT64 frameInterval=0,bool materialPixel=false,const DomainProof* domainProof=nullptr,bool coverageOutputProof=false,UINT materialSlots=0,bool materialCameraB0=false,bool materialCompensatedXY=false,bool readOnlyMotionColor=false,bool captureCameraPair=false,bool materialBeforeSeal=false) noexcept;
    // Nonzero interval enables the frame-wide original camera join.
    const DuniaProjectionWitness& witness() const noexcept{return witness_;}
    const char* lastRefusal() const noexcept{return refusal_;}
    const DuniaProjectionMismatch& lastMismatch() const noexcept{return mismatch_;}
    const DuniaCameraPair& lastCameraPair() const noexcept{return cameraPair_;}
    const DuniaPatchAudit& lastPatchAudit() const noexcept{return patchAudit_;}
    void invalidate() noexcept;
};
// Host-owned policy must independently certify the exact draw and its
// frame-wide coverage. S_OK supplies the requested raster offset.
struct DuniaNativeJitterBinding {
    DuniaJitterDraw* draw{};
    DuniaJitterDraw::UploadRead read{};
    void* user{};
    HRESULT (WINAPI* policy)(void*,const FC4NativeGeometryDraw*,sl::float2*) noexcept{};
    bool allowEquivalentPixelSource{}; // opt-in private host only
    const char* refusal{}; // static binding/policy reason, reset per call
    // Set only by the synchronous private host policy after positive
    // color-only admission; reset at entry and consumed before transport.
    bool readOnlyMotionColor{};
    bool captureCameraPair{}; // private host, exact water pair and preflight only
    bool materialBeforeSeal{}; // one-call authority, set only by host phase policy
    static HRESULT WINAPI apply(void*,const FC4NativeGeometryDraw*,FC4NativeGeometrySubmit,void*) noexcept;
};
}
#endif
