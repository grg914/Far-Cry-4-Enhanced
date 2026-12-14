#pragma once
#include "latewarp_camera_policy.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
namespace fc4direct {
// A bounded, asynchronous diagnostic witness. It never maps game buffers,
// waits for the GPU, predicts a camera, or supplies matrices to NGX.
class LatewarpCameraCapture final {
    using Buffer=ID3D11Buffer;
    using Ptr=Microsoft::WRL::ComPtr<Buffer>;
public:
    bool pending() const noexcept{return pending_;}
    bool observing() const noexcept{return bool(source_);}
    void invalidate() noexcept {
        source_.Reset();owner_.Reset();staging_[0].Reset();staging_[1].Reset();
        pending_=ambiguous_=false;read_[0]=read_[1]=false;updatesAfterDraw_=0;
    }
    bool begin(ID3D11DeviceContext* c,Buffer* source,std::uint64_t frame,unsigned w,unsigned h) noexcept {
        if(pending_||ambiguous_||!c||!source||!w||!h||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        if(source_){
            if(source_.Get()==source&&frame_==frame&&owner_.Get()==c){updatesAfterDraw_=0;return true;}
            source_.Reset();ambiguous_=true;return false;
        }
        D3D11_BUFFER_DESC d{};source->GetDesc(&d);
        if((d.ByteWidth!=928&&d.ByteWidth!=960)||d.BindFlags!=D3D11_BIND_CONSTANT_BUFFER)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> device,actual;c->GetDevice(device.GetAddressOf());source->GetDevice(actual.GetAddressOf());
        if(!device||actual.Get()!=device.Get())return false;
        // Allocate a new pair for each accepted witness. No staging reuse
        // across unresolved GPU work, device changes or rejected frames.
        D3D11_BUFFER_DESC s{};s.ByteWidth=d.ByteWidth;s.Usage=D3D11_USAGE_STAGING;s.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&s,nullptr,staging_[0].ReleaseAndGetAddressOf()))||
           FAILED(device->CreateBuffer(&s,nullptr,staging_[1].ReleaseAndGetAddressOf()))){invalidate();return false;}
        owner_=c;source_=source;frame_=frame;width_=w;height_=h;
        c->CopyResource(staging_[0].Get(),source);
        return true;
    }
    // Counts only explicit full uploads to the same source after the last
    // recognized draw; does not establish simulation or input provenance.
    void noteFullUpdate(ID3D11DeviceContext* c,ID3D11Resource* res) noexcept {
        if(source_&&owner_.Get()==c&&res==source_.Get()&&updatesAfterDraw_!=0xffffffffu)++updatesAfterDraw_;
    }
    bool seal(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired) noexcept {
        if(pending_)return false;
        if(!colorPaired||ambiguous_||!source_||owner_.Get()!=c||frame!=frame_){invalidate();return false;}
        c->CopyResource(staging_[1].Get(),source_.Get());
        source_.Reset();pending_=true;read_[0]=read_[1]=false;return true;
    }
    WarpCameraResult poll(ID3D11DeviceContext* c,std::uint64_t& frame,unsigned* updates=nullptr,WarpCameraObservation* observation=nullptr) noexcept {
        if(!pending_)return WarpCameraResult::none;
        if(!c||owner_.Get()!=c){invalidate();return WarpCameraResult::invalid;}
        for(unsigned i=0;i<2;++i)if(!read_[i]){
            D3D11_MAPPED_SUBRESOURCE m{};
            const auto hr=c->Map(staging_[i].Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return WarpCameraResult::pending;
            if(FAILED(hr)){invalidate();return WarpCameraResult::invalid;}
            if(!m.pData){c->Unmap(staging_[i].Get(),0);invalidate();return WarpCameraResult::invalid;}
            std::memcpy(words_[i].data(),m.pData,sizeof(WarpCameraWords));c->Unmap(staging_[i].Get(),0);
            read_[i]=true;
        }
        frame=frame_;if(updates)*updates=updatesAfterDraw_;const auto result=compareWarpCamera(words_[0],words_[1],width_,height_);
        if(observation&&result!=WarpCameraResult::invalid)*observation={words_[0],words_[1],width_,height_};
        invalidate();return result;
    }
private:
    Ptr source_,staging_[2];Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    WarpCameraWords words_[2]{};std::uint64_t frame_{};unsigned width_{},height_{},updatesAfterDraw_{};
    bool pending_{},ambiguous_{},read_[2]{};
};
}
