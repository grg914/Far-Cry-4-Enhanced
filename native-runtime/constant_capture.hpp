#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
namespace fc4native {
enum class CaptureState:UINT {idle,armed,pending,ready,failed};
// One opt-in capture. No allocation at the draw; no wait or flush on poll.
class ConstantCapture {
    Microsoft::WRL::ComPtr<ID3D11Buffer> staging_,paddedStaging_;
    bool padded_{};
    Microsoft::WRL::ComPtr<ID3D11Query> event_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    CaptureState state_{CaptureState::idle};
    std::array<unsigned char,112> bytes_{};
    std::array<char,65> digest_{};
    DWORD owner_{};
public:
    HRESULT arm(ID3D11DeviceContext*) noexcept;
    bool submit(ID3D11Buffer*,const char* sha,UINT firstConstant,UINT count) noexcept;
    CaptureState poll() noexcept;
    bool read(unsigned char (&bytes)[112],char (&sha)[65]) const noexcept;
    void reset() noexcept;
    CaptureState state() const noexcept{return state_;}
};
}
