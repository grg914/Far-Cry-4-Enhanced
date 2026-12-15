#pragma once
#include "latewarp_parameter_contract.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstring>
namespace fc4warp {
// One bounded, owner-thread event per SDK operation. No flush, wait or
// implicit submission. The private backend lives until process exit;
// terminal failures intentionally retain uncertain resources and matrices.
class Submission final {
public:
    using Input=Inputs<ID3D11Texture2D>;
    enum class State {idle,open,pending,terminal};
    Submission()=default;
    Submission(const Submission&)=delete;
    Submission& operator=(const Submission&)=delete;
    State state()const noexcept{return state_;}
    bool ready(ID3D11DeviceContext* c)noexcept {
        if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
           (owner_&&(owner_.Get()!=c||thread_!=GetCurrentThreadId())))return false;
        if(state_==State::terminal||state_==State::open)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK){state_=State::terminal;return false;}
        if(state_==State::idle)return true;
        BOOL done=FALSE;
        const auto hr=c->GetData(event_.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_FALSE||(hr==S_OK&&!done))return false;
        if(hr!=S_OK||d->GetDeviceRemovedReason()!=S_OK){state_=State::terminal;return false;}
        clear();state_=State::idle;return true;
    }
    bool begin(ID3D11DeviceContext* c)noexcept {
        if(!ready(c))return false;
        if(!event_){
            Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
            D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};
            if(!d||FAILED(d->CreateQuery(&q,event_.GetAddressOf()))||!event_)return false;
            owner_=c;thread_=GetCurrentThreadId();
        }
        state_=State::open;return true;
    }
    // Pass 289 live Frame Warp: one evaluation per presented frame, on
    // persistent private surfaces the caller keeps for the process. NGX
    // copies the matrices on the CPU during EvaluateFeature, so the previous
    // event need not have completed: poll it once (no wait) and reopen.
    bool beginLive(ID3D11DeviceContext* c)noexcept {
        if(state_==State::pending&&owns(c)){
            (void)ready(c);
            if(state_==State::pending){state_=State::open;return true;}
        }
        return begin(c);
    }
    // The qualified caller supplies four readable float4x4 matrices.
    // Copy them into stable owned storage before the SDK receives pointers.
    bool retain(ID3D11DeviceContext* c,const Input& in,Input& held)noexcept {
        if(!owns(c)||state_!=State::open||!in.scene||!in.ui||!in.depth||!in.motion||!in.output||
           !in.targetView||!in.targetProjection||!in.renderedView||!in.renderedProjection)return false;
        const void* matrices[]{in.targetView,in.targetProjection,in.renderedView,in.renderedProjection};
        for(unsigned i=0;i<4;++i){
            std::memcpy(matrix_[i].data(),matrices[i],sizeof(matrix_[i]));
            for(float x:matrix_[i])if(!std::isfinite(x))return false;
        }
        surfaces_[0]=in.scene;surfaces_[1]=in.ui;surfaces_[2]=in.depth;surfaces_[3]=in.motion;surfaces_[4]=in.output;
        held=in;held.targetView=matrix_[0].data();held.targetProjection=matrix_[1].data();
        held.renderedView=matrix_[2].data();held.renderedProjection=matrix_[3].data();return true;
    }
    // Only valid before any SDK call or GPU work has been submitted.
    bool cancelUnused(ID3D11DeviceContext* c)noexcept {
        if(!owns(c)||state_!=State::open)return false;
        clear();state_=State::idle;return true;
    }
    bool end(ID3D11DeviceContext* c)noexcept {
        if(!owns(c)||state_!=State::open||!event_)return false;
        c->End(event_.Get());state_=State::pending;return true;
    }
    void quarantine()noexcept {state_=State::terminal;}
private:
    bool owns(ID3D11DeviceContext* c)const noexcept{return c&&owner_.Get()==c&&thread_==GetCurrentThreadId();}
    void clear()noexcept {for(auto& s:surfaces_)s.Reset();matrix_={};}
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    Microsoft::WRL::ComPtr<ID3D11Query> event_;
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>,5> surfaces_;
    alignas(16) std::array<std::array<float,16>,4> matrix_{};
    DWORD thread_{};State state_{State::idle};
};
}
