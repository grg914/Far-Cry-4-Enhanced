#pragma once
#include "latewarp_parameter_contract.hpp"
#include <d3d11.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_params.h>
#include <wrl/client.h>
namespace fc4warp {
static_assert(NVSDK_NGX_Feature_Reserved15==15,"Pinned SDK feature changed");
struct NgxSink {
    NVSDK_NGX_Parameter* map;
    void resource(const char* k,ID3D11Texture2D* value) noexcept {NVSDK_NGX_Parameter_SetD3d11Resource(map,k,value);}
    void pointer(const char* k,void* value) noexcept {NVSDK_NGX_Parameter_SetVoidPointer(map,k,value);}
    void ui(const char* k,unsigned value) noexcept {NVSDK_NGX_Parameter_SetUI(map,k,value);}
};
// Own only a feature and private parameter map inside a BORROWED, initialized
// D3D11 NGX session. No Init/Shutdown, no fallback to a second API/session.
// Explicit owner-thread retirement is required before releasing feature/map.
// Uncertain operations quarantine the handles rather than retrying/releasing
// them blindly. The owning process must keep the SDK and pinned DLLs resident.
class D3D11Feature final {
public:
    using Input=Inputs<ID3D11Texture2D>;
    using State=FeatureState;
    D3D11Feature()=default;
    D3D11Feature(const D3D11Feature&)=delete;
    D3D11Feature& operator=(const D3D11Feature&)=delete;
    bool bindInitialized(ID3D11DeviceContext* context,NVSDK_NGX_Parameter* srMap=nullptr,NVSDK_NGX_Handle* srFeature=nullptr) noexcept {
        if(!context||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||owner_||state_!=State::empty)return false;
        owner_=context;thread_=GetCurrentThreadId();otherMap_=srMap;otherFeature_=srFeature;return true;
    }
    bool updateOther(ID3D11DeviceContext* c,NVSDK_NGX_Parameter* srMap,NVSDK_NGX_Handle* srFeature,
                     NVSDK_NGX_Parameter* caps=nullptr) noexcept {
        if(!owns(c)||state_==State::terminal)return false;
        if((map_&&(map_==srMap||map_==caps))||(feature_&&feature_==srFeature)){
            state_=State::terminal;return false;
        }
        otherMap_=srMap;otherFeature_=srFeature;otherCaps_=caps;return true;
    }
    ExtentAction plan(ID3D11DeviceContext* c,unsigned w,unsigned h,bool retired)const noexcept {
        return owns(c)?extentAction(state_,width_,height_,w,h,retired):ExtentAction::refuse;
    }
    bool readyFor(ID3D11DeviceContext* c,unsigned w,unsigned h)const noexcept {
        return owns(c)&&state_==State::ready&&w==width_&&h==height_;
    }
    void quarantine() noexcept {state_=State::terminal;}
    bool allocate(ID3D11DeviceContext* c,bool exactModules,NVSDK_NGX_Result& result) noexcept {
        if(!owns(c)||!exactModules||state_!=State::empty)return false;
        result=NVSDK_NGX_D3D11_AllocateParameters(&map_);
        if(result!=NVSDK_NGX_Result_Success||!map_||map_==otherMap_||map_==otherCaps_){state_=State::terminal;return false;}
        state_=State::allocated;return true;
    }
    bool create(ID3D11DeviceContext* c,unsigned w,unsigned h,bool exactModules,NVSDK_NGX_Result& result) noexcept {
        if(!owns(c)||!exactModules||state_!=State::allocated)return false;
        NgxSink sink{map_};if(!writeCreation(sink,w,h))return false;
        result=NVSDK_NGX_D3D11_CreateFeature(c,NVSDK_NGX_Feature_Reserved15,map_,&feature_);
        if(result!=NVSDK_NGX_Result_Success||!feature_||feature_==otherFeature_){state_=State::terminal;return false;}
        width_=w;height_=h;state_=State::ready;return true;
    }
    // Caller must establish matching device, same-frame guides, verified
    // matrices/SDK ABI and trusted modules before calling. Only the unchanged
    // standalone recipe and explicit reverse-Z candidate are exposed; no
    // reverse-Z qualification or hybrid claim. No live caller is enabled.
    bool evaluate(ID3D11DeviceContext* c,const Input& in,bool exactModules,NVSDK_NGX_Result& result) noexcept {
        if(!owns(c)||!exactModules||state_!=State::ready||in.width!=width_||in.height!=height_||!newerFrame(lastFrame_,in.frame))return false;
        if(!validSurface(c,in.scene,DXGI_FORMAT_R8G8B8A8_UNORM,false)||
           !validSurface(c,in.ui,DXGI_FORMAT_R8G8B8A8_UNORM,false)||
           !validSurface(c,in.depth,DXGI_FORMAT_R32_FLOAT,false)||
           !validSurface(c,in.motion,DXGI_FORMAT_R16G16_FLOAT,false)||
           !validSurface(c,in.output,DXGI_FORMAT_R8G8B8A8_UNORM,true))return false;
        NgxSink sink{map_};if(!writeEvaluation(sink,in))return false;
        result=NVSDK_NGX_D3D11_EvaluateFeature(c,feature_,map_,nullptr);
        if(result!=NVSDK_NGX_Result_Success){state_=State::terminal;return false;}
        lastFrame_=in.frame;return true;
    }
    bool releaseRetired(ID3D11DeviceContext* c,bool exactModules,bool retired) noexcept {
        if(!owns(c)||!exactModules||!retired)return false;
        if(state_==State::empty)return !map_&&!feature_;
        if((state_!=State::ready&&state_!=State::allocated)||!map_)return false;
        if(state_==State::ready){
            if(!feature_||NVSDK_NGX_D3D11_ReleaseFeature(feature_)!=NVSDK_NGX_Result_Success){state_=State::terminal;return false;}
            feature_=nullptr;
        }else if(feature_){state_=State::terminal;return false;}
        if(NVSDK_NGX_D3D11_DestroyParameters(map_)!=NVSDK_NGX_Result_Success){state_=State::terminal;return false;}
        // Preserve monotonic frame identity across size changes.
        map_=nullptr;state_=State::empty;width_=height_=0;return true;
    }
    bool hasMap()const noexcept{return map_!=nullptr;}
    bool hasFeature()const noexcept{return feature_!=nullptr;}
private:
    bool owns(ID3D11DeviceContext* c)const noexcept{return c&&owner_.Get()==c&&thread_==GetCurrentThreadId();}
    bool validSurface(ID3D11DeviceContext* c,ID3D11Texture2D* t,DXGI_FORMAT f,bool output)const noexcept {
        if(!t)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> a,b;c->GetDevice(a.GetAddressOf());t->GetDevice(b.GetAddressOf());
        D3D11_TEXTURE2D_DESC td{};t->GetDesc(&td);
        return a&&a.Get()==b.Get()&&td.Width==width_&&td.Height==height_&&td.Format==f&&
            td.MipLevels==1&&td.ArraySize==1&&td.SampleDesc.Count==1&&!td.SampleDesc.Quality&&
            td.Usage==D3D11_USAGE_DEFAULT&&(td.BindFlags&D3D11_BIND_SHADER_RESOURCE)&&
            (!output||(td.BindFlags&D3D11_BIND_UNORDERED_ACCESS));
    }
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    DWORD thread_{};State state_{};
    NVSDK_NGX_Parameter* otherMap_{},*otherCaps_{},*map_{};NVSDK_NGX_Handle* feature_{},*otherFeature_{};
    unsigned width_{},height_{},lastFrame_{};
};
}
