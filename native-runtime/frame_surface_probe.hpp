#pragma once
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <string>
#include <string_view>
#include "native_hooks.hpp"
namespace fc4native {
// One diagnostic frame only. Never evaluates DLSS or modifies game resources.
// Retain non-backbuffer identities only until Present/route completion.
class FrameSurfaceProbe {
    using Texture=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    struct Surface {Texture texture;Identity identity;};
    Surface depthIn_,depth_,motion_,corrected_,color_;
    // Production route matching shares the audited descriptor/identity checks
    // with the diagnostic, but does not allocate staging/readback resources.
    FC4NativeDlaaCallbacks live_{};
    FC4NativeDlaaMatrixSink liveMatrix_{};
    FC4NativeDlaaCameraSink liveCamera_{};
    using LiveUploadRead=HRESULT (WINAPI*)(ID3D11DeviceContext*,ID3D11Buffer*,float*,UINT,UINT64*) noexcept;
    LiveUploadRead liveUploadRead_{},liveMotionRead_{};
    std::array<float,16> liveMotionWords_{};
    std::array<float,232> liveCameraWords_{};
    // Private viewport trial only: keep a bounded set of distinct camera
    // decoder inputs with the same depth and agreeing native shifts.
    std::array<std::array<float,232>,7> liveCameraAlternatives_{};
    unsigned liveCameraAlternativeCount_{};
    bool liveTemporalCameraSelection_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> liveCameraStaging_;
    Identity liveCameraDepth_;
    UINT liveCameraBytes_{},liveCameraFirst_{},liveCameraInspections_{};
    UINT64 liveCameraOrdinal_{};
    // Mirror serials are globally unique per attachment, never per buffer.
    // Remember completed numerical inspections on the retained depth.
    // A malformed generation is ignored, never promoted to a witness.
    std::array<UINT64,64> liveCameraInspectedEpochs_{};
    unsigned liveCameraEpochCursor_{};
    bool inspectedCameraEpoch(UINT64 epoch)const noexcept {
        if(!epoch)return false;
        for(auto seen:liveCameraInspectedEpochs_)if(seen==epoch)return true;
        return false;
    }
    void rememberCameraEpoch(UINT64 epoch) noexcept {
        liveCameraInspectedEpochs_[liveCameraEpochCursor_++%liveCameraInspectedEpochs_.size()]=epoch;
    }
    void clearCameraEpochs() noexcept {liveCameraInspectedEpochs_={};liveCameraEpochCursor_=0;}
    bool liveCameraAllocationAttempted_{},liveCameraConflict_{};
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> liveDepthView_;
    // Prototype-only late depth copy; never write the native conversion UAV.
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> liveRawDepthView_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> lateDepthShader_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> lateDepthUav_;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> lateDepthState_;
    UINT64 lateDepthOrdinal_{};
    bool lateDepthRefreshed_{};
    HRESULT prepareLateDepthCopy(ID3D11DeviceContext*,UINT,UINT) noexcept;
    bool livePending_{},liveAttempted_{},liveIncoming_{},livePublishedAwaiting_{},liveEvaluated_{},liveConfirmedHistory_{};
    bool livePrivateComposition_{},livePrivateColorRead_{},livePrivateInputOnly_{};
    UINT64 livePrivateColorInterval_{};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ID3D11Query> event_;
    std::array<Texture,4> staging_{};
    // Exclusive full-surface diagnostics: legacy depth/motion or native
    // incoming/corrected motion. Never export raw full images.
    std::array<Texture,2> denseStaging_{};
    struct DenseStats {
        UINT64 pixels{},depthNonfinite{},depthOutOfRange{},depthZero{},
            motionNonfinite{},motionZero{},motionHalfMax{};
    } denseStats_{};
    struct NativePairStats {
        UINT64 pixels{},inputNonfinite{},inputZero{},inputNonzero{},
            nonzeroEqual{},nonzeroDifferent{},nonzeroOutputNonfinite{};
        UINT peakAbsHalfX{},peakAbsHalfY{};
    } nativePairStats_{};
    UINT nativePairState_{}; // 1 armed, 2 pending, 3 ready, 4 unavailable
    void pollNativePair() noexcept;
    bool trackWrites_{},nativeSplit_{};
    Microsoft::WRL::ComPtr<ID3D11Query> colorEvent_;
    UINT colorState_{},colorAttempts_{},expired_{},depthAccepted_{},motionAccepted_{},copyAccepted_{};
    UINT64 colorOrdinal_{};
    // Observed lifecycle intervals, not GPU frame tokens. Only external
    // boundaries advance the counter; internal route cleanup never does.
    UINT64 interval_{1},pairInterval_{},colorInterval_{};
    void clearRoute() noexcept;
    void cancelLiveHistory() noexcept;
    void retireExhaustedCapture() noexcept;
    // Exact bloom shader, two raw 16-byte windows at audited b0 offsets.
    // No assumption about their interpretation as SDK exposure.
    Microsoft::WRL::ComPtr<ID3D11Buffer> luminanceStaging_;
    bool luminanceAllocationAttempted_{};
    UINT luminanceState_{},luminanceAttempts_{},luminanceSize_{};
    UINT64 provisionalLuminanceOrdinal_{},luminanceOrdinal_{};
    std::array<unsigned char,32> luminanceWindows_{};
    void observeLuminance(UINT64) noexcept;
    void pollLuminance() noexcept;
    Identity geometryMotion_;
    UINT64 geometryOrdinal_{},matchedGeometryOrdinal_{};
    unsigned geometryShader_{},matchedGeometryShader_{},geometryInspections_{};
    bool geometryMatched_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> geometryConstantsStaging_;
    bool geometryConstantsCopied_{},matchedGeometryConstants_{};
    // Descriptor of the exact provisional/matched geometry draw, not a
    // later shader binding. 0 absent, 1 copied, 2 no buffer, 3 allocation
    // unsupported, 4 range invalid, 5 staging unavailable, 6 budget.
    struct GeometryBinding {UINT result{},bytes{},first{},count{};};
    GeometryBinding geometryBinding_{},matchedGeometryBinding_{};
    // Matched geometry submission only. Sampler slots and SRV slots are
    // independent namespaces; no inferred sampling association.
    struct GeometrySampling {
        std::array<std::array<UINT,8>,16> samplers{};
        std::array<std::array<UINT,6>,16> textures{};
        UINT samplerMask{},textureMask{};
    } geometrySampling_{},matchedGeometrySampling_{};
    void captureGeometrySampling() noexcept;
    UINT geometryStagingBytes_{};
    bool geometryAllocationAttempted_{};
    UINT geometryConstantCopies_{},geometryConstantState_{},geometryConstantAttempts_{},geometryIntervalAttempts_{};
    std::array<unsigned char,24> geometryConstantBytes_{};
    // Native split: stage the exact matrix draw before execution, then
    // publish it only if the adjacent copy closes the accepted route.
    std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>,2> matrixStaging_{};
    UINT pendingMatrixBytes_{},matrixBytes_{},matrixState_{};
    std::array<unsigned char,64> matrixWords_{};
    UINT copyMotionMatrix() noexcept;
    void pollMotionMatrix() noexcept;
    bool copyGeometryConstants() noexcept;
    void pollGeometryConstants() noexcept;
    void copySamples(unsigned,ID3D11Texture2D*) noexcept;
    void pollColor() noexcept;
    void observeColor(std::string_view,UINT64) noexcept;
    struct WriteLeads {
        UINT draws{},dispatches{},depth{},motion{},color{},expectedCopy{};
        bool truncated{};
    } writes_{};
    UINT denseState_{}; // 0 disabled, 1 armed, 2 pending, 3 ready, 4 failed/unsupported
    void pollDense() noexcept;
    std::array<std::array<unsigned char,72>,4> pixels_{};
    std::array<UINT64,5> route_{};
    UINT width_{},height_{},state_{},step_{},owner_{};
    // Live route only. Render inputs and camera remain width_/height_.
    UINT outputWidth_{},outputHeight_{};
    static constexpr UINT depthAttemptBudget=8;
    UINT attempts_{},rejections_{};
    Surface resource(ID3D11View*,DXGI_FORMAT,bool publication=false)const noexcept;
    Surface srv(bool compute,UINT slot,DXGI_FORMAT)const noexcept;
    Surface rtv(UINT slot,DXGI_FORMAT,bool publication=false)const noexcept;
    bool unpredicated()const noexcept;
    void submit(UINT64) noexcept;
    void reject() noexcept {++rejections_;step_=0;clearRoute();}
public:
    static constexpr std::string_view depthShader="9de8d342dd2c3f07d6c9d8cf8c2437f74b238374334d54bc372c8c0d7335787b";
    static constexpr std::string_view motionShader="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7";
    static constexpr std::string_view copyShader="1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d";
    static constexpr std::string_view anchorShader="e93204fe42471468c0f79dab72bf261e73881077fc5675d873de7d881e53572d";
    static constexpr std::string_view bloomShader="127568d4e06916810b5e9825433de072a5143abc34afad2282910948414889e7";
    static constexpr std::string_view composeShader="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5";
    HRESULT arm(ID3D11DeviceContext*,UINT,UINT,bool dense=false,bool nativeSplit=false) noexcept;
    bool nativeSplitEnabled()const noexcept{return nativeSplit_;}
    bool nativeMatrixAt(UINT64 ordinal)const noexcept{return nativeSplit_&&ordinal&&route_[1]==ordinal;}
    std::string matrixJson() const;
    HRESULT armLive(ID3D11DeviceContext*,UINT,UINT,const FC4NativeDlaaCallbacks&,FC4NativeDlaaMatrixSink=nullptr,FC4NativeDlaaCameraSink=nullptr,bool incomingMotion=false,LiveUploadRead uploadRead=nullptr,LiveUploadRead motionRead=nullptr,bool temporalCameraSelection=false,UINT outputWidth=0,UINT outputHeight=0,bool privateComposition=false,bool privateInputOnly=false,bool prototypeLateDepth=false) noexcept;
    // Optional explicit output extent is a controlled-host contract only;
    // existing callers omit it and retain native-resolution behavior.
    bool wantsLiveCamera()const noexcept{return liveCamera_&&!liveCameraConflict_&&!liveCameraOrdinal_&&!step_&&!liveAttempted_&&liveCameraInspections_<16384;}
    // Opt-in CPU comparison used by the private combined routes.
    bool wantsLiveCameraComparison()const noexcept {
        return liveCamera_&&liveUploadRead_&&!step_&&!liveAttempted_&&!liveCameraConflict_;
    }
    void observeLiveCamera(ID3D11DeviceContext*,bool exactShader,UINT64 ordinal,bool viewportZeroVerified=false,ID3D11GeometryShader* expectedGeometry=nullptr,bool compare=false,
                           ID3D11DomainShader* expectedDomain=nullptr,ID3D11HullShader* expectedHull=nullptr,
                           D3D11_PRIMITIVE_TOPOLOGY expectedTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED) noexcept;
    // Called after the synchronous projection draw restored its original
    // bindings, or after a successful nonmutating validate-only callback.
    // Class selects the exact raster camera stage, never a
    // depth-only or color-only material as the motion-camera witness.
    void observeProjectionCamera(const FC4NativeGeometryDraw& info,bool compare=false) noexcept {
        if(info.depthOnlyVerified||!info.context||!info.source||!info.vertex||!info.pixel)return;
        switch(info.vertexClass){
        case 1:case 2:case 3:
            observeLiveCamera(info.context,true,info.ordinal,info.viewportZeroVerified==TRUE,nullptr,compare);
            break;
        case 5:
            if(info.geometry&&info.viewportZeroVerified==TRUE)
                observeLiveCamera(info.context,true,info.ordinal,true,info.geometry,compare);
            break;
        case 10:
            if(!info.geometry&&info.projectionDomain&&info.projectionHull&&info.viewportZeroVerified==TRUE)
                observeLiveCamera(info.context,true,info.ordinal,true,nullptr,compare,info.projectionDomain,info.projectionHull);
            break;
        case 14:
            if(info.geometry&&info.projectionHull&&info.projectionDomain&&info.viewportZeroVerified==TRUE){
                Microsoft::WRL::ComPtr<ID3D11Buffer> source;
                info.context->GSGetConstantBuffers(0,1,source.GetAddressOf());
                if(source.Get()==info.source)
                    observeLiveCamera(info.context,true,info.ordinal,true,info.geometry,compare,
                        info.projectionDomain,info.projectionHull,info.projectionTopology);
            }
            break;
        default:break;
        }
    }
    // The candidate returned by nativeDepthCandidate already owns the
    // canonical IUnknown of the validated source. Do not query CS state again.
    bool matchesLiveCameraDepthIdentity(IUnknown* id,UINT64 before) const noexcept {
        return liveEnabled()&&!liveCameraConflict_&&id&&liveCameraOrdinal_&&liveCameraOrdinal_<before&&id==liveCameraDepth_.Get();
    }
    bool matchesLiveCameraDepth(ID3D11Resource* r,UINT64 before) const noexcept {
        Identity id;
        return r&&SUCCEEDED(r->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))&&matchesLiveCameraDepthIdentity(id.Get(),before);
    }
    bool liveEnabled()const noexcept{return live_.capture!=nullptr;}
    UINT liveStage()const noexcept{return liveEnabled()?step_:0;} // owner-only trial milestone
    bool completedNativePublication()const noexcept {
        return liveEnabled()&&!livePrivateComposition_&&livePublishedAwaiting_&&!livePending_&&!step_;
    }
    UINT64 liveInterval()const noexcept{return liveEnabled()?interval_:0;} // same owner as liveStage
    // Read-only eligibility to retain isolated inputs; same bound as liveDraw.
    bool canAwaitLiveCompose(UINT64 ordinal)const noexcept {
        return liveStage()==3&&livePending_&&ordinal>route_[2]&&ordinal-route_[2]<=10000;
    }
    // A late raster writer can dirty only the exact raw depth that supplied
    // the isolated stage-3 input. No GPU work or new raster admission here.
    bool notePrototypeLateDepth(ID3D11DeviceContext*,ID3D11DepthStencilView*,UINT64 ordinal) noexcept;
    bool prototypeLateDepthWriter(UINT64 ordinal)const noexcept {
        return liveStage()==3&&lateDepthOrdinal_&&lateDepthOrdinal_==ordinal;
    }
    bool prototypeLateDepthDirty()const noexcept{return lateDepthOrdinal_&&!lateDepthRefreshed_;}
    HRESULT refreshPrototypeLateDepth(ID3D11DeviceContext*,UINT64 ordinal) noexcept;
    // Only the pending incoming-motion route, never the corrected output.
    bool matchesLiveIncomingMotion(IUnknown* identity) const noexcept {
        return liveEnabled()&&liveIncoming_&&livePending_&&step_==3&&identity&&motion_.identity.Get()==identity;
    }
    // Scalar-only attribution, no resource references or camera words.
    enum class LiveComposeRefusal : unsigned {
        none, route, ordinal, drawState, surfaces, attachments, cameraWitness,
        matrix, cameraCallback, noMatchingCamera, staging, inputOnly, restoration
    };
    struct LiveComposeDetails {
        LiveComposeRefusal reason=LiveComposeRefusal::none;
        unsigned guardMask{},candidateCount{},accepted{},refused{};
        HRESULT matrixResult=E_PENDING,cameraResult=E_PENDING;
        bool callbackReached{};
        unsigned restorationMask{};
    };
    // True only if callback submitted the exact original compose draw.
    // Optional status retains the callback HRESULT, or E_UNEXPECTED if never reached.
    bool liveDraw(ID3D11DeviceContext*,std::string_view,UINT64,UINT vertices,UINT start,HRESULT* composeStatus=nullptr,
                  LiveComposeDetails* details=nullptr) noexcept;
    // Private combined host only: a completed compose may still lose its
    // selected Present. Consume its acknowledgement at most once.
    void confirmLivePublication(bool presented) noexcept;
    // Terminal prototype abort with no issued compose: invalidate even a
    // previously confirmed history if this interval had no pending input.
    void discardLiveHistory() noexcept;
    // Opaque GPU work: cancel pending and unpublished inputs, and block
    // further acquisitions until the next actual boundary on the owner.
    void invalidateLiveInterval() noexcept;
    // Only an in-flight acquisition is retired here. Completed publication
    // remains subject to the separate final Present/history proof.
    void validatePendingGeometry(bool valid) noexcept {
        if(!valid&&liveStage())invalidateLiveInterval();
    }
    HRESULT readPrivateColor(ID3D11ShaderResourceView**) noexcept;
    bool takeLiveEvaluationOnly() noexcept {const bool evaluated=liveEvaluated_;liveEvaluated_=false;return evaluated;}
    bool wantsDepth()const noexcept{return state_==1&&attempts_<depthAttemptBudget&&!liveAttempted_;}
    bool wantsPixel()const noexcept{return (state_==1&&step_!=0)||(nativeSplit_&&colorState_==1&&colorAttempts_<8);}
    bool wantsWrites()const noexcept{return trackWrites_&&wantsPixel();}
    // Before selected direct nonempty Draw/Dispatch, before pixel()/depth().
    // RTV 0..7 and CS UAV 0..7 only, conservative bound-output leads.
    void observeWrites(ID3D11DeviceContext*,UINT64,bool compute) noexcept;
    // Opaque writes between native depth/motion/copy submissions break
    // the identity join even though they do not advance draw ordinals.
    void opaqueLiveWrite(ID3D11Resource*) noexcept;
    bool watchesLiveRasterWrites() const noexcept {
        return liveEnabled()&&(step_==1||step_==2);
    }
    // A possible RTV write is opaque except the exact adjacent native copy
    // destination; pixel() still has to validate the actual copy contract.
    void observeLiveRasterWrite(ID3D11Resource*,UINT slot,UINT64 ordinal,std::string_view directCopyShader={}) noexcept;
    bool wantsGeometry()const noexcept{return nativeSplit_&&state_==1&&geometryInspections_<4096;}
    void observeGeometry(ID3D11DeviceContext*,std::string_view,UINT64) noexcept;
    // Private prior-frame discovery only: actual typed native surfaces,
    // no camera capture, GPU work, route advancement or SDK invocation.
    Microsoft::WRL::ComPtr<IUnknown> nativeDepthCandidate(ID3D11DeviceContext*,UINT,UINT,UINT) const noexcept;
    Microsoft::WRL::ComPtr<IUnknown> nativeMotionDepthCandidate(ID3D11DeviceContext*) const noexcept;
    void depth(ID3D11DeviceContext*,std::string_view,UINT64,UINT,UINT,UINT) noexcept;
    void pixel(ID3D11DeviceContext*,std::string_view,UINT64) noexcept;
    void boundary() noexcept;
    void poll() noexcept;
    std::string json()const;
};
}
