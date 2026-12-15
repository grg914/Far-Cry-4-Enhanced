#pragma once
#include "dunia_constants.hpp"
#include "temporal.hpp"
#include <cstring>
namespace fc4 {
// Only an independently verified convention is accepted. No auto-detection.
enum class MatrixStorage {unknown,rowMajor,columnMajor};
enum class JitterUnits {unknown,pixels,uv,ndc,verifiedRaster}; // last mode ignores raw jitter words, requires independent raster evidence
struct DuniaConvention {
    MatrixStorage storage{};
    JitterUnits jitterUnits{};
    unsigned jitterX{},jitterY{1};
    bool jitterYDown{},jitterSignMatches{},unjitteredMatrix{},verified{};
};
// Comparison against independently supplied camera transforms. Only updates
// matrix and jitter fields on success; other SL constants remain host-owned.
bool convertDuniaTemporal(const DuniaTemporalRaw&,const DuniaConvention&,const CameraTransforms&,
    uint32_t width,uint32_t height,sl::Constants&) noexcept;

// Scene size components are not established by reflection alone.
enum class SceneSizeUnits { unknown, pixels, reciprocalPixels };
enum class ViewZDirection { positive, negative };
struct DuniaFrameEvidence {
    uint32_t frame{}, temporalFrame{}, cameraFrame{}, colorFrame{}, depthFrame{}, motionFrame{};
    uint32_t renderWidth{},renderHeight{},outputWidth{},outputHeight{};
    SceneSizeUnits sceneUnits{}; unsigned sceneX{},sceneY{1};
    MotionUnits motionUnits{MotionUnits::normalized};
    bool sceneVerified{},cameraVerified{},depthVerified{},motionVerified{},sameFrameVerified{};
    bool previousMinusCurrent{},motionYDown{};
    sl::float3 position{},up{},right{},forward{};
    float nearPlane{},farPlane{},verticalFov{},aspect{};
    sl::Boolean depthInverted{sl::Boolean::eInvalid},cameraMotionIncluded{sl::Boolean::eInvalid},
        motionDilated{sl::Boolean::eInvalid},motionJittered{sl::Boolean::eInvalid},reset{sl::Boolean::eInvalid};
    float motionInvalidValue{sl::INVALID_FLOAT};
    // Independent actual raster projection, before removal of temporal jitter.
    // Supported contract: centered finite D3D perspective, explicit view-Z sign,
    // row vectors; jitter shifts clip X/Y in pixel coordinates (+Y down).
    sl::float4x4 rasterProjection{};
    uint32_t rasterProjectionFrame{};
    bool rasterProjectionVerified{};
    bool jitterAppliedVerified{}; // verifiedRaster requires actual scene rasterization evidence
    ViewZDirection viewZ{ViewZDirection::positive};
    bool nativeResolution{}; // explicit DLAA only; checked against active session mode
    // Explicitly marks the private camera-only diagnostic result; it is not
    // evidence of complete object motion and cannot enter strict composition.
    bool cameraOnlyDiagnostic{};
};
// Decode the audited native 928-byte VS b0 layout. Recover previous
// focal scales independently from its combined rotation-projection matrix;
// unchanged depth planes and independent motion-matrix comparison required.
// No promotion of host verification flags.
bool deriveDuniaNativeCamera(const std::array<float,232>&,CameraTransforms&,DuniaFrameEvidence&,DuniaTemporalRaw&) noexcept;
// Decode two observed camera snapshots with the existing audited decoder.
// Output uses the existing row-vector CameraTransforms: current=target,
// previous=rendered (same-frame observation, not the prior simulation frame).
// This is RH reverse-Z math only, not a Latewarp SDK ABI or late-input proof.
// Width/height describe the captured camera viewport, not the display.
// Transactional, with no changes to verification flags or global state.
bool deriveDuniaLatewarpPair(const std::array<float,232>& rendered,const std::array<float,232>& target,
    uint32_t width,uint32_t height,CameraTransforms&) noexcept;
// Private centered viewport route: validate a candidate against the
// actual same-frame native motion matrix. No resource/raster attestation.
bool matchesDuniaCenteredCamera(const std::array<float,232>&,const std::array<float,16>&,uint32_t width,uint32_t height) noexcept;
// Only redundant inverse-projection words may differ; validate both full
// decoders and the same independent motion matrix.
bool equivalentDiagnosticTemporalCamera(const std::array<float,232>&,const std::array<float,232>&,
    const std::array<float,16>&,uint32_t width,uint32_t height) noexcept;
// Combined native route only: resolve an omitted matrix/raster convention
// from the independently captured motion matrix and sealed raster projection.
// Explicit contradictory conventions are rejected; no resource semantics
// or coverage flags are promoted. Output unchanged on rejection.
bool confirmDuniaNativeConvention(const DuniaTemporalRaw&,const CameraTransforms&,
    const DuniaFrameEvidence&,DuniaConvention&) noexcept;
// Describe the prospective output of the combined incoming-motion reconstruction,
// not the raw engine texture. Requires independent object/dense/depth/frame
// evidence and a confirmed camera/raster convention. Does not certify actual
// GPU execution: the executor must reconstruct successfully before evaluation.
// Direction booleans are explicit only when motionVerified was supplied;
// unknown tri-state fields may be filled, contradictions are rejected.
bool completeDuniaReconstructedMotionContract(DuniaFrameEvidence&,const DuniaConvention&,
    bool objectMotionVerified,bool denseValid) noexcept;
// Private opt-in diagnostic only: describes a prospective dense camera
// reprojection output, explicitly marks omitted object motion, and is rejected
// by strict assembly. The executor must still prove GPU reconstruction success.
bool completeDuniaCameraOnlyDiagnosticMotionContract(DuniaFrameEvidence&,const DuniaConvention&,
    bool explicitDiagnosticOptIn,bool cameraReconstructionAvailable) noexcept;
// Compare the current engine's previous unjittered camera against the
// last successfully published camera, not against the current camera.
// A mismatch requires a history reset; matching is not proof of no cut.
bool nativeCameraHistoryMatches(const CameraTransforms& lastPublished,
    const CameraTransforms& current) noexcept;
sl::Boolean nativeDlaaHistoryReset(sl::Boolean requested,bool backendReset,
    bool consecutive,bool cameraMatches) noexcept;
// Build the exact candidate CPU upload for audited column-major VS b0 and
// object-motion PS b0 shared layout. Original source must be unjittered.
// Keeps baseline projection/inverse, previous transforms and all other bytes.
// Optional raster output is decoded from the exact proposed bytes, not
// independently synthesized from the requested offset. Both outputs are
// transactional. Does not attest shader coverage, freshness or GPU use.
bool prepareDuniaRasterJitter(const std::array<float,232>&,uint32_t width,uint32_t height,
    sl::float2 jitter,std::array<float,232>&,sl::float4x4* raster=nullptr) noexcept;
// Offset-only patch for a distinct, reflection-proven compensated material
// PS b0. Requires the already validated original raster camera's viewport
// and native pixel offsets, but never substitutes the material's matrices.
// Does not certify the final raster camera or shader field use.
bool prepareDuniaMaterialPixelOffsets(const std::array<float,232>& rasterSource,
    const std::array<float,232>& pixelSource,uint32_t width,uint32_t height,
    sl::float2 jitter,std::array<float,232>& out) noexcept;
// Compare the entire actual 960-byte CPU upload, including the 32-byte
// allocation tail. Bitwise equality intentionally distinguishes signed
// zero and NaN payloads. No shader or GPU execution proof is implied.
struct DuniaPatchAudit {
    uint64_t epoch{};
    std::array<uint32_t,8> changed{};
    bool allowed{};
};
inline DuniaPatchAudit auditDuniaUploadPatch(const float* original,const float* proposed,
    uint64_t epoch,bool offsetOnly=false) noexcept {
    DuniaPatchAudit result{};
    if(!original||!proposed||!epoch)return result;
    result.epoch=epoch;result.allowed=true;
    for(unsigned i=0;i<240;++i){
        if(!std::memcmp(original+i,proposed+i,sizeof(float)))continue;
        result.changed[i/32]|=uint32_t(1)<<(i%32);
        if(!((i==212||i==213)||(!offsetOnly&&i>=176&&i<184)))result.allowed=false;
    }
    return result;
}
// Pure math memoization only. No upload generation, binding, depth or
// coverage witness is retained. Exact source bytes and signed jitter bits
// are the key; two entries cover alternating projection and PS allocations.
class DuniaRasterJitterCache {
    struct Entry {
        std::array<float,232> source{},patched{};
        uint32_t width{},height{};
        sl::float2 jitter{};
        bool valid{};
    };
    std::array<Entry,2> entries_{};
    unsigned next_{};
public:
    bool prepare(const std::array<float,232>&,uint32_t width,uint32_t height,
        sl::float2,std::array<float,232>&,bool* reused=nullptr) noexcept;
};
// Render-interval witness for original camera fields used by the patch
// and decoder. Other material/padding bytes may differ. Owner-thread only.
struct DuniaProjectionMismatch {
    bool available{},temporalConsumer{};
    uint32_t projection{},inverseProjection{},combined{},previousCombined{},viewport{},origin{},priorOrigin{},view{},inverseView{};
};
// Diagnostic fields only; copy exact IEEE-754 words, never arbitrary CB
// padding or addresses. The reference is the first accepted raster
// witness, not necessarily the main temporal camera.
struct DuniaCameraWordGroup {unsigned offset,count;};
inline constexpr DuniaCameraWordGroup duniaCameraWordGroups[]{
    {88,16},{104,16},{120,16},{140,16},{176,16},{192,16},{208,6},{32,3},{36,3}};
struct DuniaCameraPair {
    uint64_t interval{},candidateUpload{};
    std::array<uint32_t,108> reference{},candidate{};
};
class DuniaProjectionWitness {
    uint64_t interval_{},temporalInterval_{};
    std::array<float,232> original_{},temporal_{};
    bool matchesCurrentRaster(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height) const noexcept;
    bool matchesTemporal(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height) const noexcept;
public:
    // Only independently classified depth/material/read-only color
    // draws may omit the previous-camera join. Current raster is common.
    // Static diagnostic reason, nullptr on acceptance. No raw camera data.
    const char* drawRefusal(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height,bool temporalConsumer) const noexcept;
    // Bit i denotes a differing/nonfinite word at the group's base+i.
    // For diagnostics only, never an admission predicate.
    DuniaProjectionMismatch describeMismatch(uint64_t,const std::array<float,232>&,bool temporalConsumer) const noexcept;
    // Only after an actual same-interval camera refusal. Output unchanged
    // when the requested interval does not match the retained witness.
    bool captureCurrentPair(uint64_t,const std::array<float,232>&,DuniaCameraPair&) const noexcept;
    bool compatibleDraw(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height,bool temporalConsumer) const noexcept;
    void recordDraw(uint64_t,const std::array<float,232>&,bool temporalConsumer) noexcept;
    // Diagnostic camera-only reconstruction checks the actual current
    // raster witness; the native motion matrix still independently validates
    // the previous camera. Do not use this for native object-motion admission.
    bool matchesDiagnosticCamera(uint64_t i,const std::array<float,232>& a,uint32_t w,uint32_t h)const noexcept {
        return matchesCurrentRaster(i,a,w,h);
    }
    // A stationary camera can give the same current-to-previous matrix
    // for different focal lengths/poses. Filter by the actually accepted
    // current raster before the binding tests uniqueness of temporal matches.
    // Retain the complete independent native motion-matrix validation.
    bool matchesDiagnosticTemporalCandidate(uint64_t i,const std::array<float,232>& a,
        const std::array<float,16>& motion,uint32_t w,uint32_t h,unsigned* refusalMask=nullptr)const noexcept {
        const bool raster=matchesDiagnosticCamera(i,a,w,h);
        if(!raster&&!refusalMask)return false;
        const bool temporal=matchesDuniaCenteredCamera(a,motion,w,h);
        if(refusalMask)*refusalMask=(!raster?1u:0u)|(!temporal?2u:0u);
        return raster&&temporal;
    }
    // Prototype candidate only: the accepted temporal draw may have a different
    // previous pose from the first raster observer. Retain independent matrix,
    // current raster and native shift checks; leave output unchanged on refusal.
    bool readDiagnosticTemporalWitness(uint64_t,const std::array<float,232>& observer,
        const std::array<float,16>& motion,uint32_t w,uint32_t h,
        std::array<float,232>& out) const noexcept;
    bool matchesPublicationCamera(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height) const noexcept;
    bool matches(uint64_t,const std::array<float,232>&) const noexcept;
    // Frame-wide raster join only: redundant inverse projection may
    // differ if independently decoded against the exact same projection.
    // The distinct motion PS contract still uses strict matches().
    bool matchesRasterCamera(uint64_t,const std::array<float,232>&,
        uint32_t width,uint32_t height) const noexcept;
    bool compatibleRasterCamera(uint64_t i,const std::array<float,232>& a,
        uint32_t w,uint32_t h) const noexcept {
        return i&&(i>interval_||matchesRasterCamera(i,a,w,h));
    }
    bool compatible(uint64_t i,const std::array<float,232>& a) const noexcept {
        return i&&(i>interval_||matches(i,a));
    }
    void record(uint64_t i,const std::array<float,232>& a) noexcept {
        if(i>interval_){original_=a;interval_=i;}
    }
};
// Explicit per-frame radiometric evidence. A pre-exposed scene has already
// been multiplied by preExposure by the engine before SDK evaluation.
// No inference from FP16, bloom, luminance masks or display exposure.
struct NativeSceneExposure {
    uint32_t frame{};
    float preExposure{};
    bool linearPreExposedVerified{};
};
// Legacy unscaled linear scene or explicitly attested pre-exposed linear
// scene, not both. Output is unchanged on invalid/missing evidence.
bool resolveNativeSceneExposure(bool linearNonPreExposedScene,const NativeSceneExposure&,
    uint32_t frame,float& preExposure) noexcept;
// Private archived-route experiment ONLY. These bits are hypotheses,
// not observed evidence, and must never change release availability.
enum NativeTrialAssumption : uint32_t {
    trialLinearUnscaledScene=1u<<0, trialDenseObjectMotion=1u<<1,
    trialCompleteGeometryAndDepth=1u<<2, trialSameFrameResources=1u<<3,
    trialComposeAndAuxiliarySemantics=1u<<4, trialSceneContinuity=1u<<5
};
inline constexpr uint32_t archivedNativeTrialMask=trialLinearUnscaledScene|trialDenseObjectMotion|
    trialCompleteGeometryAndDepth|trialSameFrameResources|trialComposeAndAuxiliarySemantics|trialSceneContinuity;
inline constexpr bool acceptsArchivedNativeTrial(uint32_t mask) noexcept {
    return mask==archivedNativeTrialMask;
}
enum class TemporalAssembly { ready, missingEvidence, frameMismatch, geometryMismatch, invalidCamera, invalidMotionDepth, invalidTemporal };
// Transactional, explicit perspective/2D-motion path. No inferred conventions,
// GPU work, resource binding or activation. Out is unchanged on every rejection.
TemporalAssembly assembleDuniaFrameConstants(const DuniaTemporalRaw&,const DuniaConvention&,const CameraTransforms&,
    const DuniaFrameEvidence&,sl::Constants&,bool allowCameraOnlyDiagnostic=false) noexcept;
}
