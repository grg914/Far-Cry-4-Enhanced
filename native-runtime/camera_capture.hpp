#pragma once
#include "native_hooks.hpp"
#include "fc4_camera_fields.hpp"
#include "position_dependencies.hpp"
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <mutex>
#include <string>
namespace fc4native {
struct CameraLayout {
    UINT slot{},offset{},storage{},bytes{};
    UINT extraOffset[3]{},extraStorage[3]{};
    UINT layoutKind{},usedMask{},fullUsedMask{},fullPresentMask{};
    bool fullLayout{};
    PositionDependencies positionDependencies{};
};
bool reflectCameraProjection(const void*,SIZE_T,CameraLayout&) noexcept;
// Registry is populated at shader creation; capture methods are owner-thread only.
class CameraCapture {
    using Digest=std::array<char,65>;
    struct Entry {Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;CameraLayout layout;Digest digest;};
    struct Sample {
        FC4CameraSample row{};
        PositionDependencies positionDependencies{};
        Microsoft::WRL::ComPtr<ID3D11Buffer> staging;
        Microsoft::WRL::ComPtr<ID3D11Query> event;
        Microsoft::WRL::ComPtr<IUnknown> target,depthTarget; // only until Present/pause
    };
    std::mutex mutex_;
    std::array<Entry,1024> registry_{};
    std::array<Sample,8> samples_{};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    UINT count_{},inspected_{},interval_{},inInterval_{},sampleStride_{1},nextSampleInterval_{1};
    UINT registered_{},registryDropped_{},matched_{},viewportRejected_{},bufferRejected_{};
    UINT expectedWidth_{},expectedHeight_{},depthRejected_{};
    UINT nativeViewportNoMatch_{},nativeViewportMixed_{},nativeViewportDuplicate_{};
    bool armed_{},everArmed_{},nativeExtent_{};
public:
    void registerShader(ID3D11VertexShader*,CameraLayout,const Digest&) noexcept;
    HRESULT arm(UINT expectedWidth=0,UINT expectedHeight=0,bool nativeExtent=false,UINT sampleStride=1) noexcept;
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
