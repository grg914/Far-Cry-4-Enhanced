#include "dunia_jitter_draw.hpp"
#ifdef _WIN32
#include <cstring>
#include "../native-runtime/native_geometry_frame.hpp"
#include "../native-runtime/native_upload_mirror.hpp"
#include "../native-runtime/scoped_viewport_jitter.hpp"
namespace fc4 {
HRESULT DuniaJitterDraw::initialize(ID3D11DeviceContext* c,UINT bytes) noexcept {
    if(context_||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||bytes<928||bytes>65536||bytes%16)return E_INVALIDARG;
    ComPtr<ID3D11DeviceContext1> c1;if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return E_NOTIMPL;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    if(!d||d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=bytes;bd.Usage=D3D11_USAGE_DYNAMIC;
    bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    // Reserve both independent camera substitutions before attaching.
    // A failed second allocation leaves the object completely uninitialized.
    ComPtr<ID3D11Buffer> vertexScratch,pixelScratch;
    auto hr=d->CreateBuffer(&bd,nullptr,vertexScratch.GetAddressOf());if(hr!=S_OK)return hr;
    hr=d->CreateBuffer(&bd,nullptr,pixelScratch.GetAddressOf());if(hr!=S_OK)return hr;
    if(!vertexScratch||!pixelScratch||vertexScratch.Get()==pixelScratch.Get())return E_FAIL;
    scratch_=vertexScratch;pixelScratch_=pixelScratch;
    context_=c1;owner_=GetCurrentThreadId();bytes_=bytes;return S_OK;
}
void DuniaJitterDraw::invalidate() noexcept {
    if(owner_!=GetCurrentThreadId()||submitting_)return;
    ready_=false;preparedAudit_={};preparedInterval_=0;pixelScratchEpoch_=0;source_.Reset();vertex_.Reset();pixel_.Reset();depth_.Reset();
}
HRESULT DuniaJitterDraw::prepare(ID3D11Buffer* source,const float* words,UINT bytes,
    ID3D11VertexShader* vs,ID3D11PixelShader* ps,ID3D11DepthStencilView* depth,
    UINT w,UINT h,UINT64 epoch,sl::float2 jitter,bool verified) noexcept {
    if(!context_||owner_!=GetCurrentThreadId()||!ps)return E_INVALIDARG;
    if(submitting_)return E_UNEXPECTED;
    if(!epoch||epoch<=explicitHighWater_||epoch<=epoch_){invalidate();return E_INVALIDARG;}
    const auto hr=prepareCurrent(source,words,bytes,vs,ps,depth,w,h,epoch,jitter,verified);
    if(hr==S_OK)explicitHighWater_=epoch;
    return hr;
}
HRESULT DuniaJitterDraw::prepareCurrent(ID3D11Buffer* source,const float* words,UINT bytes,
    ID3D11VertexShader* vs,ID3D11PixelShader* ps,ID3D11DepthStencilView* depth,
    UINT w,UINT h,UINT64 epoch,sl::float2 jitter,bool verified,bool validateOnly) noexcept {
    if(!context_||owner_!=GetCurrentThreadId())return reject("prepare_owner");
    invalidate();
    if(!verified||!source||!words||!vs||!depth||bytes!=bytes_||!epoch||
       source==scratch_.Get()||source==pixelScratch_.Get())return reject("prepare_contract");
    D3D11_BUFFER_DESC bd{};source->GetDesc(&bd);
    ComPtr<ID3D11Device> sourceDevice,device;source->GetDevice(sourceDevice.GetAddressOf());context_->GetDevice(device.GetAddressOf());
    if(sourceDevice.Get()!=device.Get()||bd.ByteWidth!=bytes_||bd.BindFlags!=D3D11_BIND_CONSTANT_BUFFER||bd.MiscFlags)return reject("source_descriptor");
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};depth->GetDesc(&dd);
    ComPtr<ID3D11Resource> r;depth->GetResource(r.GetAddressOf());ComPtr<ID3D11Texture2D> tex;
    if(dd.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||dd.Texture2D.MipSlice||
       dd.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||!r||FAILED(r.As(&tex)))return reject("depth_view");
    D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);
    if(td.Width!=w||td.Height!=h||td.MipLevels!=1||td.ArraySize!=1||td.SampleDesc.Count!=1||td.SampleDesc.Quality)return reject("depth_extent");
    std::array<float,232> original{},patched{};
    std::memcpy(original.data(),words,sizeof(original));
    if(!projectionMath_.prepare(original,w,h,jitter,patched))return reject("projection_math");
    // Private/native 960-byte uploads must preserve all non-jitter
    // bytes before any scratch Map, even when using cached patch math.
    // Keep the public controlled path's pre-existing allocation contract.
    std::array<float,240> candidate{};
    DuniaPatchAudit proof{};
    if(bytes==sizeof(candidate)){
        std::memcpy(candidate.data(),words,sizeof(candidate));
        std::memcpy(candidate.data(),patched.data(),sizeof(patched));
        proof=auditDuniaUploadPatch(words,candidate.data(),epoch);
        if(!proof.allowed)return reject("projection_patch_invariance");
    }
    if(!validateOnly){
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const auto hr=context_->Map(scratch_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped);
        if(hr!=S_OK)return hr;
        if(!mapped.pData){context_->Unmap(scratch_.Get(),0);return E_FAIL;}
        if(bytes==sizeof(candidate))std::memcpy(mapped.pData,candidate.data(),sizeof(candidate));
        else{
            std::memcpy(mapped.pData,words,bytes_);
            std::memcpy(mapped.pData,patched.data(),sizeof(patched));
        }
        context_->Unmap(scratch_.Get(),0);
    }
    source_=source;vertex_=vs;pixel_=ps;depth_=depth;width_=w;height_=h;epoch_=epoch;jitter_=jitter;
    preparedAudit_=proof;ready_=true;
    return S_OK;
}
HRESULT DuniaJitterDraw::draw(UINT64 epoch,void (*submit)(void*) noexcept,void* user,bool viewportZeroVerified,bool depthOnlyVerified,bool validateOnly) noexcept {
    return drawCurrent(epoch,submit,user,viewportZeroVerified,depthOnlyVerified,validateOnly,nullptr);
}
HRESULT DuniaJitterDraw::drawCurrent(UINT64 epoch,void (*submit)(void*) noexcept,void* user,bool viewportZeroVerified,bool depthOnlyVerified,bool validateOnly,ID3D11Buffer* equivalentPixelSource,ID3D11GeometryShader* expectedGeometry,ID3D11Buffer* pixelReplacement,bool materialPixel,const DomainProof* domainProof,bool coverageOutputProof,UINT materialSlots,bool materialCameraB0,bool materialCompensatedXY,bool materialBeforeSeal) noexcept {
    if(owner_!=GetCurrentThreadId())return E_INVALIDARG;
    if(submitting_)return E_UNEXPECTED;
    if(!ready_||epoch!=epoch_||!submit)return reject("draw_epoch");
    auto* c=context_.Get();
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11GeometryShader> gs;
    c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());
    ComPtr<ID3D11Predicate> pred;BOOL predValue{};c->GetPredication(pred.GetAddressOf(),&predValue);
    if(vs.Get()!=vertex_.Get()||ps.Get()!=pixel_.Get()||depth.Get()!=depth_.Get()||
       gs.Get()!=expectedGeometry||pred)return reject("draw_identity");
    if(domainProof){
        // Exact caller-proven HS/DS identities. For a final GS, they
        // are untouched upstream stages, not the camera substitution target.
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        if(!domainProof->hull||!domainProof->domain||
           domainProof->finalGeometry!=bool(expectedGeometry)||
           
           !viewportZeroVerified||(domainProof->motion?(!ps||depthOnlyVerified||materialPixel):
               materialPixel?(!ps||depthOnlyVerified):(!depthOnlyVerified||bool(ps)!=domainProof->coveragePixel))||
           (domainProof->coveragePixel&&(domainProof->motion||materialPixel||!depthOnlyVerified))||
           hs.Get()!=domainProof->hull||ds.Get()!=domainProof->domain||
           topology!=domainProof->topology||
           topology<D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST||
           topology>D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST)return reject("draw_tessellation");
    }else if(hs||ds)return reject("draw_unexpected_tess");
    if(expectedGeometry&&!viewportZeroVerified)return reject("draw_gs_viewport");
    // Apply the same no-stream-output guard to both VS and GS consumers,
    // regardless of the cached upload generation or preflight phase.
    if(!fc4native::noRasterStreamOutput(c))return reject("draw_stream_output");
    if(coverageOutputProof&&(!depthOnlyVerified||!ps||materialPixel))return reject("draw_coverage_proof");
    if(depthOnlyVerified){
        if(!viewportZeroVerified||!fc4native::depthOnlyRasterState(c,depth.Get(),ps.Get(),coverageOutputProof))return reject("draw_depth_raster");
    }else if(!ps)return reject("draw_missing_ps");
    if(!materialPixel&&(materialSlots||materialCameraB0||materialCompensatedXY||materialBeforeSeal))return reject("draw_material_flags");
    if(materialCompensatedXY&&(!materialCameraB0||
       (pixelReplacement&&(!equivalentPixelSource||pixelReplacement!=pixelScratch_.Get()))))return reject("draw_pixel_replacement");
    if(materialCameraB0&&!fc4native::projectionMaterialCameraBinding(c,equivalentPixelSource?equivalentPixelSource:source_.Get(),materialCompensatedXY))return reject("draw_material_camera");
    if(materialPixel&&(!viewportZeroVerified||depthOnlyVerified||
       !fc4native::projectionMaterialColorCandidate(c,depth.Get(),width_,height_,ps.Get(),materialSlots,nullptr,materialBeforeSeal)))return reject("draw_material_raster");
    const bool patchPixel=!depthOnlyVerified&&(!materialPixel||materialCompensatedXY);
    UINT n=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    c->RSGetViewports(&n,vp);
    if(!n||n>D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE)return reject("draw_viewport_count");
    // The independently checked last raster stage has no viewport-index
    // output. Proof is per draw, never cached by upload.
    for(UINT i=0;i<(viewportZeroVerified?1u:n);++i){
        const auto& v=vp[i];
        const bool full=v.TopLeftX==0&&v.TopLeftY==0&&v.Width==width_&&v.Height==height_&&v.MinDepth==0&&v.MaxDepth==1;
        const bool empty=fc4native::emptyRasterViewport(v);
        // Main viewport must be full; remaining slots must have identical
        // geometry or be unused. Do not touch mixed shadow/atlas extents.
        if(!full&&(!i||!empty))return reject("draw_viewport_extent");
    }
    ComPtr<ID3D11Buffer> vb,pb;UINT vf{},vc{},pf{},pc{};
    if(domainProof&&!domainProof->finalGeometry)c->DSGetConstantBuffers1(0,1,vb.GetAddressOf(),&vf,&vc);
    else if(expectedGeometry)c->GSGetConstantBuffers1(0,1,vb.GetAddressOf(),&vf,&vc);
    else c->VSGetConstantBuffers1(0,1,vb.GetAddressOf(),&vf,&vc);
    if(patchPixel)c->PSGetConstantBuffers1(0,1,pb.GetAddressOf(),&pf,&pc);
    auto* expectedPixel=equivalentPixelSource?equivalentPixelSource:source_.Get();
    if(vb.Get()!=source_.Get()||vf||vc<bytes_/16||(patchPixel&&(pb.Get()!=expectedPixel||pf||pc<bytes_/16)))return reject("draw_cb_range");
    if(validateOnly)return S_OK;
    // No nested preparation, draw or invalidation may mutate the active
    // substitution. The callback remains synchronous and draw-only.
    struct SubmissionScope {bool& active;explicit SubmissionScope(bool& a) noexcept:active(a){active=true;}~SubmissionScope(){active=false;}} scope{submitting_};
    auto* scratch=scratch_.Get();
    if(domainProof&&!domainProof->finalGeometry)c->DSSetConstantBuffers(0,1,&scratch);
    else if(expectedGeometry)c->GSSetConstantBuffers(0,1,&scratch);
    else c->VSSetConstantBuffers(0,1,&scratch);
    if(patchPixel){auto* pixelScratch=pixelReplacement?pixelReplacement:scratch;c->PSSetConstantBuffers(0,1,&pixelScratch);}
    submit(user);
    // Restore the exact retained pre-draw binding, not mutable cache state.
    auto* original=vb.Get();
    if(domainProof&&!domainProof->finalGeometry)c->DSSetConstantBuffers1(0,1,&original,&vf,&vc);
    else if(expectedGeometry)c->GSSetConstantBuffers1(0,1,&original,&vf,&vc);
    else c->VSSetConstantBuffers1(0,1,&original,&vf,&vc);
    if(patchPixel){auto* originalPixel=pb.Get();c->PSSetConstantBuffers1(0,1,&originalPixel,&pf,&pc);}
    return S_OK;
}
HRESULT DuniaJitterDraw::drawFromUpload(ID3D11DeviceContext* c,UploadRead read,ID3D11Buffer* source,
    ID3D11VertexShader* vs,ID3D11PixelShader* ps,ID3D11DepthStencilView* depth,UINT w,UINT h,
    sl::float2 jitter,bool verified,void (*submit)(void*) noexcept,void* user,bool viewportZeroVerified,bool depthOnlyVerified,bool validateOnly,bool allowEquivalentPixelSource,ID3D11GeometryShader* verifiedGeometry,UINT64 frameInterval,bool materialPixel,const DomainProof* domainProof,bool coverageOutputProof,UINT materialSlots,bool materialCameraB0,bool materialCompensatedXY,bool readOnlyMotionColor,bool captureCameraPair,bool materialBeforeSeal) noexcept {
    if(!context_||owner_!=GetCurrentThreadId())return E_INVALIDARG;
    if(submitting_)return E_UNEXPECTED;
    refusal_=nullptr;mismatch_={};cameraPair_.interval=0;patchAudit_={};
    if(!c||!read||!source||!vs||!depth||
       (!ps&&!depthOnlyVerified)||((depthOnlyVerified||verifiedGeometry)&&!viewportZeroVerified)||
       !verified||bytes_!=960||!submit||(materialPixel&&(!allowEquivalentPixelSource||!viewportZeroVerified||depthOnlyVerified)))return reject("upload_contract");
    if(coverageOutputProof&&(!allowEquivalentPixelSource||!depthOnlyVerified||!ps||materialPixel))return reject("upload_coverage");
    if(materialPixel?(!materialSlots||(materialSlots&~0xffu)):(materialSlots!=0||materialCameraB0||materialCompensatedXY||materialBeforeSeal))return reject("upload_material_slots");
    if(materialCompensatedXY&&!materialCameraB0)return reject("upload_material_xy");
    if(materialCameraB0&&!fc4native::projectionMaterialCameraBinding(c,source,materialCompensatedXY,true))return reject("upload_material_camera");
    if(domainProof&&(!domainProof->hull||!domainProof->domain||
       domainProof->finalGeometry!=bool(verifiedGeometry)||!viewportZeroVerified||
       
       (domainProof->motion?(!ps||depthOnlyVerified||materialPixel||!allowEquivalentPixelSource):
        materialPixel?(!ps||depthOnlyVerified):(bool(ps)!=domainProof->coveragePixel||!depthOnlyVerified))||
       (domainProof->coveragePixel&&(domainProof->motion||materialPixel||!depthOnlyVerified||!allowEquivalentPixelSource))))return reject("upload_tessellation");
    ComPtr<IUnknown> actual,expected;
    if(FAILED(c->QueryInterface(IID_PPV_ARGS(actual.GetAddressOf())))||
       FAILED(context_.As(&expected))||actual.Get()!=expected.Get())return reject("upload_context");
    std::array<float,240> words{};UINT64 epoch{};
    if(read(c,source,words.data(),UINT(words.size()),&epoch)!=S_OK||!epoch){invalidate();return reject("upload_freshness");}
    std::array<float,232> original{};
    // Keep the ordinary motion PS patch and independent fresh upload
    // comparison even when its temporal output is not writable.
    if(readOnlyMotionColor&&(!allowEquivalentPixelSource||depthOnlyVerified||materialPixel||
       !fc4native::viewportPassState(c,depth,w,h).lateNativeColorOnly()))return reject("upload_motion_color");
    const bool temporalConsumer=!allowEquivalentPixelSource||(!depthOnlyVerified&&!materialPixel&&!readOnlyMotionColor);
    if(frameInterval){
        std::memcpy(original.data(),words.data(),sizeof(original));
        if(const auto* reason=witness_.drawRefusal(frameInterval,original,w,h,temporalConsumer)){
            mismatch_=witness_.describeMismatch(frameInterval,original,temporalConsumer);
            if(captureCameraPair&&validateOnly&&allowEquivalentPixelSource&&!temporalConsumer&&
               mismatch_.available&&witness_.captureCurrentPair(frameInterval,original,cameraPair_))
                cameraPair_.candidateUpload=epoch;
            return reject(reason);
        }
        if(!allowEquivalentPixelSource&&!witness_.compatibleRasterCamera(frameInterval,original,w,h))
            return reject("frame_camera_strict");
    }
    ComPtr<ID3D11Buffer> equivalentPixel;
    std::array<float,240> pixelWords{};UINT64 pixelEpoch{};
    std::array<float,232> pixelPatched{};bool splitPixel=false;
    // Motion requires equivalent camera decoder inputs. A compensated
    // material needs only the native viewport and pixel offset baseline.
    // Reflected invariant materials keep their original PS allocation.
    const bool patchPixel=!depthOnlyVerified&&(!materialPixel||materialCompensatedXY);
    if(materialCameraB0||(!depthOnlyVerified&&!materialPixel&&allowEquivalentPixelSource)){
        ComPtr<ID3D11Buffer> boundPixel;UINT first{},range{};
        context_->PSGetConstantBuffers1(0,1,boundPixel.GetAddressOf(),&first,&range);
        if(!boundPixel||first||range<(patchPixel?bytes_/16:58u))return reject("pixel_cb_range");
        if(boundPixel.Get()!=source){
            D3D11_BUFFER_DESC bd{};boundPixel->GetDesc(&bd);
            ComPtr<ID3D11Device> pd,cd;boundPixel->GetDevice(pd.GetAddressOf());context_->GetDevice(cd.GetAddressOf());
            // Both full Map/Unmap and full UpdateSubresource uploads
            // use the same mirror contract. Neither descriptor proves freshness.
            if(!allowEquivalentPixelSource||pd.Get()!=cd.Get()||boundPixel.Get()==scratch_.Get()||boundPixel.Get()==pixelScratch_.Get()||
               !fc4native::nativeUploadDescriptor(bd,bytes_,true))return reject("pixel_descriptor");
            // Keep the fresh full-upload requirement for every distinct b0.
            // An invariant PS keeps its original allocation. A compensated
            // material has immutable offset-only field-use proof; a real
            // motion consumer retains the complete decoder comparison.
            if(read(c,boundPixel.Get(),pixelWords.data(),UINT(pixelWords.size()),&pixelEpoch)!=S_OK||!pixelEpoch)return reject("pixel_freshness");
            splitPixel=patchPixel&&std::memcmp(words.data(),pixelWords.data(),sizeof(words))!=0;
            if(splitPixel){
                std::array<float,232> vertexOriginal{},pixelOriginal{};
                std::memcpy(vertexOriginal.data(),words.data(),sizeof(vertexOriginal));
                std::memcpy(pixelOriginal.data(),pixelWords.data(),sizeof(pixelOriginal));
                if(materialCompensatedXY){
                    // Reflection excludes the patched projection rows.
                    // Only the two proven screen-subtraction words change.
                    if(!prepareDuniaMaterialPixelOffsets(vertexOriginal,pixelOriginal,w,h,jitter,pixelPatched))
                        return reject("pixel_material_offset_match");
                }else{
                    // The archived motion path retains exact decoder/patch
                    // equality and full projection validation.
                    DuniaProjectionWitness sameCamera;
                    sameCamera.record(1,vertexOriginal);
                    if(!sameCamera.matches(1,pixelOriginal)||
                       !projectionMath_.prepare(pixelOriginal,w,h,jitter,pixelPatched))return reject("pixel_camera_match");
                }
            }
            equivalentPixel=boundPixel;
        }
    }
    std::array<float,240> pixelCandidate{};
    if(splitPixel&&patchPixel){
        std::memcpy(pixelCandidate.data(),pixelWords.data(),sizeof(pixelWords));
        std::memcpy(pixelCandidate.data(),pixelPatched.data(),sizeof(pixelPatched));
        if(!auditDuniaUploadPatch(pixelWords.data(),pixelCandidate.data(),pixelEpoch,materialCompensatedXY).allowed)
            return reject("pixel_patch_invariance");
    }
    if(validateOnly){
        // No scratch upload, binding changes or callback. Discard temporary
        // state so even the same fresh upload must really prepare next time.
        const auto prepared=prepareCurrent(source,words.data(),960,vs,ps,depth,w,h,epoch,jitter,true,true);
        const auto hr=prepared==S_OK?drawCurrent(epoch,submit,user,viewportZeroVerified,depthOnlyVerified,true,equivalentPixel.Get(),verifiedGeometry,nullptr,materialPixel,domainProof,coverageOutputProof,materialSlots,materialCameraB0,materialCompensatedXY,materialBeforeSeal):prepared;
        if(hr==S_OK)patchAudit_=preparedAudit_;
        invalidate();epoch_=0;
        if(hr==S_OK&&frameInterval)witness_.recordDraw(frameInterval,original,temporalConsumer);
        return hr;
    }
    if(epoch==epoch_){
        // A reused generation cannot silently change its raster identity.
        if(!ready_||source_.Get()!=source||depth_.Get()!=depth||width_!=w||height_!=h||
           !preparedAudit_.allowed||preparedAudit_.epoch!=epoch)
            return reject("upload_epoch_reuse");
        if(jitter_.x!=jitter.x||jitter_.y!=jitter.y){
            // Upload generations identify CPU bytes, not render intervals.
            // Only a strictly newer private interval may request a new
            // offset for the same generation. Rebuild and audit from the
            // fresh mirror, never use the old scratch for a changed offset.
            if(!allowEquivalentPixelSource||!preparedInterval_||frameInterval<=preparedInterval_)
                return reject("upload_epoch_reuse");
            const auto hr=prepareCurrent(source,words.data(),960,vs,ps,depth,w,h,epoch,jitter,true);
            if(hr!=S_OK)return hr;
        }else{
            // Freshness is checked above for this exact source on every call.
            // Upload serials order writes, not the subsequent draw order.
            vertex_=vs;pixel_=ps;
        }
    }else{
        // A different still-current source can have an older serial. Rebuild
        // from its fresh mirror bytes; do not relax explicit prepare().
        const auto hr=prepareCurrent(source,words.data(),960,vs,ps,depth,w,h,epoch,jitter,true);
        if(hr!=S_OK)return hr;
    }
    // Associate even a reused payload with the current private interval
    // before submission; a failed draw cannot authorize an offset change
    // within that same interval. Explicit/interval-less callers stay strict.
    preparedInterval_=allowEquivalentPixelSource?frameInterval:0;
    // The second scratch was reserved atomically at initialize().
    // All validation and uploads precede binding changes or submission.
    if(splitPixel&&patchPixel){
        if(!pixelScratch_)return E_UNEXPECTED;
        if(pixelScratchEpoch_!=pixelEpoch||pixelScratchJitter_.x!=jitter.x||pixelScratchJitter_.y!=jitter.y||
           pixelScratchMaterialXY_!=materialCompensatedXY){
            pixelScratchEpoch_=0;
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const auto hr=context_->Map(pixelScratch_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped);
            if(hr!=S_OK)return hr;
            if(!mapped.pData){context_->Unmap(pixelScratch_.Get(),0);return E_FAIL;}
            std::memcpy(mapped.pData,pixelCandidate.data(),sizeof(pixelCandidate));
            context_->Unmap(pixelScratch_.Get(),0);
            pixelScratchEpoch_=pixelEpoch;pixelScratchJitter_=jitter;pixelScratchMaterialXY_=materialCompensatedXY;
        }
    }
    const auto hr=drawCurrent(epoch,submit,user,viewportZeroVerified,depthOnlyVerified,false,equivalentPixel.Get(),verifiedGeometry,splitPixel&&patchPixel?pixelScratch_.Get():nullptr,materialPixel,domainProof,coverageOutputProof,materialSlots,materialCameraB0,materialCompensatedXY,materialBeforeSeal);
    if(hr==S_OK){
        patchAudit_=preparedAudit_;
        if(frameInterval)witness_.recordDraw(frameInterval,original,temporalConsumer);
    }
    return hr;
}
HRESULT WINAPI DuniaNativeJitterBinding::apply(void* u,const FC4NativeGeometryDraw* info,
    FC4NativeGeometrySubmit submit,void* submitUser) noexcept {
    auto* binding=static_cast<DuniaNativeJitterBinding*>(u);
    if(binding){binding->refusal=nullptr;binding->readOnlyMotionColor=false;binding->materialBeforeSeal=false;}
    auto reject=[&](const char* reason) noexcept {if(binding)binding->refusal=reason;return E_INVALIDARG;};
    if(!binding||!binding->draw||!binding->read||!binding->policy||!info||!submit||
       !info->interval||!info->ordinal||!info->elements||!info->instances)return reject("binding_contract");
    // The appended geometry pointer is read only for private GS classes.
    // Depth-only and motion-producing policies must never be confused.
    ID3D11GeometryShader* geometry=nullptr;
    const bool tessGeometryDepth=info->vertexClass==12;
    const bool tessGeometryMaterial=info->vertexClass==13;
    const bool tessGeometryMotion=info->vertexClass==14;
    const bool tessGeometry=tessGeometryDepth||tessGeometryMaterial||tessGeometryMotion;
    if(info->vertexClass==4||info->vertexClass==5||info->vertexClass==11||tessGeometry){
        if(!binding->allowEquivalentPixelSource||!info->geometry||info->viewportZeroVerified!=TRUE||
           ((info->vertexClass==4||tessGeometryDepth)?info->depthOnlyVerified!=TRUE:info->depthOnlyVerified!=FALSE||!info->pixel))return reject("binding_geometry");
        geometry=info->geometry;
    }
    // The appended DS/HS fields are read only for the private class.
    // Do not reinterpret a viewport proof as a projection proof.
    DuniaJitterDraw::DomainProof domain{};
    const bool domainDepth=info->vertexClass==8;
    const bool domainMaterial=info->vertexClass==9;
    const bool domainMotion=info->vertexClass==10;
    if(domainDepth||domainMaterial||domainMotion||tessGeometry){
        if(!binding->allowEquivalentPixelSource||bool(info->geometry)!=tessGeometry||
           info->viewportZeroVerified!=TRUE||
           ((domainDepth||tessGeometryDepth)?
              (info->depthOnlyVerified!=TRUE||
               (info->projectionCoveragePixel!=FALSE&&info->projectionCoveragePixel!=TRUE)||
               bool(info->pixel)!=(info->projectionCoveragePixel==TRUE)||
               (info->pixel&&(!info->pixelSha256[0]||info->pixelSha256[64]))):
              (!info->pixel||info->depthOnlyVerified!=FALSE))||
           !info->projectionHull||!info->projectionDomain||
           info->projectionTopology<D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST||
           info->projectionTopology>D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST)return reject("binding_tessellation");
        domain={info->projectionHull,info->projectionDomain,info->projectionTopology,domainMotion||tessGeometryMotion,tessGeometry,
            (domainDepth||tessGeometryDepth)&&info->projectionCoveragePixel==TRUE};
    }
    // Appended proof is only read on the explicit private depth path.
    const bool privateDepth=binding->allowEquivalentPixelSource&&info->depthOnlyVerified==TRUE;
    if(privateDepth&&((info->projectionCoveragePixel!=FALSE&&info->projectionCoveragePixel!=TRUE)||
       (info->projectionCoveragePixel&&(!info->pixel||!info->pixelSha256[0]||info->pixelSha256[64]))))return reject("binding_coverage");
    const bool coverageOutputProof=privateDepth&&info->projectionCoveragePixel==TRUE;
    const bool materialPixel=info->vertexClass==7||info->vertexClass==11||domainMaterial||tessGeometryMaterial;
    if(!materialPixel&&info->projectionMaterialCompensatedXY)return reject("binding_material_xy");
    // Structural candidacy permits pre-seal depth; only the independent
    // synchronous policy may grant that phase-specific authority.
    if(materialPixel&&(!binding->allowEquivalentPixelSource||!fc4native::projectionMaterialPair(*info,true)))return reject("binding_material_pair");
    sl::float2 offset{};
    const auto policyStatus=binding->policy(binding->user,info,&offset);
    const bool readOnlyMotionColor=binding->readOnlyMotionColor;
    binding->readOnlyMotionColor=false;
    const bool materialBeforeSeal=binding->materialBeforeSeal;
    binding->materialBeforeSeal=false;
    if(policyStatus!=S_OK){binding->refusal="host_policy";return S_FALSE;}
    if((materialBeforeSeal&&!materialPixel)||(materialPixel&&!fc4native::projectionMaterialPair(*info,materialBeforeSeal)))return reject("binding_material_phase");
    if(readOnlyMotionColor&&(!binding->allowEquivalentPixelSource||privateDepth||materialPixel||
       !fc4native::projectionMotionColorCandidate(*info)))return reject("binding_motion_color");
    if(info->fixedJitter&&(offset.x!=info->jitter[0]||offset.y!=info->jitter[1]))return reject("binding_fixed_jitter");
    return binding->draw->drawFromUpload(info->context,binding->read,info->source,info->vertex,
        info->pixel,info->depth,info->width,info->height,offset,true,submit,submitUser,info->viewportZeroVerified==TRUE,info->depthOnlyVerified==TRUE,info->preflightOnly==TRUE,binding->allowEquivalentPixelSource,geometry,info->interval,materialPixel,(domainDepth||domainMaterial||domainMotion||tessGeometry)?&domain:nullptr,coverageOutputProof,materialPixel?info->projectionMaterialSlots:0u,materialPixel&&info->projectionMaterialCameraB0==TRUE,materialPixel&&info->projectionMaterialCompensatedXY==TRUE,readOnlyMotionColor,binding->captureCameraPair,materialBeforeSeal);
}
}
#endif
