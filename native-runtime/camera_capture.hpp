#pragma once
#include "native_hooks.hpp"
#include "shader_reflection_scope.hpp"
#include "paged_shader_rows.hpp"
#include "fc4_camera_fields.hpp"
#include "position_dependencies.hpp"
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <mutex>
#include <memory>
#include <string>
#include <string_view>
#include <atomic>
#include "../third_party/fc5-dlss/upload_snapshot.h"
namespace fc4native {
struct CameraLayout {
    UINT slot{},offset{},storage{},bytes{};
    UINT extraOffset[3]{},extraStorage[3]{};
    UINT layoutKind{},usedMask{},fullUsedMask{},fullPresentMask{};
    bool fullLayout{},motionVaryingCandidate{};
    PositionDependencies positionDependencies{};
};
// Exact additional-row exceptions shared by the VS registry and offline
// inventory. This is not a generic projection or runtime draw proof.
inline bool exactVertexCameraRows(std::string_view digest,std::uint64_t rows) noexcept {
    constexpr auto rot=std::uint64_t(15)<<44;
    constexpr auto water=rot|(std::uint64_t(1)<<3)|(std::uint64_t(1)<<8);
    constexpr auto grass=rot|(std::uint64_t(1)<<8)|(std::uint64_t(1)<<39);
    return (rows==water&&digest=="131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c")||
        (rows==grass&&(digest=="3f49c39d252c2ce56947d3644c59bb2f38905466753c51776deec07ba0902c3a"||
                       digest=="e843e8366e02bd75610eeacee9ef1f136ba272e52b4aaea71e4ccbe8347c1889"));
}
bool reflectCameraProjection(const void*,SIZE_T,CameraLayout&,ShaderReflectionScope* shared=nullptr) noexcept;
// Strict GS candidate only. No runtime binding/VS-GS pairing proof,
// no motion varying attestation and no permission to modify a draw.
bool reflectGeometryCameraProjection(const void*,SIZE_T,CameraLayout&,ShaderReflectionScope* shared=nullptr) noexcept;
// Offline candidate only: triangle domain location, statically indexed
// control points and ordinary patch constants; no draw admission or substitution.
bool reflectDomainCameraProjection(const void*,SIZE_T,CameraLayout&,ShaderReflectionScope* shared=nullptr) noexcept;
// Creation-time registry for standard GS/DS objects, never dynamic
// linkage or stream-output GS. Each stage has its own bounded table and
// retained exact COM identity. A source is a CPU-upload candidate only,
// not proof of upstream linkage, freshness or draw admission.
template<class Shader> class RasterCameraRegistry {
    using Digest=std::array<char,65>;
    struct Entry {Microsoft::WRL::ComPtr<Shader> shader;CameraLayout layout;Digest digest;};
    static constexpr size_t capacity=2048;
    std::mutex mutex_;
    PagedShaderRows<Entry,capacity> entries_;
    static std::uintptr_t keyOf(const Entry& e) noexcept {
        return reinterpret_cast<std::uintptr_t>(e.shader.Get());
    }
public:
    bool registerShader(Shader*,const void*,SIZE_T,const Digest&,ShaderReflectionScope* shared=nullptr) noexcept;
    bool lookup(Shader*,CameraLayout&,Digest&) noexcept;
    Microsoft::WRL::ComPtr<ID3D11Buffer> boundSource(ID3D11DeviceContext*,Digest&,Microsoft::WRL::ComPtr<Shader>* exactShader=nullptr) noexcept;
    void reset() noexcept;
};
using GeometryCameraRegistry=RasterCameraRegistry<ID3D11GeometryShader>;
using DomainCameraRegistry=RasterCameraRegistry<ID3D11DomainShader>;
// Classification reason is independent of the caller's eventual admission.
enum class GeometryRefusal {none, missingShader, unregistered, layout, dependencyAnalysis, missingProjectionRows, additionalRows};
// Registry is populated at shader creation; capture methods are owner-thread only.
class CameraCapture {
    using Digest=std::array<char,65>;
    struct Entry {Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;CameraLayout layout;Digest digest;};
    struct Sample {
        FC4CameraSample row{};
        PositionDependencies positionDependencies{};
        std::array<unsigned char,928> uploadBytes{};
        UINT uploadComparison{}; // 0 absent, 1 candidate, 2 equal, 3 different
        Microsoft::WRL::ComPtr<ID3D11Buffer> staging;
        Microsoft::WRL::ComPtr<ID3D11Query> event;
        Microsoft::WRL::ComPtr<IUnknown> target,depthTarget; // only until Present/pause
    };
    std::mutex mutex_;
    // Diagnostic comparison only. Keep a bounded set of exact reflected CBs.
    struct UploadWatch {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        FC5::UploadSnapshot<928> snapshot;
        UINT bytes{};
    };
    std::mutex uploadMutex_;
    std::array<UploadWatch,4> uploadWatches_{};
    std::atomic<bool> watchingUploads_{false};
    bool compareUploads_{};
    UINT uploadMaps_{},uploadCopies_{},uploadPublished_{},uploadRejected_{};
    void watchUpload(ID3D11Buffer*,const D3D11_BUFFER_DESC&,UINT first,Sample&) noexcept;
    void clearUploads() noexcept;
    // Archived static audit inspected 4274 VS identities (2557 current
    // camera layout candidates). Keep bounded headroom without placing
    // a multi-megabyte registry on a test or worker stack.
    static constexpr size_t registryCapacity=8192;
    PagedShaderRows<Entry,registryCapacity> registry_;
    static std::uintptr_t keyOf(const Entry& e) noexcept {
        return reinterpret_cast<std::uintptr_t>(e.shader.Get());
    }
    const Entry* findLocked(ID3D11VertexShader*) const noexcept;
    std::array<Sample,8> samples_{};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    UINT count_{},inspected_{},interval_{},inInterval_{},sampleStride_{1},nextSampleInterval_{1};
    UINT registered_{},registryDropped_{},matched_{},viewportRejected_{},bufferRejected_{};
    UINT expectedWidth_{},expectedHeight_{},depthRejected_{};
    UINT nativeViewportNoMatch_{},nativeViewportMixed_{},nativeViewportDuplicate_{};
    bool armed_{},everArmed_{},nativeExtent_{};
public:
    void registerShader(ID3D11VertexShader*,CameraLayout,const Digest&) noexcept;
    bool matchesLiveCamera(ID3D11DeviceContext*) noexcept;
    // 1 exact archived shader, 2 position-only candidate, 3 also checks
    // previous-motion varying and other outputs; 0 refused.
    // Does not attest affine raster math or complete shader field use.
    unsigned geometryCandidate(ID3D11DeviceContext*,char (&sha)[65]) noexcept;
    unsigned geometryCandidateForShader(ID3D11VertexShader*,char (&sha)[65],bool* stableVaryings=nullptr,GeometryRefusal* refusal=nullptr) noexcept;
    HRESULT arm(UINT expectedWidth=0,UINT expectedHeight=0,bool nativeExtent=false,UINT sampleStride=1,bool compareUploads=false) noexcept;
    // Map/Unmap callbacks must bracket the original API calls; non-owner
    // access invalidates a matching watch. Nothing uses this data for rendering.
    void uploadMap(ID3D11Resource*,UINT,D3D11_MAP,const D3D11_MAPPED_SUBRESOURCE*,bool owner) noexcept;
    void uploadBeforeUnmap(ID3D11Resource*,UINT,bool owner) noexcept;
    void uploadAfterUnmap(ID3D11Resource*,UINT,bool owner) noexcept;
    void observe(ID3D11DeviceContext*,UINT64) noexcept;
    void present() noexcept;
    void invalidateLinks() noexcept;
    void poll() noexcept;
    void pause() noexcept;
    void linkScene(IUnknown*,UINT64) noexcept;
    void linkDepth(IUnknown*,UINT64) noexcept;
    bool hasTargets() const noexcept;
    UINT count() const noexcept{return count_;}
    bool read(UINT,FC4CameraSample&) const noexcept;
    HRESULT write(const wchar_t*) noexcept;
    std::string diagnosticStats(); // owner thread; registry lock protects creation counts
    void reset() noexcept;
};
}
