#include "frame_surface_probe.hpp"
#include "checked_read_map.hpp"
#include "native_geometry_frame.hpp"
#include "scoped_viewport_jitter.hpp"
#include "constant_layout_policy.hpp"
#include "fc4_camera_fields.hpp"
#include "../src/render_geometry.hpp"
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <cstring>
#include <cmath>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
constexpr unsigned bytes[]{4,4,8,4};

bool baseFormat(DXGI_FORMAT f,DXGI_FORMAT view) noexcept {
    if(f==view)return true;
    switch(view){
    case DXGI_FORMAT_R32_FLOAT:return f==DXGI_FORMAT_R32_TYPELESS;
    case DXGI_FORMAT_R16G16_FLOAT:return f==DXGI_FORMAT_R16G16_TYPELESS;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:return f==DXGI_FORMAT_R16G16B16A16_TYPELESS;
    case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS:return f==DXGI_FORMAT_R32G8X24_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM:return f==DXGI_FORMAT_B8G8R8A8_TYPELESS;
    case DXGI_FORMAT_R8_UNORM:return f==DXGI_FORMAT_R8_TYPELESS;
    default:return false;
    }
}
}
HRESULT FrameSurfaceProbe::arm(ID3D11DeviceContext* c,UINT w,UINT h,bool dense,bool nativeSplit) noexcept {
    if(state_||(dense&&nativeSplit)||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||w<64||h<64||w>16384||h>16384)return E_INVALIDARG;
    context_=c;width_=w;height_=h;owner_=GetCurrentThreadId();state_=4;nativeSplit_=nativeSplit;if(nativeSplit_)colorState_=4;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    D3D11_TEXTURE2D_DESC td{};td.Width=td.Height=3;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    for(unsigned i=0;i<(nativeSplit_?4u:3u);++i){td.Format=formats[i];auto hr=d->CreateTexture2D(&td,nullptr,staging_[i].GetAddressOf());if(FAILED(hr))return hr;}
    D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};auto hr=d->CreateQuery(&q,event_.GetAddressOf());
    if(FAILED(hr))return hr;
    if(nativeSplit_){
        colorState_=4;hr=d->CreateQuery(&q,colorEvent_.GetAddressOf());if(SUCCEEDED(hr))colorState_=1;
        luminanceState_=colorState_==1?1u:4u;
        D3D11_BUFFER_DESC cb{};cb.Usage=D3D11_USAGE_STAGING;cb.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        // Geometry staging is allocated lazily for the first eligible bound allocation.
        cb.ByteWidth=112;d->CreateBuffer(&cb,nullptr,matrixStaging_[0].GetAddressOf());
        cb.ByteWidth=128;d->CreateBuffer(&cb,nullptr,matrixStaging_[1].GetAddressOf());
        matrixState_=(matrixStaging_[0]||matrixStaging_[1])?1u:4u;
        // Explicit native temporal opt-in, same 64 MiB logical staging cap
        // as the legacy dense probe. Preserve sparse capture on failure.
        nativePairState_=4;
        if(UINT64(w)*h<=8388608){
            td.Width=w;td.Height=h;td.Format=formats[1];
            const auto first=d->CreateTexture2D(&td,nullptr,denseStaging_[0].GetAddressOf());
            const auto second=SUCCEEDED(first)?d->CreateTexture2D(&td,nullptr,denseStaging_[1].GetAddressOf()):first;
            if(SUCCEEDED(first)&&SUCCEEDED(second))nativePairState_=1;
            else denseStaging_={};
        }
    }
    if(dense){
        trackWrites_=true;denseState_=4;
        // Two four-byte surfaces, at most 64 MiB of logical staging data.
        // Optional allocation failure must not disable the nine-pixel probe.
        if(UINT64(w)*h<=8388608){
            td.Width=w;td.Height=h;
            td.Format=formats[0];auto first=d->CreateTexture2D(&td,nullptr,denseStaging_[0].GetAddressOf());
            td.Format=formats[1];auto second=SUCCEEDED(first)?d->CreateTexture2D(&td,nullptr,denseStaging_[1].GetAddressOf()):first;
            if(SUCCEEDED(first)&&SUCCEEDED(second))denseState_=1;
            else denseStaging_={};
        }
    }
    state_=1;return S_OK;
}
HRESULT FrameSurfaceProbe::armLive(ID3D11DeviceContext* c,UINT w,UINT h,const FC4NativeDlaaCallbacks& cb,FC4NativeDlaaMatrixSink matrix,FC4NativeDlaaCameraSink camera,bool incomingMotion,LiveUploadRead uploadRead,LiveUploadRead motionRead,bool temporalCameraSelection,UINT ow,UINT oh,bool privateComposition,bool privateInputOnly,bool prototypeLateDepth) noexcept {
    if(!ow&&!oh){ow=w;oh=h;}
    if((privateInputOnly&&cb.privateColor)||
       (privateComposition&&((!privateInputOnly&&!cb.privateColor)||!fc4::compatibleRenderGeometry(w,h,ow,oh))))return E_INVALIDARG;
    if(ow>16384||oh>16384||
       !fc4::compatibleModeGeometry(w,h,ow,oh,w==ow&&h==oh))return E_INVALIDARG;
    if(state_||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
       w<64||h<64||w>16384||h>16384||!cb.capture||!cb.compose||!cb.cancel||(camera&&!matrix)||(incomingMotion&&(!matrix||!camera))||(uploadRead&&(!incomingMotion||!camera))||(motionRead&&(!incomingMotion||!matrix||!uploadRead)))return E_INVALIDARG;
    if(temporalCameraSelection&&(!uploadRead||!motionRead||!incomingMotion||!camera||!matrix))return E_INVALIDARG;
    liveTemporalCameraSelection_=temporalCameraSelection;livePrivateComposition_=privateComposition;
    livePrivateInputOnly_=privateInputOnly;
    if(prototypeLateDepth){
        if(privateComposition||privateInputOnly||w!=ow||h!=oh)return E_INVALIDARG;
        const auto hr=prepareLateDepthCopy(c,w,h);if(hr!=S_OK)return hr;
    }
    if(matrix&&!motionRead){
        ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d)return E_INVALIDARG;
        std::array<ComPtr<ID3D11Buffer>,2> staging;
        D3D11_BUFFER_DESC desc{};desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        desc.ByteWidth=112;auto hr=d->CreateBuffer(&desc,nullptr,staging[0].GetAddressOf());
        if(FAILED(hr))return hr;
        desc.ByteWidth=128;hr=d->CreateBuffer(&desc,nullptr,staging[1].GetAddressOf());
        if(FAILED(hr))return hr;
        matrixStaging_=std::move(staging);
    }
    context_=c;width_=w;height_=h;outputWidth_=ow;outputHeight_=oh;owner_=GetCurrentThreadId();live_=cb;liveMatrix_=matrix;liveCamera_=camera;liveIncoming_=incomingMotion;liveUploadRead_=uploadRead;liveMotionRead_=motionRead;state_=1;
    return S_OK;
}
// Original audited CS 9de8d342 stores the raw t0 projective d unchanged
// to u0; its separate reciprocal u1 is NOT the NGX input. Reimplement only
// that scalar copy on private storage, with bounds for arbitrary extent.
HRESULT FrameSurfaceProbe::prepareLateDepthCopy(ID3D11DeviceContext* c,UINT w,UINT h) noexcept {
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    ComPtr<ID3D11Device1> d1;ComPtr<ID3D11DeviceContext1> c1;
    if(!d||FAILED(d.As(&d1))||FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return E_NOINTERFACE;
    auto level=d->GetFeatureLevel();if(level<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    ComPtr<ID3DDeviceContextState> state;
    auto hr=d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,state.GetAddressOf());
    if(FAILED(hr))return hr;
    constexpr char code[]="Texture2D<float> Src:register(t0);RWTexture2D<float> Dst:register(u0);"
        "[numthreads(16,16,1)] void main(uint3 p:SV_DispatchThreadID){uint w,h;Dst.GetDimensions(w,h);"
        "if(p.x<w&&p.y<h)Dst[p.xy]=Src.Load(int3(p.xy,0));}";
    ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;
    hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr);
    if(FAILED(hr))return hr;
    hr=d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32_FLOAT;td.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;ComPtr<ID3D11UnorderedAccessView> uav;
    hr=d->CreateTexture2D(&td,nullptr,tex.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreateUnorderedAccessView(tex.Get(),nullptr,uav.GetAddressOf());if(FAILED(hr))return hr;
    lateDepthState_=std::move(state);lateDepthShader_=std::move(shader);lateDepthUav_=std::move(uav);return S_OK;
}
bool FrameSurfaceProbe::notePrototypeLateDepth(ID3D11DeviceContext* c,ID3D11DepthStencilView* view,UINT64 ordinal) noexcept {
    if(!lateDepthUav_||!liveRawDepthView_||!view||c!=context_.Get()||GetCurrentThreadId()!=owner_||
       !canAwaitLiveCompose(ordinal)||lateDepthRefreshed_||(lateDepthOrdinal_&&ordinal<=lateDepthOrdinal_))return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC desc{};view->GetDesc(&desc);
    if(desc.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||desc.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||
       desc.Texture2D.MipSlice)return false;
    auto src=resource(view,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    if(!src.identity||src.identity.Get()!=depthIn_.identity.Get())return false;
    lateDepthOrdinal_=ordinal;return true;
}
HRESULT FrameSurfaceProbe::refreshPrototypeLateDepth(ID3D11DeviceContext* c,UINT64 ordinal) noexcept {
    if(!prototypeLateDepthDirty()||!lateDepthUav_||!lateDepthShader_||!lateDepthState_||!liveRawDepthView_||
       c!=context_.Get()||GetCurrentThreadId()!=owner_||!canAwaitLiveCompose(ordinal)||
       ordinal<=lateDepthOrdinal_||!unpredicated())return E_INVALIDARG;
    // The hook must provide a fresh pre/post NativeTemporalCall query and
    // ownership witness. Only the private scratch state is used for dispatch.
    ComPtr<ID3D11DeviceContext1> c1;ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    if(!d||FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return E_NOINTERFACE;
    auto hr=d->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    const auto source=resource(liveRawDepthView_.Get(),DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    if(!source.identity||source.identity.Get()!=depthIn_.identity.Get())return E_INVALIDARG;
    ComPtr<ID3DDeviceContextState> previous;
    c1->SwapDeviceContextState(lateDepthState_.Get(),previous.GetAddressOf());
    c1->ClearState();
    auto* src=liveRawDepthView_.Get();auto* dst=lateDepthUav_.Get();
    c1->CSSetShader(lateDepthShader_.Get(),nullptr,0);
    c1->CSSetShaderResources(0,1,&src);c1->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
    c1->Dispatch((width_+15)/16,(height_+15)/16,1);
    c1->ClearState();c1->SwapDeviceContextState(previous.Get(),nullptr);
    hr=d->GetDeviceRemovedReason();if(FAILED(hr))return hr;
    // Existing ABI: a null motion is reserved for a private prototype
    // same-interval depth-only refresh. Strict callbacks never receive it.
    hr=live_.capture(live_.user,c,interval_,lateDepthUav_.Get(),nullptr);
    if(hr==S_OK)lateDepthRefreshed_=true;
    return hr;
}
void FrameSurfaceProbe::observeLiveCamera(ID3D11DeviceContext* c,bool exactShader,UINT64 ordinal,bool viewportZeroVerified,ID3D11GeometryShader* expectedGeometry,bool compare,
    ID3D11DomainShader* expectedDomain,ID3D11HullShader* expectedHull,D3D11_PRIMITIVE_TOPOLOGY expectedTopology) noexcept {
    if(GetCurrentThreadId()!=owner_||c!=context_.Get()||!ordinal||
       !(compare?wantsLiveCameraComparison():wantsLiveCamera()))return;
    // Tessellation camera witnesses require exact structural linkage.
    // A final GS selects GS b0, not the upstream DS. Check the pair
    // and topology before even consulting the generation cache.
    if(expectedDomain||expectedHull){
        if(!exactShader||!expectedDomain||!expectedHull||!liveUploadRead_||!viewportZeroVerified)return;
        if(expectedGeometry){
            D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
            if(topology!=expectedTopology||topology<D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST||
               topology>D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST)return;
        }else if(expectedTopology!=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)return;
        ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        if(gs.Get()!=expectedGeometry||hs.Get()!=expectedHull||ds.Get()!=expectedDomain)return;
    }
    // For an already selected camera, a fresh previously inspected
    // generation is either compatible or numerically malformed. It does
    // not establish a new witness or authorize the draw. Query the
    // actual stage binding/range and mirror before this early exit.
    ComPtr<ID3D11Buffer> earlyBuffer;
    std::array<float,240> earlyWords{};UINT64 earlyEpoch{};
    if(compare&&liveCameraOrdinal_&&exactShader){
        ComPtr<ID3D11DeviceContext1> rangedContext;
        if(SUCCEEDED(context_.As(&rangedContext))){
            UINT first{},range{};
            if(expectedDomain&&!expectedGeometry)rangedContext->DSGetConstantBuffers1(0,1,earlyBuffer.GetAddressOf(),&first,&range);
            else if(expectedGeometry)rangedContext->GSGetConstantBuffers1(0,1,earlyBuffer.GetAddressOf(),&first,&range);
            else rangedContext->VSGetConstantBuffers1(0,1,earlyBuffer.GetAddressOf(),&first,&range);
            if(earlyBuffer&&!first&&range>=60&&
               liveUploadRead_(c,earlyBuffer.Get(),earlyWords.data(),UINT(earlyWords.size()),&earlyEpoch)==S_OK&&earlyEpoch){
                if(inspectedCameraEpoch(earlyEpoch))return;
            }else earlyEpoch=0;
        }
    }
    if(liveCameraInspections_>=16384){
        // Never silently accept an uninspected new candidate.
        liveCameraConflict_=true;return;
    }
    ++liveCameraInspections_;
    if(!exactShader||!unpredicated())return;
    // A CPU camera witness from the selected depth must not come from
    // an active stream-output route, including native preflight draws
    // that have not yet passed the independent material classifier.
    if(liveUploadRead_){
        ID3D11Buffer* targets[D3D11_SO_BUFFER_SLOT_COUNT]{};
        c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,targets);
        bool bound=false;
        for(auto* target:targets)if(target){bound=true;target->Release();}
        if(bound)return;
    }
    // Reject other shader stages that could select a different raster route.
    ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
    c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
    if(gs.Get()!=expectedGeometry||hs.Get()!=expectedHull||ds.Get()!=expectedDomain||
       ((expectedGeometry||expectedDomain)&&(!liveUploadRead_||!viewportZeroVerified)))return;
    UINT count=16;D3D11_VIEWPORT vp[16]{};c->RSGetViewports(&count,vp);
    if(!count||count>16)return;
    bool full=false;
    for(UINT i=0;i<(viewportZeroVerified?1u:count);++i){
        const auto& v=vp[i];
        const bool same=v.TopLeftX==0&&v.TopLeftY==0&&v.Width==width_&&v.Height==height_&&v.MinDepth==0&&v.MaxDepth==1;
        const bool empty=emptyRasterViewport(v);
        if(!same&&!empty)return;
        full=full||same;
    }
    if(!full)return;
    ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());
    if(!depth)return;
    D3D11_DEPTH_STENCIL_VIEW_DESC vd{};depth->GetDesc(&vd);
    if(vd.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||vd.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice)return;
    auto source=resource(depth.Get(),DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    if(!source.identity)return;
    ComPtr<ID3D11Buffer> cb;
    if(expectedDomain&&!expectedGeometry)c->DSGetConstantBuffers(0,1,cb.GetAddressOf());
    else if(expectedGeometry)c->GSGetConstantBuffers(0,1,cb.GetAddressOf());
    else c->VSGetConstantBuffers(0,1,cb.GetAddressOf());
    if(!cb)return;
    D3D11_BUFFER_DESC bd{};cb->GetDesc(&bd);
    if(!(bd.BindFlags&D3D11_BIND_CONSTANT_BUFFER)||bd.ByteWidth<928||bd.ByteWidth>65536||bd.ByteWidth%16)return;
    UINT first=0,range=bd.ByteWidth/16;
    ComPtr<ID3D11DeviceContext1> c1;
    if(SUCCEEDED(context_.As(&c1))){
        ComPtr<ID3D11Buffer> ranged;
        if(expectedDomain&&!expectedGeometry)c1->DSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&range);
        else if(expectedGeometry)c1->GSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&range);
        else c1->VSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&range);
        if(ranged.Get()!=cb.Get())return;
    }else if(expectedGeometry||expectedDomain)return;
    if(UINT64(first)*16+928>bd.ByteWidth||range<58)return;
    // The combined route already requires the exact fresh CPU upload for
    // raster jitter. Reuse those same unmodified bytes, avoiding a second
    // GPU copy and a same-frame nonblocking Map that could miss the deadline.
    if(liveUploadRead_){
        if(first||range<60||bd.ByteWidth!=960)return;
        std::array<float,240> words{};UINT64 epoch{};
        if(liveCameraOrdinal_&&source.identity.Get()!=liveCameraDepth_.Get())return;
        if(earlyEpoch&&cb.Get()==earlyBuffer.Get()){
            words=earlyWords;epoch=earlyEpoch;
        }else if(liveUploadRead_(c,cb.Get(),words.data(),UINT(words.size()),&epoch)!=S_OK||!epoch)return;
        if(liveCameraOrdinal_&&inspectedCameraEpoch(epoch))return;
        if(!nativeCameraWordsCandidate(words.data(),width_,height_)){
            // Immutable upload generations cannot become numerically valid
            // without another upload. Cache only after the selected depth
            // and exact stage/range checks; never cache transient failures.
            if(compare&&liveCameraOrdinal_)rememberCameraEpoch(epoch);
            return;
        }
        if(liveCameraOrdinal_){
            if(!nativeCameraShiftsAgree(liveCameraWords_.data(),words.data(),width_,height_))
                liveCameraConflict_=true;
            if(!liveCameraConflict_&&liveTemporalCameraSelection_&&
               !nativeCameraDecoderWordsAgree(liveCameraWords_.data(),words.data())){
                bool duplicate=false;
                for(unsigned i=0;i<liveCameraAlternativeCount_;++i)
                    if(nativeCameraDecoderWordsAgree(liveCameraAlternatives_[i].data(),words.data())){duplicate=true;break;}
                if(!duplicate){
                    if(liveCameraAlternativeCount_==liveCameraAlternatives_.size())liveCameraConflict_=true;
                    else std::memcpy(liveCameraAlternatives_[liveCameraAlternativeCount_++].data(),words.data(),sizeof(liveCameraWords_));
                }
            }
            if(!liveCameraConflict_)rememberCameraEpoch(epoch);
            return;
        }
        rememberCameraEpoch(epoch);
        std::memcpy(liveCameraWords_.data(),words.data(),sizeof(liveCameraWords_));
        liveCameraDepth_=source.identity;liveCameraFirst_=0;liveCameraOrdinal_=ordinal;
        return;
    }
    // One allocation for the actual first accepted CB size, never per frame.
    if(!liveCameraAllocationAttempted_){
        liveCameraAllocationAttempted_=true;
        ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        D3D11_BUFFER_DESC st{};st.ByteWidth=bd.ByteWidth;st.Usage=D3D11_USAGE_STAGING;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(d->CreateBuffer(&st,nullptr,liveCameraStaging_.GetAddressOf())))return;
        liveCameraBytes_=bd.ByteWidth;
    }
    if(!liveCameraStaging_||liveCameraBytes_!=bd.ByteWidth)return;
    c->CopyResource(liveCameraStaging_.Get(),cb.Get());
    liveCameraDepth_=source.identity;liveCameraFirst_=first;liveCameraOrdinal_=ordinal;
}
bool FrameSurfaceProbe::liveDraw(ID3D11DeviceContext* c,std::string_view sha,UINT64 ordinal,UINT vertices,UINT start,HRESULT* composeStatus,LiveComposeDetails* details) noexcept {
    using Reason=LiveComposeRefusal;
    if(composeStatus)*composeStatus=E_UNEXPECTED;
    if(details)*details={};
    const auto fail=[&](Reason reason,unsigned mask=0u) noexcept {
        if(details){details->reason=reason;details->guardMask=mask;}
        reject();return false;
    };
    if(!liveEnabled()||GetCurrentThreadId()!=owner_||c!=context_.Get()||!wantsPixel()){
        if(details)details->reason=Reason::route;
        return false;
    }
    if(step_!=3){
        if(vertices==4&&!start)pixel(c,sha,ordinal);
        else if(step_&&ordinal>route_[0])reject();
        return false; // never suppress native motion/copy
    }
    if(ordinal<=route_[2]||ordinal-route_[2]>10000)return fail(Reason::ordinal);
    if(sha!=composeShader)return false;
    if(vertices!=4||start||!livePending_||prototypeLateDepthDirty()||!unpredicated()){
        const unsigned mask=(vertices!=4?1u:0u)|(start?2u:0u)|(!livePending_?4u:0u)|
            (prototypeLateDepthDirty()?8u:0u);
        return fail(Reason::drawState,mask?mask:16u);
    }
    const auto scene=srv(false,0,DXGI_FORMAT_R16G16B16A16_FLOAT);
    const auto target=rtv(0,DXGI_FORMAT_B8G8R8A8_UNORM,!livePrivateComposition_),luma=rtv(1,DXGI_FORMAT_R8_UNORM,!livePrivateComposition_);
    if(!scene.identity||!target.identity||!luma.identity||
       scene.identity.Get()==depth_.identity.Get()||scene.identity.Get()==motion_.identity.Get()||
       scene.identity.Get()==corrected_.identity.Get()||target.identity.Get()==luma.identity.Get()){
        const unsigned mask=(!scene.identity?1u:0u)|(!target.identity?2u:0u)|(!luma.identity?4u:0u)|
            (scene.identity&&scene.identity.Get()==depth_.identity.Get()?8u:0u)|
            (scene.identity&&scene.identity.Get()==motion_.identity.Get()?16u:0u)|
            (scene.identity&&scene.identity.Get()==corrected_.identity.Get()?32u:0u)|
            (target.identity&&target.identity.Get()==luma.identity.Get()?64u:0u);
        return fail(Reason::surfaces,mask);
    }
    ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> ds;
    c->OMGetRenderTargets(8,raw,ds.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,8> rt;
    unsigned used=0;for(unsigned i=0;i<8;++i){rt[i].Attach(raw[i]);if(rt[i])++used;}
    ComPtr<ID3D11ShaderResourceView> color;c->PSGetShaderResources(0,1,color.GetAddressOf());
    if(ds||used!=2||!color||!rt[0]||!rt[1])
        return fail(Reason::attachments,(ds?1u:0u)|(used!=2?2u:0u)|(!color?4u:0u)|(!rt[0]?8u:0u)|(!rt[1]?16u:0u));
    // Host still validates constants, viewports, shaders, output state,
    // exposure, color encoding and SDK success. Never infer them here.
    if(liveCamera_){
        if(liveCameraConflict_||!liveCameraOrdinal_||liveCameraOrdinal_>=route_[0]||liveCameraDepth_.Get()!=depthIn_.identity.Get())
            return fail(Reason::cameraWitness,(liveCameraConflict_?1u:0u)|(!liveCameraOrdinal_?2u:0u)|
                (liveCameraOrdinal_>=route_[0]?4u:0u)|(liveCameraDepth_.Get()!=depthIn_.identity.Get()?8u:0u));
        if(liveTemporalCameraSelection_){
            // Only the private CPU route changes callback ordering. Match
            // against its actual motion matrix, not the first plausible CB.
            if(details)details->candidateCount=1+liveCameraAlternativeCount_;
            if(!pendingMatrixBytes_)return fail(Reason::matrix,1u);
            const auto matrixHr=liveMatrix_(live_.user,interval_,liveMotionWords_.data());
            if(details)details->matrixResult=matrixHr;
            if(matrixHr!=S_OK)return fail(Reason::matrix,2u);
            bool accepted=false;
            for(unsigned i=0;i<=liveCameraAlternativeCount_;++i){
                const auto* words=i?liveCameraAlternatives_[i-1].data():liveCameraWords_.data();
                const auto hr=liveCamera_(live_.user,interval_,words);
                if(details)details->cameraResult=hr;
                if(hr==S_OK){accepted=true;if(details)++details->accepted;}
                else if(hr==S_FALSE){if(details)++details->refused;}
                else return fail(Reason::cameraCallback);
            }
            if(!accepted)return fail(Reason::noMatchingCamera);
        }else if(liveUploadRead_){
            const auto hr=liveCamera_(live_.user,interval_,liveCameraWords_.data());
            if(details){details->candidateCount=1;details->cameraResult=hr;}
            if(hr!=S_OK)return fail(Reason::cameraCallback);
            if(details)details->accepted=1;
        }else{
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const auto hr=c->Map(liveCameraStaging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
            if(hr!=S_OK){if(details)details->cameraResult=hr;return fail(Reason::staging,1u);}
            std::array<float,232> words{};const bool readable=mapped.pData!=nullptr;
            if(readable)std::memcpy(words.data(),static_cast<const unsigned char*>(mapped.pData)+16*liveCameraFirst_,sizeof(words));
            c->Unmap(liveCameraStaging_.Get(),0);
            if(!readable)return fail(Reason::staging,2u);
            const auto cameraHr=liveCamera_(live_.user,interval_,words.data());
            if(details){details->candidateCount=1;details->cameraResult=cameraHr;}
            if(cameraHr!=S_OK)return fail(Reason::cameraCallback);
            if(details)details->accepted=1;
        }
    }
    if(liveMatrix_&&!liveTemporalCameraSelection_){
        // Copy was enqueued before the exact motion draw. Never flush, wait,
        // spin or reuse a previous frame if the GPU is behind.
        if(!pendingMatrixBytes_)return fail(Reason::matrix,1u);
        if(liveMotionRead_){
            const auto hr=liveMatrix_(live_.user,interval_,liveMotionWords_.data());
            if(details)details->matrixResult=hr;
            if(hr!=S_OK)return fail(Reason::matrix,2u);
        }else{
        auto* staging=matrixStaging_[pendingMatrixBytes_==128?1:0].Get();
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(!staging)return fail(Reason::staging,4u);
        const auto hr=c->Map(staging,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
        if(hr!=S_OK){if(details)details->matrixResult=hr;return fail(Reason::staging,8u);}
        std::array<float,16> words{};
        const bool readable=mapped.pData!=nullptr;
        if(readable)std::memcpy(words.data(),mapped.pData,sizeof(words));
        c->Unmap(staging,0);
        if(!readable)return fail(Reason::staging,16u);
        const auto matrixHr=liveMatrix_(live_.user,interval_,words.data());
        if(details)details->matrixResult=matrixHr;
        if(matrixHr!=S_OK)return fail(Reason::matrix,2u);
        }
    }
    // The caller's experimental diagnostics also verify the native
    // bindings surrounding the callback. Keep the submitted result
    // independent: an already-issued draw must never be replayed.
    ComPtr<ID3D11PixelShader> psBefore;ComPtr<ID3D11VertexShader> vsBefore;
    D3D11_PRIMITIVE_TOPOLOGY topologyBefore{};
    constexpr UINT cap=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT vpBefore[cap]{};UINT nBefore=cap;
    D3D11_RECT scBefore[cap]{};UINT scnBefore=cap;
    if(details){
        details->callbackReached=true;
        c->PSGetShader(psBefore.GetAddressOf(),nullptr,nullptr);
        c->VSGetShader(vsBefore.GetAddressOf(),nullptr,nullptr);
        c->IAGetPrimitiveTopology(&topologyBefore);
        c->RSGetViewports(&nBefore,vpBefore);c->RSGetScissorRects(&scnBefore,scBefore);
    }
    const auto outcome=live_.compose(live_.user,c,interval_,color.Get(),rt[0].Get(),rt[1].Get());
    if(details){
        ComPtr<ID3D11ShaderResourceView> after;c->PSGetShaderResources(0,1,after.GetAddressOf());
        ComPtr<ID3D11PixelShader> psAfter;ComPtr<ID3D11VertexShader> vsAfter;
        c->PSGetShader(psAfter.GetAddressOf(),nullptr,nullptr);c->VSGetShader(vsAfter.GetAddressOf(),nullptr,nullptr);
        D3D11_PRIMITIVE_TOPOLOGY topologyAfter{};c->IAGetPrimitiveTopology(&topologyAfter);
        ID3D11RenderTargetView* afterRaw[8]{};ComPtr<ID3D11DepthStencilView> afterDs;
        c->OMGetRenderTargets(8,afterRaw,afterDs.GetAddressOf());
        unsigned mask=(after.Get()!=color.Get()?1u:0u)|(psAfter.Get()!=psBefore.Get()?2u:0u)|
            (vsAfter.Get()!=vsBefore.Get()?4u:0u)|(afterDs.Get()!=ds.Get()?8u:0u)|
            (topologyAfter!=topologyBefore?32u:0u);
        for(unsigned i=0;i<8;++i){ComPtr<ID3D11RenderTargetView> v;v.Attach(afterRaw[i]);if(v.Get()!=rt[i].Get())mask|=16u;}
        D3D11_VIEWPORT vpAfter[cap]{};UINT nAfter=cap;
        D3D11_RECT scAfter[cap]{};UINT scnAfter=cap;
        c->RSGetViewports(&nAfter,vpAfter);c->RSGetScissorRects(&scnAfter,scAfter);
        if(nBefore>cap||nAfter!=nBefore||std::memcmp(vpBefore,vpAfter,sizeof(D3D11_VIEWPORT)*nBefore)!=0)mask|=64u;
        if(scnBefore>cap||scnAfter!=scnBefore||std::memcmp(scBefore,scAfter,sizeof(D3D11_RECT)*scnBefore)!=0)mask|=128u;
        details->restorationMask=mask;
        if(mask)details->reason=Reason::restoration;
    }
    // Explicit input-only DLAA/SR cannot acknowledge a functional publication.
    if(livePrivateInputOnly_&&(outcome==S_OK||outcome==FC4_NATIVE_PRIVATE_COMPOSED||outcome==FC4_NATIVE_SUBMITTED_CANCELLED)){
        if(composeStatus)*composeStatus=E_INVALIDARG;
        if(details)details->reason=Reason::inputOnly;
        clearRoute();return false;
    }
    if(composeStatus)*composeStatus=outcome;
    // A submitted native replacement cannot be undone. Retire the pending
    // handoff/history without setting the provisional publication flag.
    if(outcome==FC4_NATIVE_SUBMITTED_CANCELLED&&!livePrivateComposition_){
        clearRoute();confirmLivePublication(false);
        if(liveConfirmedHistory_)cancelLiveHistory();
        return true;
    }
    const bool submitted=outcome==S_OK&&!livePrivateComposition_;
    const bool privateReady=outcome==FC4_NATIVE_PRIVATE_COMPOSED&&livePrivateComposition_;
    if(outcome==FC4_NATIVE_EVALUATED)liveEvaluated_=true; // never suppress original compose
    if(submitted||privateReady){
        livePending_=false;livePublishedAwaiting_=true;livePrivateColorRead_=false;
        livePrivateColorInterval_=privateReady?interval_:0;
    }
    clearRoute();return submitted;
}
HRESULT FrameSurfaceProbe::readPrivateColor(ID3D11ShaderResourceView** out) noexcept {
    if(!out||*out||!liveEnabled()||GetCurrentThreadId()!=owner_||!livePrivateComposition_||
       !livePublishedAwaiting_||livePrivateColorRead_||livePrivateInputOnly_||!live_.privateColor||
       !livePrivateColorInterval_||livePrivateColorInterval_!=interval_)return E_INVALIDARG;
    livePrivateColorRead_=true;
    return live_.privateColor(live_.user,interval_,out);
}
void FrameSurfaceProbe::cancelLiveHistory() noexcept {
    liveConfirmedHistory_=false;
    live_.cancel(live_.user);
}
void FrameSurfaceProbe::discardLiveHistory() noexcept {
    if(!liveEnabled()||GetCurrentThreadId()!=owner_)return;
    // At the selected boundary clearRoute has already retired any pending
    // input. Cancel is idempotent and explicitly invalidates host history.
    if(livePending_||livePublishedAwaiting_)return;
    cancelLiveHistory();
}
void FrameSurfaceProbe::confirmLivePublication(bool presented) noexcept {
    if(!liveEnabled()||GetCurrentThreadId()!=owner_||!livePublishedAwaiting_)return;
    livePublishedAwaiting_=false;livePrivateColorInterval_=0;
    if(presented)liveConfirmedHistory_=true;
    else cancelLiveHistory();
}
FrameSurfaceProbe::Surface FrameSurfaceProbe::resource(ID3D11View* view,DXGI_FORMAT fmt,bool publication)const noexcept {
    Surface s{};if(!view)return s;
    ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
    if(!r||FAILED(r.As(&s.texture))||FAILED(r.As(&s.identity)))return {};
    D3D11_TEXTURE2D_DESC td{};s.texture->GetDesc(&td);
    if(td.Width!=(publication?outputWidth_:width_)||td.Height!=(publication?outputHeight_:height_)||
       td.ArraySize!=1||td.MipLevels!=1||td.SampleDesc.Count!=1||td.SampleDesc.Quality||
       td.Usage!=D3D11_USAGE_DEFAULT||td.CPUAccessFlags||!baseFormat(td.Format,fmt))return {};
    ComPtr<IDXGIResource> dx;DXGI_USAGE usage=0;
    if(FAILED(r.As(&dx))||FAILED(dx->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return {};
    ComPtr<ID3D11Device> a,b;context_->GetDevice(a.GetAddressOf());s.texture->GetDevice(b.GetAddressOf());
    if(a.Get()!=b.Get())return {};return s;
}
FrameSurfaceProbe::Surface FrameSurfaceProbe::srv(bool compute,UINT slot,DXGI_FORMAT fmt)const noexcept {
    ComPtr<ID3D11ShaderResourceView> v;
    if(compute)context_->CSGetShaderResources(slot,1,v.GetAddressOf());else context_->PSGetShaderResources(slot,1,v.GetAddressOf());
    if(!v)return {};D3D11_SHADER_RESOURCE_VIEW_DESC d{};v->GetDesc(&d);
    if(d.Format!=fmt||d.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||d.Texture2D.MostDetailedMip||d.Texture2D.MipLevels!=1)return {};
    return resource(v.Get(),fmt);
}
FrameSurfaceProbe::Surface FrameSurfaceProbe::rtv(UINT slot,DXGI_FORMAT fmt,bool publication)const noexcept {
    if(slot>4)return {};
    ID3D11RenderTargetView* raw[5]{};context_->OMGetRenderTargets(slot+1,raw,nullptr);
    std::array<ComPtr<ID3D11RenderTargetView>,5> views;
    for(unsigned i=0;i<=slot;++i)views[i].Attach(raw[i]);
    auto& v=views[slot];
    if(!v)return {};D3D11_RENDER_TARGET_VIEW_DESC d{};v->GetDesc(&d);
    if(d.Format!=fmt||d.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice)return {};
    return resource(v.Get(),fmt,publication);
}
bool FrameSurfaceProbe::unpredicated()const noexcept {
    ComPtr<ID3D11Predicate> p;BOOL value{};context_->GetPredication(p.GetAddressOf(),&value);return !p;
}
void FrameSurfaceProbe::observeGeometry(ID3D11DeviceContext* c,std::string_view sha,UINT64 ordinal) noexcept {
    if(!wantsGeometry()||GetCurrentThreadId()!=owner_||c!=context_.Get()||!ordinal)return;
    unsigned i=0;for(;i<sizeof(objectShaders)/sizeof(objectShaders[0]);++i)if(sha==objectShaders[i])break;
    if(i==sizeof(objectShaders)/sizeof(objectShaders[0]))return;
    ++geometryInspections_;
    if(!unpredicated())return;
    auto target=rtv(4,DXGI_FORMAT_R16G16_FLOAT);
    if(!target.identity)return;
    // Keep the first target identity. If its first constant capture failed,
    // allow a bounded retry ONLY on a later draw targeting that same resource.
    // Never associate a new draw's bytes with the previous draw's ordinal.
    if(geometryMotion_){
        if(geometryConstantsCopied_||geometryMotion_.Get()!=target.identity.Get()||
           ordinal<=geometryOrdinal_||geometryIntervalAttempts_>=4||
           geometryConstantAttempts_>=32||geometryConstantCopies_>=8)return;
        const auto previousBinding=geometryBinding_;
        if(!copyGeometryConstants()){geometryBinding_=previousBinding;return;}
        geometryOrdinal_=ordinal;geometryShader_=i;geometryConstantsCopied_=true;
        captureGeometrySampling();
        return;
    }
    geometryMotion_=target.identity;geometryOrdinal_=ordinal;geometryShader_=i;
    geometryConstantsCopied_=copyGeometryConstants();
    captureGeometrySampling();
}
void FrameSurfaceProbe::captureGeometrySampling() noexcept {
    geometrySampling_={};
    auto& s=geometrySampling_;
    ID3D11SamplerState* samplers[16]{};
    context_->PSGetSamplers(0,16,samplers);
    for(UINT i=0;i<16;++i){
        ComPtr<ID3D11SamplerState> sampler;sampler.Attach(samplers[i]);
        if(!sampler)continue;
        D3D11_SAMPLER_DESC d{};sampler->GetDesc(&d);
        auto& v=s.samplers[i];s.samplerMask|=1u<<i;
        v[0]=d.Filter;v[1]=d.MaxAnisotropy;
        v[2]=d.AddressU;v[3]=d.AddressV;v[4]=d.AddressW;
        const float lod[]{d.MipLODBias,d.MinLOD,d.MaxLOD};
        std::memcpy(v.data()+5,lod,sizeof(lod));
    }
    ID3D11ShaderResourceView* views[16]{};
    context_->PSGetShaderResources(0,16,views);
    for(UINT i=0;i<16;++i){
        ComPtr<ID3D11ShaderResourceView> view;view.Attach(views[i]);
        if(!view)continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};view->GetDesc(&vd);
        // Only ordinary 2D views are candidates for this texture policy.
        if(vd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D)continue;
        ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;if(!resource||FAILED(resource.As(&tex)))continue;
        D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
        s.textureMask|=1u<<i;
        s.textures[i]={d.Width,d.Height,d.MipLevels,static_cast<UINT>(vd.Format),vd.Texture2D.MostDetailedMip,vd.Texture2D.MipLevels};
    }
}
bool FrameSurfaceProbe::copyGeometryConstants() noexcept {
    geometryBinding_={};
    auto& b=geometryBinding_;
    if(geometryConstantCopies_>=8||geometryIntervalAttempts_>=4||geometryConstantAttempts_>=32){b.result=6;return false;}
    ++geometryConstantAttempts_;++geometryIntervalAttempts_;
    ComPtr<ID3D11Buffer> cb;context_->PSGetConstantBuffers(0,1,cb.GetAddressOf());
    if(!cb){b.result=2;return false;}
    D3D11_BUFFER_DESC d{};cb->GetDesc(&d);b.bytes=d.ByteWidth;
    // Known exact shader offsets, not a fixed backing allocation.
    // Bound the full staging allocation to 64 KiB; only export 24 bytes.
    if(b.bytes<864||b.bytes>65536||b.bytes%16||!(d.BindFlags&D3D11_BIND_CONSTANT_BUFFER)){
        b.result=3;return false;
    }
    b.count=b.bytes/16;
    ComPtr<ID3D11DeviceContext1> c1;
    if(SUCCEEDED(context_.As(&c1))){
        ComPtr<ID3D11Buffer> ranged;
        c1->PSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&b.first,&b.count);
        if(ranged.Get()!=cb.Get()){b.result=4;return false;}
    }
    // 54 constants cover [832,856); do not require the entire declared
    // range to fit the allocation (ordinary binding may report 4096).
    if(b.count<54||b.count>4096||b.first>b.bytes/16-54){b.result=4;return false;}
    if(!geometryAllocationAttempted_){
        geometryAllocationAttempted_=true;
        ComPtr<ID3D11Device> dev;context_->GetDevice(dev.GetAddressOf());
        D3D11_BUFFER_DESC staging{};staging.ByteWidth=b.bytes;
        staging.Usage=D3D11_USAGE_STAGING;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(SUCCEEDED(dev->CreateBuffer(&staging,nullptr,geometryConstantsStaging_.GetAddressOf())))
            geometryStagingBytes_=b.bytes;
    }
    if(!geometryConstantsStaging_||geometryStagingBytes_!=b.bytes){b.result=5;return false;}
    context_->CopyResource(geometryConstantsStaging_.Get(),cb.Get());
    ++geometryConstantCopies_;b.result=1;return true;
}
void FrameSurfaceProbe::pollGeometryConstants() noexcept {
    if(geometryConstantState_!=2)return;
    D3D11_MAPPED_SUBRESOURCE m{};
    const auto hr=checkedReadMap(context_.Get(),geometryConstantsStaging_.Get(),m);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){geometryConstantState_=4;return;}
    std::memcpy(geometryConstantBytes_.data(),static_cast<const unsigned char*>(m.pData)+16*matchedGeometryBinding_.first+832,24);
    context_->Unmap(geometryConstantsStaging_.Get(),0);geometryConstantState_=3;
}
UINT FrameSurfaceProbe::copyMotionMatrix() noexcept {
    ComPtr<ID3D11Buffer> cb;context_->PSGetConstantBuffers(0,1,cb.GetAddressOf());
    if(!cb)return 0;
    D3D11_BUFFER_DESC d{};cb->GetDesc(&d);
    if(!supportedConstantAllocation(d.ByteWidth,motionShader)||!(d.BindFlags&D3D11_BIND_CONSTANT_BUFFER))return 0;
    ComPtr<ID3D11DeviceContext1> c1;
    if(SUCCEEDED(context_.As(&c1))){
        ComPtr<ID3D11Buffer> ranged;UINT first=0,count=0;
        c1->PSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&count);
        if(ranged.Get()!=cb.Get()||first||count<7)return 0;
    }
    if(liveMotionRead_){
        std::array<float,32> words{};UINT64 epoch{};
        if(liveMotionRead_(context_.Get(),cb.Get(),words.data(),d.ByteWidth/sizeof(float),&epoch)!=S_OK||!epoch)return 0;
        std::memcpy(liveMotionWords_.data(),words.data(),sizeof(liveMotionWords_));return d.ByteWidth;
    }
    auto& staging=matrixStaging_[d.ByteWidth==128?1:0];
    if(!staging)return 0;
    context_->CopyResource(staging.Get(),cb.Get());return d.ByteWidth;
}
void FrameSurfaceProbe::pollMotionMatrix() noexcept {
    if(matrixState_!=2||state_!=3)return;
    D3D11_MAPPED_SUBRESOURCE m{};
    auto* staging=matrixStaging_[matrixBytes_==128?1:0].Get();
    const auto hr=checkedReadMap(context_.Get(),staging,m);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){matrixState_=4;return;}
    std::memcpy(matrixWords_.data(),m.pData,matrixWords_.size());
    context_->Unmap(staging,0);matrixState_=3;
}
std::string FrameSurfaceProbe::matrixJson() const {
    const UINT state=state_==4?4u:matrixState_;
    std::string s="{\"state\":"+std::to_string(state)+",\"command_ordinal\":"+
        std::to_string(matrixBytes_?route_[1]:0)+",\"buffer_bytes\":"+std::to_string(matrixBytes_);
    if(state==3){
        s+=",\"sha256\":\""+std::string(motionShader)+"\",\"matrix_hex\":\"";
        constexpr char h[]="0123456789abcdef";
        for(auto v:matrixWords_){s+=h[v>>4];s+=h[v&15];}
        s+='"';
    }
    return s+"}";
}
void FrameSurfaceProbe::invalidateLiveInterval() noexcept {
    if(!liveEnabled()||GetCurrentThreadId()!=owner_)return;
    clearRoute();confirmLivePublication(false);
    // An explicit loss of the interval also invalidates the last confirmed
    // history, even before a new acquisition. The pending/awaiting paths
    // already cancelled it, so do not notify twice for those paths.
    if(liveConfirmedHistory_)cancelLiveHistory();
    liveAttempted_=true;liveEvaluated_=false;liveCameraConflict_=true;
    liveCameraDepth_.Reset();liveCameraOrdinal_=0;liveCameraFirst_=0;
    liveCameraAlternativeCount_=0;clearCameraEpochs();
}
void FrameSurfaceProbe::boundary() noexcept {
    clearRoute();
    if(nativeSplit_||liveEnabled()){++interval_;geometryIntervalAttempts_=0;if(colorState_==1)provisionalLuminanceOrdinal_=0;}
    if(liveEnabled()){attempts_=0;liveAttempted_=false;liveEvaluated_=false;liveCameraDepth_.Reset();liveCameraOrdinal_=0;liveCameraInspections_=0;liveCameraFirst_=0;liveCameraAlternativeCount_=0;clearCameraEpochs();liveCameraConflict_=false;}
}
void FrameSurfaceProbe::clearRoute() noexcept {
    if(livePending_){livePending_=false;cancelLiveHistory();}
    liveDepthView_.Reset();liveRawDepthView_.Reset();lateDepthOrdinal_=0;lateDepthRefreshed_=false;
    geometryMotion_.Reset();geometryOrdinal_=0;geometryConstantsCopied_=false;geometryBinding_={};geometrySampling_={};pendingMatrixBytes_=0;
    if(nativeSplit_&&state_==1&&step_)++expired_;
    depthIn_={};depth_={};motion_={};corrected_={};color_={};step_=0;
    if(state_==1){route_={};writes_={};}
    retireExhaustedCapture();
}
void FrameSurfaceProbe::retireExhaustedCapture() noexcept {
    // A live route renews its budget at Present. A one-shot diagnostic
    // cannot start again once the last attempt has been rejected/expired.
    // Successful submission enters pending before clearRoute.
    if(liveEnabled()||state_!=1||attempts_<depthAttemptBudget)return;
    state_=4;
    if(denseState_==1)denseState_=4;
    if(nativePairState_==1)nativePairState_=4;
    denseStaging_={};
    event_.Reset();
    for(unsigned i=0;i<staging_.size();++i)
        if(!nativeSplit_||i!=2)staging_[i].Reset();
    matrixStaging_={};geometryConstantsStaging_.Reset();
    if(nativeSplit_){matrixState_=4;geometryConstantState_=4;}
    // Color/luminance use an independent event and staging slot; keep them.
}
ComPtr<IUnknown> FrameSurfaceProbe::nativeDepthCandidate(ID3D11DeviceContext* c,UINT x,UINT y,UINT z) const noexcept {
    if(!liveEnabled()||GetCurrentThreadId()!=owner_||c!=context_.Get()||
       x!=(width_+15)/16||y!=(height_+15)/16||z!=1||!unpredicated())return {};
    auto in=srv(true,0,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    ComPtr<ID3D11UnorderedAccessView> u;c->CSGetUnorderedAccessViews(0,1,u.GetAddressOf());
    if(!u||!in.identity)return {};
    D3D11_UNORDERED_ACCESS_VIEW_DESC d{};u->GetDesc(&d);
    if(d.ViewDimension!=D3D11_UAV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice||d.Format!=DXGI_FORMAT_R32_FLOAT)return {};
    auto out=resource(u.Get(),DXGI_FORMAT_R32_FLOAT);
    if(!out.identity||out.identity.Get()==in.identity.Get())return {};
    return in.identity;
}
ComPtr<IUnknown> FrameSurfaceProbe::nativeMotionDepthCandidate(ID3D11DeviceContext* c) const noexcept {
    if(!liveEnabled()||GetCurrentThreadId()!=owner_||c!=context_.Get()||!unpredicated())return {};
    auto d=srv(false,0,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    auto m=srv(false,1,DXGI_FORMAT_R16G16_FLOAT);
    auto out=rtv(0,DXGI_FORMAT_R16G16_FLOAT);
    if(!d.identity||!m.identity||!out.identity||m.identity.Get()==out.identity.Get())return {};
    return d.identity;
}
void FrameSurfaceProbe::depth(ID3D11DeviceContext* c,std::string_view sha,UINT64 ordinal,UINT x,UINT y,UINT z) noexcept {
    if(!wantsDepth()||GetCurrentThreadId()!=owner_||c!=context_.Get()||sha!=depthShader)return;
    auto geometry=geometryMotion_;const auto geometryOrdinal=geometryOrdinal_;const auto geometryShader=geometryShader_;const bool geometryConstants=geometryConstantsCopied_;const auto geometryBinding=geometryBinding_;const auto geometrySampling=geometrySampling_;
    clearRoute();++attempts_;
    if(!ordinal||x!=(width_+15)/16||y!=(height_+15)/16||z!=1||!unpredicated()){reject();return;}
    auto in=srv(true,0,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
    ComPtr<ID3D11UnorderedAccessView> u;c->CSGetUnorderedAccessViews(0,1,u.GetAddressOf());
    if(!u||!in.identity){reject();return;}
    if(liveCamera_&&liveCameraConflict_){reject();return;}
    if(liveCamera_&&(!liveCameraOrdinal_||liveCameraOrdinal_>=ordinal||liveCameraDepth_.Get()!=in.identity.Get())){
        // A full-size camera candidate may belong to another depth pass.
        // Forget it only after an exact depth-shader dispatch fails the join.
        // A later geometry draw can supply a fresh snapshot in this interval;
        // retain both the inspection and depth-attempt budgets.
        liveCameraDepth_.Reset();liveCameraOrdinal_=0;liveCameraFirst_=0;liveCameraAlternativeCount_=0;clearCameraEpochs();
        reject();return;
    }
    D3D11_UNORDERED_ACCESS_VIEW_DESC d{};u->GetDesc(&d);
    if(d.ViewDimension!=D3D11_UAV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice||d.Format!=DXGI_FORMAT_R32_FLOAT){reject();return;}
    auto out=resource(u.Get(),DXGI_FORMAT_R32_FLOAT);
    if(!out.identity||out.identity.Get()==in.identity.Get()){reject();return;}
    depthIn_=in;depth_=out;route_[0]=ordinal;step_=1;++depthAccepted_;
    if(liveEnabled())liveDepthView_=u;
    if(lateDepthUav_)c->CSGetShaderResources(0,1,liveRawDepthView_.GetAddressOf());
    if(nativeSplit_&&geometry&&geometryOrdinal<ordinal){geometryMotion_=geometry;geometryOrdinal_=geometryOrdinal;geometryShader_=geometryShader;geometryConstantsCopied_=geometryConstants;geometryBinding_=geometryBinding;geometrySampling_=geometrySampling;}
}
void FrameSurfaceProbe::opaqueLiveWrite(ID3D11Resource* resource) noexcept {
    if(!resource||!liveEnabled()||GetCurrentThreadId()!=owner_||(step_!=1&&step_!=2))return;
    Identity id;
    if(FAILED(resource->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))||!id){reject();return;}
    // At step 1 the converted depth must survive until capture. At step
    // 2 the original adjacent copy must still consume the matched result.
    // At step 3 the private inputs have already been isolated; subsequent
    // unrelated native usage need not cancel that completed acquisition.
    if(id.Get()==depthIn_.identity.Get()||id.Get()==depth_.identity.Get()||
       id.Get()==motion_.identity.Get()||id.Get()==corrected_.identity.Get())reject();
}
void FrameSurfaceProbe::observeLiveRasterWrite(ID3D11Resource* resource,UINT slot,UINT64 ordinal,
    std::string_view directCopyShader) noexcept {
    if(!resource||!watchesLiveRasterWrites()||GetCurrentThreadId()!=owner_)return;
    Identity id;
    if(FAILED(resource->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))||!id){reject();return;}
    // The native adjacent copy is allowed to overwrite its exact incoming
    // motion destination only. Do not exempt other attachments or shaders.
    // pixel() independently checks the SRV, RTV, ordinal and output state.
    if(step_==2&&slot==0&&ordinal>route_[1]&&ordinal-route_[1]==1&&
       directCopyShader==copyShader&&id.Get()==motion_.identity.Get())return;
    if(id.Get()==depthIn_.identity.Get()||id.Get()==depth_.identity.Get()||
       id.Get()==motion_.identity.Get()||id.Get()==corrected_.identity.Get())reject();
}
void FrameSurfaceProbe::observeWrites(ID3D11DeviceContext* c,UINT64 ordinal,bool compute) noexcept {
    if(!wantsWrites()||GetCurrentThreadId()!=owner_||c!=context_.Get())return;
    if(ordinal<=route_[0]||ordinal-route_[0]>10002||writes_.draws+writes_.dispatches>=10002){
        writes_.truncated=true;return;
    }
    if(compute)++writes_.dispatches;else ++writes_.draws;
    unsigned mask=0;bool expected=false;
    auto inspect=[&](ID3D11View* v,UINT slot){
        if(!v)return;
        ComPtr<ID3D11Resource> resource;v->GetResource(resource.GetAddressOf());
        Identity id;
        if(!resource||FAILED(resource.As(&id))||!id){writes_.truncated=true;return;}
        if(depth_.identity&&id.Get()==depth_.identity.Get())mask|=1;
        if(motion_.identity&&id.Get()==motion_.identity.Get()){
            // Only the known copy draw at its exact next ordinal is excluded.
            // The subsequent route checks must still confirm its shader and SRV.
            if(!compute&&slot==0&&step_==2&&ordinal==route_[1]+1)expected=true;
            else mask|=2;
        }
        if(color_.identity&&id.Get()==color_.identity.Get())mask|=4;
    };
    if(compute){
        ID3D11UnorderedAccessView* raw[8]{};c->CSGetUnorderedAccessViews(0,8,raw);
        for(UINT i=0;i<8;++i){ComPtr<ID3D11UnorderedAccessView> v;v.Attach(raw[i]);inspect(v.Get(),i);}
    }else{
        ID3D11RenderTargetView* raw[8]{};c->OMGetRenderTargets(8,raw,nullptr);
        for(UINT i=0;i<8;++i){ComPtr<ID3D11RenderTargetView> v;v.Attach(raw[i]);inspect(v.Get(),i);}
    }
    if(mask&1)++writes_.depth;
    if(mask&2)++writes_.motion;
    if(mask&4)++writes_.color;
    if(expected)++writes_.expectedCopy;
}
void FrameSurfaceProbe::pixel(ID3D11DeviceContext* c,std::string_view sha,UINT64 ordinal) noexcept {
    if(!wantsPixel()||GetCurrentThreadId()!=owner_||c!=context_.Get())return;
    if(nativeSplit_)observeColor(sha,ordinal);
    if(state_!=1||!step_)return;
    if(step_==1){
        if(ordinal!=route_[0]+1||sha!=motionShader||!unpredicated()||
           (liveUploadRead_&&!nativeMotionOutputState(c))){reject();return;}
        auto d=srv(false,0,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);
        auto m=srv(false,1,DXGI_FORMAT_R16G16_FLOAT);
        auto out=rtv(0,DXGI_FORMAT_R16G16_FLOAT);
        if(!d.identity||d.identity.Get()!=depthIn_.identity.Get()||!m.identity||!out.identity||m.identity.Get()==out.identity.Get()||
           m.identity.Get()==depth_.identity.Get()||out.identity.Get()==depth_.identity.Get()){reject();return;}
        motion_=m;corrected_=out;route_[1]=ordinal;step_=2;++motionAccepted_;
        if(liveMatrix_){
            pendingMatrixBytes_=copyMotionMatrix();
            if(!pendingMatrixBytes_){reject();return;}
        }
        if(liveEnabled()&&liveIncoming_){
            // Depth conversion has already been submitted. Preserve incoming
            // object motion before the matrix pass and its adjacent overwrite.
            ComPtr<ID3D11ShaderResourceView> incoming;c->PSGetShaderResources(1,1,incoming.GetAddressOf());
            liveAttempted_=true;
            if(!liveDepthView_||!incoming||
               live_.capture(live_.user,c,interval_,liveDepthView_.Get(),incoming.Get())!=S_OK){reject();return;}
            livePending_=true;
        }
        if(nativeSplit_){
            copySamples(3,m.texture.Get()); // incoming SRV, before original matrix draw
            if(nativePairState_==1)
                context_->CopySubresourceRegion(denseStaging_[0].Get(),0,0,0,0,m.texture.Get(),0,nullptr);
            pendingMatrixBytes_=copyMotionMatrix();
            geometryMatched_=geometryMotion_&&geometryMotion_.Get()==m.identity.Get()&&geometryOrdinal_<route_[0];
            matchedGeometryOrdinal_=geometryMatched_?geometryOrdinal_:0;matchedGeometryShader_=geometryShader_;
            matchedGeometryConstants_=geometryMatched_&&geometryConstantsCopied_;
            matchedGeometryBinding_=geometryMatched_?geometryBinding_:GeometryBinding{};
            matchedGeometrySampling_=geometryMatched_?geometrySampling_:GeometrySampling{};
        }
        return;
    }
    if(step_==2){
        if(ordinal!=route_[1]+1||sha!=copyShader||!unpredicated()||
           (liveUploadRead_&&!nativeMotionOutputState(c))){reject();return;}
        auto in=srv(false,0,DXGI_FORMAT_R16G16_FLOAT);
        auto out=rtv(0,DXGI_FORMAT_R16G16_FLOAT);
        if(in.identity.Get()!=corrected_.identity.Get()||out.identity.Get()!=motion_.identity.Get()){reject();return;}
        route_[2]=ordinal;++copyAccepted_;
        if(liveEnabled()){
            if(liveIncoming_){
                if(!livePending_){reject();return;}
                // Require the same adjacent identity-checked copy even when
                // the private acquisition happened earlier. No second capture.
                step_=3;return;
            }
            // Corrected t0 is complete before this copy draw. Preserve
            // exactly this resource, not the still-bound destination.
            ComPtr<ID3D11ShaderResourceView> corrected;c->PSGetShaderResources(0,1,corrected.GetAddressOf());
            liveAttempted_=true;
            if(!liveDepthView_||!corrected||
               live_.capture(live_.user,c,interval_,liveDepthView_.Get(),corrected.Get())!=S_OK){reject();return;}
            livePending_=true;step_=3;return;
        }
        if(nativeSplit_){
            // Read corrected SRV BEFORE the copy draw, not the still-bound destination.
            copySamples(0,depth_.texture.Get());copySamples(1,corrected_.texture.Get());
            if(nativePairState_==1){
                context_->CopySubresourceRegion(denseStaging_[1].Get(),0,0,0,0,corrected_.texture.Get(),0,nullptr);
                nativePairState_=2;
            }
            geometryConstantState_=matchedGeometryConstants_?2u:4u;
            matrixBytes_=pendingMatrixBytes_;matrixState_=matrixBytes_?2u:4u;
            context_->End(event_.Get());pairInterval_=interval_;state_=2;clearRoute();return;
        }
        corrected_={};depthIn_={};step_=3;return;
    }
    // Bounded same-interval window; other draws may occur. This is not
    // last-writer tracking, and sampled data is never treated as dense proof.
    if(ordinal<=route_[2]||ordinal-route_[2]>10000){reject();return;}
    if(step_==3&&sha==anchorShader){
        if(!unpredicated()){reject();return;}
        auto m=srv(false,1,DXGI_FORMAT_R16G16_FLOAT);
        auto color=srv(false,0,DXGI_FORMAT_R16G16B16A16_FLOAT);
        if(m.identity.Get()!=motion_.identity.Get()||!color.identity||color.identity.Get()==depth_.identity.Get()||color.identity.Get()==motion_.identity.Get()){reject();return;}
        color_=color;route_[3]=ordinal;step_=4;return;
    }
    if(step_==4&&sha==composeShader){
        if(!unpredicated()||ordinal<=route_[3]||ordinal-route_[3]>256){reject();return;}
        auto color=srv(false,0,DXGI_FORMAT_R16G16B16A16_FLOAT);
        auto out=rtv(0,DXGI_FORMAT_B8G8R8A8_UNORM);
        if(color.identity.Get()!=color_.identity.Get()||!out.identity){reject();return;}
        submit(ordinal);
    }
}
void FrameSurfaceProbe::copySamples(unsigned i,ID3D11Texture2D* source) noexcept {
    for(UINT y=0;y<3;++y)for(UINT x=0;x<3;++x){
        const UINT px=(2*x+1)*width_/6,py=(2*y+1)*height_/6;
        D3D11_BOX box{px,py,0,px+1,py+1,1};
        context_->CopySubresourceRegion(staging_[i].Get(),0,x,y,0,source,0,&box);
    }
}
void FrameSurfaceProbe::observeLuminance(UINT64 ordinal) noexcept {
    if(luminanceState_!=1||provisionalLuminanceOrdinal_||luminanceAttempts_>=8)return;
    ++luminanceAttempts_;
    if(!ordinal||!unpredicated())return;
    ComPtr<ID3D11Buffer> cb;context_->PSGetConstantBuffers(0,1,cb.GetAddressOf());
    if(!cb)return;
    D3D11_BUFFER_DESC d{};cb->GetDesc(&d);
    // Exact shader identity gives audited offsets, not an allocation size.
    // Accept only a bounded complete buffer with both 16-byte windows in range.
    if(d.ByteWidth<336||d.ByteWidth>4096||d.ByteWidth%16||!(d.BindFlags&D3D11_BIND_CONSTANT_BUFFER))return;
    ComPtr<ID3D11DeviceContext1> c1;
    if(SUCCEEDED(context_.As(&c1))){
        ComPtr<ID3D11Buffer> ranged;UINT first=0,count=0;
        c1->PSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&count);
        if(ranged.Get()!=cb.Get()||first||count<21)return;
    }
    if(!luminanceAllocationAttempted_){
        luminanceAllocationAttempted_=true;
        ComPtr<ID3D11Device> device;context_->GetDevice(device.GetAddressOf());
        D3D11_BUFFER_DESC staging{};staging.ByteWidth=d.ByteWidth;
        staging.Usage=D3D11_USAGE_STAGING;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&staging,nullptr,luminanceStaging_.GetAddressOf()))){luminanceState_=4;return;}
        luminanceSize_=d.ByteWidth;
    }
    if(!luminanceStaging_||d.ByteWidth!=luminanceSize_)return;
    context_->CopyResource(luminanceStaging_.Get(),cb.Get());provisionalLuminanceOrdinal_=ordinal;
}
void FrameSurfaceProbe::pollLuminance() noexcept {
    // The existing compose event has completed when colorState reaches ready.
    if(luminanceState_!=2)return;
    if(colorState_==4){luminanceState_=4;return;}
    if(colorState_!=3)return;
    D3D11_MAPPED_SUBRESOURCE m{};
    auto hr=checkedReadMap(context_.Get(),luminanceStaging_.Get(),m);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){luminanceState_=4;return;}
    const auto* bytes=static_cast<const unsigned char*>(m.pData);
    std::memcpy(luminanceWindows_.data(),bytes+256,16);
    std::memcpy(luminanceWindows_.data()+16,bytes+320,16);
    context_->Unmap(luminanceStaging_.Get(),0);luminanceState_=3;
}
void FrameSurfaceProbe::observeColor(std::string_view sha,UINT64 ordinal) noexcept {
    if(colorState_!=1||colorAttempts_>=8)return;
    if(sha==bloomShader){observeLuminance(ordinal);return;}
    if(sha!=composeShader)return;
    ++colorAttempts_;
    if(!ordinal||!unpredicated())return;
    auto color=srv(false,0,DXGI_FORMAT_R16G16B16A16_FLOAT);
    auto out=rtv(0,DXGI_FORMAT_B8G8R8A8_UNORM);
    if(!color.identity||!out.identity||color.identity.Get()==out.identity.Get())return;
    // Independent compose observation; no claim of common frame or last writer.
    copySamples(2,color.texture.Get());context_->End(colorEvent_.Get());colorOrdinal_=ordinal;colorInterval_=interval_;colorState_=2;
    if(luminanceState_==1){
        if(provisionalLuminanceOrdinal_&&provisionalLuminanceOrdinal_<ordinal){
            luminanceOrdinal_=provisionalLuminanceOrdinal_;luminanceState_=2;
        }else luminanceState_=4;
    }
}
void FrameSurfaceProbe::pollColor() noexcept {
    if(colorState_!=2)return;
    BOOL complete=FALSE;auto hr=context_->GetData(colorEvent_.Get(),&complete,sizeof(complete),D3D11_ASYNC_GETDATA_DONOTFLUSH);
    if(hr==S_FALSE||(hr==S_OK&&!complete))return;
    if(FAILED(hr)){colorState_=4;return;}
    D3D11_MAPPED_SUBRESOURCE m{};hr=checkedReadMap(context_.Get(),staging_[2].Get(),m,24);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){colorState_=4;return;}
    for(unsigned y=0;y<3;++y)std::memcpy(pixels_[2].data()+y*24,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch,24);
    context_->Unmap(staging_[2].Get(),0);colorState_=3;
}
void FrameSurfaceProbe::submit(UINT64 ordinal) noexcept {
    // The three typed sources were independently checked against the same
    // context/extent and exact route. No write to any of them.
    ID3D11Texture2D* source[]{depth_.texture.Get(),motion_.texture.Get(),color_.texture.Get()};
    for(unsigned i=0;i<3;++i)for(UINT y=0;y<3;++y)for(UINT x=0;x<3;++x){
        const UINT px=(2*x+1)*width_/6,py=(2*y+1)*height_/6;
        D3D11_BOX box{px,py,0,px+1,py+1,1};
        context_->CopySubresourceRegion(staging_[i].Get(),0,x,y,0,source[i],0,&box);
    }
    if(denseState_==1){
        // Exact same command boundary and source identities as the samples.
        // CopySubresourceRegion supports the matching typeless format family.
        for(unsigned i=0;i<2;++i)context_->CopySubresourceRegion(denseStaging_[i].Get(),0,0,0,0,source[i],0,nullptr);
        denseState_=2;
    }
    context_->End(event_.Get());route_[4]=ordinal;state_=2;clearRoute();
}
void FrameSurfaceProbe::poll() noexcept {
    if(GetCurrentThreadId()!=owner_)return;
    if(nativeSplit_){pollColor();pollLuminance();}
    if(state_==3){pollMotionMatrix();pollGeometryConstants();pollDense();pollNativePair();return;}
    if(state_!=2)return;
    BOOL complete=FALSE;auto hr=context_->GetData(event_.Get(),&complete,sizeof(complete),D3D11_ASYNC_GETDATA_DONOTFLUSH);
    if(hr==S_FALSE||(hr==S_OK&&!complete))return;
    if(FAILED(hr)){state_=4;if(denseState_==2){denseState_=4;denseStaging_={};}
        if(nativePairState_==2){nativePairState_=4;denseStaging_={};}return;}
    for(unsigned i=0;i<(nativeSplit_?4u:3u);++i){
        if(nativeSplit_&&i==2)continue;
        D3D11_MAPPED_SUBRESOURCE m{};
        hr=checkedReadMap(context_.Get(),staging_[i].Get(),m,3*bytes[i]);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
        if(FAILED(hr)){state_=4;if(denseState_==2){denseState_=4;denseStaging_={};}
        if(nativePairState_==2){nativePairState_=4;denseStaging_={};}return;}
        for(unsigned y=0;y<3;++y)std::memcpy(pixels_[i].data()+y*3*bytes[i],static_cast<const unsigned char*>(m.pData)+y*m.RowPitch,3*bytes[i]);
        context_->Unmap(staging_[i].Get(),0);
    }
    state_=3;pollMotionMatrix();pollGeometryConstants();pollDense();pollNativePair();
}
void FrameSurfaceProbe::pollNativePair() noexcept {
    if(nativePairState_!=2||state_!=3)return;
    D3D11_MAPPED_SUBRESOURCE incoming{},corrected{};
    auto hr=checkedReadMap(context_.Get(),denseStaging_[0].Get(),incoming,width_*4);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){nativePairState_=4;denseStaging_={};return;}
    hr=checkedReadMap(context_.Get(),denseStaging_[1].Get(),corrected,width_*4);
    if(FAILED(hr)){
        context_->Unmap(denseStaging_[0].Get(),0);
        if(hr!=DXGI_ERROR_WAS_STILL_DRAWING){nativePairState_=4;denseStaging_={};}
        return;
    }
    NativePairStats next{};next.pixels=UINT64(width_)*height_;
    for(UINT y=0;y<height_;++y){
        const auto* in=static_cast<const unsigned char*>(incoming.pData)+size_t(y)*incoming.RowPitch;
        const auto* out=static_cast<const unsigned char*>(corrected.pData)+size_t(y)*corrected.RowPitch;
        for(UINT x=0;x<width_;++x){
            UINT16 a[2],b[2];std::memcpy(a,in+size_t(x)*4,4);std::memcpy(b,out+size_t(x)*4,4);
            const UINT ax=a[0]&0x7fff,ay=a[1]&0x7fff,bx=b[0]&0x7fff,by=b[1]&0x7fff;
            if(ax>=0x7c00||ay>=0x7c00){++next.inputNonfinite;continue;}
            if(!ax&&!ay){++next.inputZero;continue;}
            ++next.inputNonzero;
            if(ax>next.peakAbsHalfX)next.peakAbsHalfX=ax;
            if(ay>next.peakAbsHalfY)next.peakAbsHalfY=ay;
            if(bx>=0x7c00||by>=0x7c00){++next.nonzeroOutputNonfinite;continue;}
            const bool equalX=a[0]==b[0]||(!ax&&!bx),equalY=a[1]==b[1]||(!ay&&!by);
            if(equalX&&equalY)++next.nonzeroEqual;else ++next.nonzeroDifferent;
        }
    }
    context_->Unmap(denseStaging_[1].Get(),0);context_->Unmap(denseStaging_[0].Get(),0);
    nativePairStats_=next;nativePairState_=3;denseStaging_={};
}
void FrameSurfaceProbe::pollDense() noexcept {
    if(denseState_!=2||state_!=3)return;
    D3D11_MAPPED_SUBRESOURCE d{},m{};
    auto hr=checkedReadMap(context_.Get(),denseStaging_[0].Get(),d,width_*4);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
    if(FAILED(hr)){denseState_=4;denseStaging_={};return;}
    hr=checkedReadMap(context_.Get(),denseStaging_[1].Get(),m,width_*4);
    if(FAILED(hr)){
        context_->Unmap(denseStaging_[0].Get(),0);
        if(hr!=DXGI_ERROR_WAS_STILL_DRAWING){denseState_=4;denseStaging_={};}
        return;
    }
    DenseStats next{};next.pixels=UINT64(width_)*height_;
    // Read raw float and IEEE binary16 classification without conversion.
    // Zero and largest finite half are observations, NOT invalid sentinels.
    for(UINT y=0;y<height_;++y){
        const auto* dp=static_cast<const unsigned char*>(d.pData)+size_t(y)*d.RowPitch;
        const auto* mp=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
        for(UINT x=0;x<width_;++x){
            float z;UINT16 xy[2];std::memcpy(&z,dp+size_t(x)*4,4);std::memcpy(xy,mp+size_t(x)*4,4);
            if(!std::isfinite(z))++next.depthNonfinite;
            else {if(z<0||z>1)++next.depthOutOfRange;if(z==0)++next.depthZero;}
            const UINT ax=xy[0]&0x7fff,ay=xy[1]&0x7fff;
            if(ax>=0x7c00||ay>=0x7c00)++next.motionNonfinite;
            else {
                if(!ax&&!ay)++next.motionZero;
                if(ax==0x7bff||ay==0x7bff)++next.motionHalfMax;
            }
        }
    }
    context_->Unmap(denseStaging_[1].Get(),0);context_->Unmap(denseStaging_[0].Get(),0);
    denseStats_=next;denseState_=3;denseStaging_={};
}
std::string FrameSurfaceProbe::json()const {
    std::string s="{\"state\":"+std::to_string(state_)+",\"width\":"+std::to_string(width_)+",\"height\":"+std::to_string(height_)+
        ",\"attempts\":"+std::to_string(attempts_)+",\"rejections\":"+std::to_string(rejections_)+",\"ordinals\":[";
    // Never export an incomplete route.
    for(unsigned i=0;i<5;++i){if(i)s+=',';s+=std::to_string(state_>=2?route_[i]:0);}s+=']';
    if(nativeSplit_){
        s+=",\"native_split\":true,\"depth_accepted\":"+std::to_string(depthAccepted_)+",\"motion_accepted\":"+std::to_string(motionAccepted_)+",\"copy_accepted\":"+std::to_string(copyAccepted_)+",\"expired\":"+std::to_string(expired_)+",\"color_state\":"+std::to_string(colorState_)+",\"color_attempts\":"+std::to_string(colorAttempts_)+",\"color_ordinal\":"+std::to_string(colorOrdinal_)+
            ",\"pair_interval\":"+std::to_string(pairInterval_)+",\"color_interval\":"+std::to_string(colorInterval_);
        s+=",\"native_motion_pair\":{\"state\":"+std::to_string(nativePairState_);
        if(nativePairState_==3){
            const auto& n=nativePairStats_;
            s+=",\"pixels\":"+std::to_string(n.pixels)+",\"input_nonfinite\":"+std::to_string(n.inputNonfinite)+
               ",\"input_zero\":"+std::to_string(n.inputZero)+",\"input_nonzero\":"+std::to_string(n.inputNonzero)+
               ",\"nonzero_equal\":"+std::to_string(n.nonzeroEqual)+",\"nonzero_different\":"+std::to_string(n.nonzeroDifferent)+
               ",\"nonzero_output_nonfinite\":"+std::to_string(n.nonzeroOutputNonfinite)+
               ",\"peak_abs_half_x\":"+std::to_string(n.peakAbsHalfX)+",\"peak_abs_half_y\":"+std::to_string(n.peakAbsHalfY);
        }
        s+='}';
        s+=",\"luminance_windows\":{\"state\":"+std::to_string(luminanceState_)+
           ",\"attempts\":"+std::to_string(luminanceAttempts_)+",\"ordinal\":"+std::to_string(luminanceOrdinal_)+
           ",\"buffer_bytes\":"+std::to_string(luminanceOrdinal_?luminanceSize_:0);
        if(luminanceState_==3){
            constexpr char h[]="0123456789abcdef";s+=",\"hex\":\"";
            for(auto v:luminanceWindows_){s+=h[v>>4];s+=h[v&15];}s+='"';
        }
        s+='}';
    }
    if(nativeSplit_&&state_>=2&&route_[2]){
        s+=",\"geometry_inspections\":"+std::to_string(geometryInspections_)+",\"geometry_match_ordinal\":"+std::to_string(matchedGeometryOrdinal_);
        if(geometryMatched_){
            s+=",\"geometry_match_sha256\":\""+std::string(objectShaders[matchedGeometryShader_])+"\"";
            s+=",\"geometry_sampling\":{\"samplers\":[";
            const auto& m=matchedGeometrySampling_;
            auto emit=[&](const auto& rows,UINT mask){
                bool first=true;
                for(UINT i=0;i<rows.size();++i)if(mask&(1u<<i)){
                    if(!first)s+=',';first=false;
                    s+="["+std::to_string(i);
                    for(auto v:rows[i])s+=","+std::to_string(v);
                    s+=']';
                }
            };
            emit(m.samplers,m.samplerMask);s+="],\"textures\":[";
            emit(m.textures,m.textureMask);s+="]}";
        }
        s+=",\"geometry_constant_state\":"+std::to_string(geometryConstantState_)+",\"geometry_constant_copies\":"+std::to_string(geometryConstantCopies_);
        s+=",\"geometry_constant_attempts\":"+std::to_string(geometryConstantAttempts_);
        const auto& b=matchedGeometryBinding_;
        s+=",\"geometry_binding\":{\"result\":"+std::to_string(b.result)+
           ",\"buffer_bytes\":"+std::to_string(b.bytes)+",\"first_constant\":"+std::to_string(b.first)+
           ",\"constant_count\":"+std::to_string(b.count)+"}";
        if(geometryConstantState_==3){
            constexpr char h[]="0123456789abcdef";s+=",\"geometry_constants_hex\":\"";
            for(auto v:geometryConstantBytes_){s+=h[v>>4];s+=h[v&15];}s+='"';
        }
    }
    if(state_==3||(nativeSplit_&&colorState_==3)){
        constexpr const char* keys[]{"depth_hex","motion_hex","color_hex","incoming_motion_hex"};constexpr char hex[]="0123456789abcdef";
        for(unsigned i=0;i<(nativeSplit_?4u:3u);++i){if(nativeSplit_&&((i!=2&&state_!=3)||(i==2&&colorState_!=3)))continue;s+=",\"";s+=keys[i];s+="\":\"";
            for(unsigned j=0;j<9*bytes[i];++j){auto v=pixels_[i][j];s+=hex[v>>4];s+=hex[v&15];}s+='"';}
    }
    // Only a completed route is exported. These are binding observations,
    // not proof of execution, coverage of all commands or last-writer identity.
    if(trackWrites_&&state_>=2&&route_[4]){
        s+=",\"write_leads\":{\"draws\":"+std::to_string(writes_.draws)+
           ",\"dispatches\":"+std::to_string(writes_.dispatches)+
           ",\"depth\":"+std::to_string(writes_.depth)+
           ",\"motion\":"+std::to_string(writes_.motion)+
           ",\"color\":"+std::to_string(writes_.color)+
           ",\"expected_copy\":"+std::to_string(writes_.expectedCopy)+
           ",\"truncated\":"+(writes_.truncated?"true":"false")+"}";
    }
    if(denseState_){
        s+=",\"dense\":{\"state\":"+std::to_string(denseState_);
        if(denseState_==3){
            s+=",\"pixels\":"+std::to_string(denseStats_.pixels)+
               ",\"depth_nonfinite\":"+std::to_string(denseStats_.depthNonfinite)+
               ",\"depth_out_of_range\":"+std::to_string(denseStats_.depthOutOfRange)+
               ",\"depth_zero\":"+std::to_string(denseStats_.depthZero)+
               ",\"motion_nonfinite\":"+std::to_string(denseStats_.motionNonfinite)+
               ",\"motion_zero\":"+std::to_string(denseStats_.motionZero)+
               ",\"motion_half_max\":"+std::to_string(denseStats_.motionHalfMax);
        }
        s+='}';
    }
    return s+"}";
}
}
