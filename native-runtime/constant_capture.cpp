#include "constant_capture.hpp"
#include "checked_read_map.hpp"
#include "constant_layout_policy.hpp"
#include <cstring>
using Microsoft::WRL::ComPtr;
namespace fc4native {
HRESULT ConstantCapture::arm(ID3D11DeviceContext* c) noexcept {
    if(state_!=CaptureState::idle||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=112;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;auto hr=d->CreateBuffer(&desc,nullptr,staging.GetAddressOf());if(FAILED(hr))return hr;
    desc.ByteWidth=128;ComPtr<ID3D11Buffer> padded;
    hr=d->CreateBuffer(&desc,nullptr,padded.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> event;
    hr=d->CreateQuery(&q,event.GetAddressOf());if(FAILED(hr))return hr;
    staging_=staging;paddedStaging_=padded;event_=event;context_=c;owner_=GetCurrentThreadId();state_=CaptureState::armed;return S_OK;
}
bool ConstantCapture::submit(ID3D11Buffer* source,const char* sha,UINT first,UINT count) noexcept {
    if(state_!=CaptureState::armed||GetCurrentThreadId()!=owner_||!source||!sha||std::strlen(sha)!=64||first!=0||count<7)return false;
    D3D11_BUFFER_DESC d{};source->GetDesc(&d);
    if(!supportedConstantAllocation(d.ByteWidth,sha)||!(d.BindFlags&D3D11_BIND_CONSTANT_BUFFER))return false;
    ComPtr<ID3D11Device> a,b;context_->GetDevice(a.GetAddressOf());source->GetDevice(b.GetAddressOf());if(a.Get()!=b.Get())return false;
    // An event query completing does not prove a predicated copy executed.
    // Leave the capture armed and the game's predicate unchanged.
    ComPtr<ID3D11Predicate> predicate;BOOL value=FALSE;
    context_->GetPredication(predicate.GetAddressOf(),&value);
    if(predicate)return false;
    padded_=d.ByteWidth==128;
    std::memcpy(digest_.data(),sha,65);
    context_->CopyResource(padded_?paddedStaging_.Get():staging_.Get(),source);context_->End(event_.Get());state_=CaptureState::pending;return true;
}
CaptureState ConstantCapture::poll() noexcept {
    if(GetCurrentThreadId()!=owner_||state_!=CaptureState::pending)return state_;
    BOOL complete=FALSE;
    auto hr=context_->GetData(event_.Get(),&complete,sizeof(complete),D3D11_ASYNC_GETDATA_DONOTFLUSH);
    if(hr==S_FALSE||(hr==S_OK&&!complete))return state_;
    if(FAILED(hr)){state_=CaptureState::failed;return state_;}
    D3D11_MAPPED_SUBRESOURCE map{};
    auto* staging=padded_?paddedStaging_.Get():staging_.Get();
    hr=checkedReadMap(context_.Get(),staging,map);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return state_;
    if(FAILED(hr)){state_=CaptureState::failed;return state_;}
    std::memcpy(bytes_.data(),map.pData,bytes_.size());context_->Unmap(staging,0);
    state_=CaptureState::ready;return state_;
}
bool ConstantCapture::read(unsigned char (&bytes)[112],char (&sha)[65]) const noexcept {
    if(GetCurrentThreadId()!=owner_||state_!=CaptureState::ready)return false;
    std::memcpy(bytes,bytes_.data(),112);std::memcpy(sha,digest_.data(),65);return true;
}
void ConstantCapture::reset() noexcept {
    staging_.Reset();paddedStaging_.Reset();padded_=false;event_.Reset();context_.Reset();bytes_={};digest_={};owner_=0;state_=CaptureState::idle;
}
}
