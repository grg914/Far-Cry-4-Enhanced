#include "frame_surface_probe.hpp"
#include "native_active_queries.hpp"
#include "native_geometry_warmup.hpp"
#include "private_permissive_policy.hpp"
#include "native_publication_gate.hpp"
#include "deferred_native_activation.hpp"
#include "private_terminal_passthrough.hpp"
#include "native_geometry_frame.hpp"
#include <vector>
#include <d3dcompiler.h>
#include <cstring>
#include <limits>
#include <cstdio>
using Microsoft::WRL::ComPtr;
using P=fc4native::FrameSurfaceProbe;
struct Tex {ComPtr<ID3D11Texture2D> t;ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11UnorderedAccessView> uav;};
bool make(ID3D11Device* d,Tex& t,DXGI_FORMAT base,DXGI_FORMAT view,UINT flags,UINT stride,UINT64 word,UINT w=128,UINT h=72){
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Format=base;td.BindFlags=flags;
    std::vector<unsigned char> data(w*h*stride);
    for(unsigned i=0;i<w*h;++i)for(unsigned j=0;j<stride;++j)data[i*stride+j]=static_cast<unsigned char>(word>>(j*8));
    D3D11_SUBRESOURCE_DATA init{data.data(),w*stride,0};
    if(FAILED(d->CreateTexture2D(&td,&init,t.t.GetAddressOf())))return false;
    if(flags&D3D11_BIND_SHADER_RESOURCE){D3D11_SHADER_RESOURCE_VIEW_DESC v{};v.Format=view;v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;v.Texture2D.MipLevels=1;if(FAILED(d->CreateShaderResourceView(t.t.Get(),&v,t.srv.GetAddressOf())))return false;}
    if(flags&D3D11_BIND_RENDER_TARGET){D3D11_RENDER_TARGET_VIEW_DESC v{};v.Format=view;v.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;if(FAILED(d->CreateRenderTargetView(t.t.Get(),&v,t.rtv.GetAddressOf())))return false;}
    if(flags&D3D11_BIND_UNORDERED_ACCESS){D3D11_UNORDERED_ACCESS_VIEW_DESC v{};v.Format=view;v.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;if(FAILED(d->CreateUnorderedAccessView(t.t.Get(),&v,t.uav.GetAddressOf())))return false;}
    return true;
}
struct LiveCheck {
    ID3D11UnorderedAccessView* depth{};
    ID3D11ShaderResourceView* motion{},*color{};
    ID3D11RenderTargetView* sdr{},*luma{};
    UINT capture{},compose{},cancel{},refresh{};UINT64 interval{};
    bool allowDepthRefresh{};ComPtr<ID3D11Resource> refreshedDepth;
    bool accept=true,valid=true,evaluateOnly=false,privateCompose=false,corruptRestore=false,submittedCancelled=false;
    ID3D11ShaderResourceView* privateSrv{};
    static HRESULT WINAPI privateColor(void* user,UINT64 frame,ID3D11ShaderResourceView** out) noexcept {
        auto& x=*static_cast<LiveCheck*>(user);
        if(!out||*out||frame!=x.interval||!x.privateSrv)return E_INVALIDARG;
        *out=x.privateSrv;(*out)->AddRef();return S_OK;
    }
    UINT matrices{},cameras{};
    bool selectCamera{};
    unsigned selectedCameras{};
    static HRESULT WINAPI camera(void* user,UINT64 interval,const float* words) noexcept {
        auto& x=*static_cast<LiveCheck*>(user);++x.cameras;
        x.valid=x.valid&&x.interval==interval&&words&&words[208]==128.f&&words[209]==72.f;
        if(x.selectCamera){
            if(!x.valid||!x.matrices)return E_FAIL;
            if(words[36]!=2.f)return S_FALSE;
            ++x.selectedCameras;
        }
        return x.valid?S_OK:E_FAIL;
    }
    static HRESULT WINAPI matrix(void* user,UINT64 interval,const float* words) noexcept {
        auto& x=*static_cast<LiveCheck*>(user);++x.matrices;
        x.valid=x.valid&&x.interval==interval&&words&&words[0]==1.f&&words[15]==2.f;
        return x.valid?S_OK:E_FAIL;
    }
    static HRESULT WINAPI early(void* user,ID3D11DeviceContext*,UINT64 frame,ID3D11UnorderedAccessView* d,ID3D11ShaderResourceView* m) noexcept {
        auto& x=*static_cast<LiveCheck*>(user);
        if(!m&&x.allowDepthRefresh){
            if(!d||d==x.depth||x.interval!=frame||x.refresh)return E_INVALIDARG;
            ++x.refresh;d->GetResource(x.refreshedDepth.GetAddressOf());return x.refreshedDepth?S_OK:E_FAIL;
        }
        ++x.capture;x.interval=frame;
        x.valid=x.valid&&x.depth==d&&x.motion==m;return x.valid?S_OK:E_FAIL;
    }
    static HRESULT WINAPI late(void* user,ID3D11DeviceContext* ctx,UINT64 frame,ID3D11ShaderResourceView* color,
        ID3D11RenderTargetView* sdr,ID3D11RenderTargetView* luma) noexcept {
        auto& x=*static_cast<LiveCheck*>(user);++x.compose;
        x.valid=x.valid&&x.interval==frame&&x.color==color&&x.sdr==sdr&&x.luma==luma;
        if(x.corruptRestore){ID3D11ShaderResourceView* empty=nullptr;ctx->PSSetShaderResources(0,1,&empty);}
        return x.valid&&x.accept?(x.submittedCancelled?FC4_NATIVE_SUBMITTED_CANCELLED:x.privateCompose?FC4_NATIVE_PRIVATE_COMPOSED:x.evaluateOnly?FC4_NATIVE_EVALUATED:S_OK):E_FAIL;
    }
    static void WINAPI clear(void* user) noexcept {++static_cast<LiveCheck*>(user)->cancel;}
};
int run(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    Tex input,depth,motion,corrected,color,wrong,sdr;
    constexpr UINT srv=D3D11_BIND_SHADER_RESOURCE,rt=D3D11_BIND_RENDER_TARGET;
    if(!make(d.Get(),input,DXGI_FORMAT_R32G8X24_TYPELESS,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,srv|D3D11_BIND_DEPTH_STENCIL,8,0x3f000000)||
       !make(d.Get(),depth,DXGI_FORMAT_R32_TYPELESS,DXGI_FORMAT_R32_FLOAT,srv|D3D11_BIND_UNORDERED_ACCESS,4,0x3f000000)||
       !make(d.Get(),motion,DXGI_FORMAT_R16G16_TYPELESS,DXGI_FORMAT_R16G16_FLOAT,srv|rt,4,0x3800b400)||
       !make(d.Get(),corrected,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16_FLOAT,srv|rt,4,0x3800b400)||
       !make(d.Get(),color,DXGI_FORMAT_R16G16B16A16_TYPELESS,DXGI_FORMAT_R16G16B16A16_FLOAT,srv,8,0x3c00400038003400ull)||
       !make(d.Get(),wrong,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,srv,8,0)||
       !make(d.Get(),sdr,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0))return 2;
    // Inject anomalies away from the 3x3 sample coordinates.
    D3D11_BOX box{0,0,0,3,1,1};
    const UINT z[]{0x7fc00000,0x40000000,0x80000000};
    const UINT mv[]{0x3c007c00,0x80000000,0x3c007bff};
    c->UpdateSubresource(depth.t.Get(),0,&box,z,sizeof(z),0);
    c->UpdateSubresource(motion.t.Get(),0,&box,mv,sizeof(mv),0);
    P p;if(FAILED(p.arm(c.Get(),128,72,true)))return 3;
    auto cs=[&](UINT64 ordinal){
        c->ClearState();auto* in=input.srv.Get();auto* u=depth.uav.Get();c->CSSetShaderResources(0,1,&in);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
        p.depth(c.Get(),P::depthShader,ordinal,8,5,1);
        c->ClearState();
    };
    auto pixels=[&](UINT64 base,bool bad){
        auto* r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);ID3D11ShaderResourceView* inputs[]{input.srv.Get(),motion.srv.Get()};c->PSSetShaderResources(0,2,inputs);
        p.observeWrites(c.Get(),base+1,false);
        p.pixel(c.Get(),P::motionShader,base+1);c->ClearState();
        r=motion.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);auto* in=corrected.srv.Get();c->PSSetShaderResources(0,1,&in);
        p.observeWrites(c.Get(),base+2,false);
        p.pixel(c.Get(),P::copyShader,base+2);c->ClearState();
        // Observe candidate output bindings without issuing an actual write.
        auto* u=depth.uav.Get();c->CSSetUnorderedAccessViews(3,1,&u,nullptr);
        p.observeWrites(c.Get(),base+3,true);c->ClearState();
        r=motion.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);
        p.observeWrites(c.Get(),base+4,false);c->ClearState();
        ID3D11ShaderResourceView* anchor[]{color.srv.Get(),motion.srv.Get()};c->PSSetShaderResources(0,2,anchor);
        p.observeWrites(c.Get(),base+20,false);
        p.pixel(c.Get(),P::anchorShader,base+20);c->ClearState();
        in=bad?wrong.srv.Get():color.srv.Get();r=sdr.rtv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(1,&r,nullptr);
        p.observeWrites(c.Get(),base+30,false);
        p.pixel(c.Get(),P::composeShader,base+30);c->ClearState();
    };
    cs(10);pixels(10,true);if(p.json().find("\"rejections\":1")==std::string::npos)return 4;
    cs(100);p.boundary();pixels(100,false);if(p.json().find("\"state\":1")==std::string::npos)return 5;
    // Seven rejected/expired attempts must not retire the eighth before
    // its accepted route can finish.
    for(unsigned i=0;i<5;++i)p.depth(c.Get(),P::depthShader,150+i,0,0,0);
    if(!p.wantsDepth())return 950;
    cs(200);if(p.wantsDepth()||!p.wantsPixel())return 951;
    pixels(200,false);c->Flush();
    for(unsigned i=0;i<2000;++i){p.poll();if(p.json().find("\"dense\":{\"state\":3")!=std::string::npos)break;Sleep(1);}
    auto json=p.json();std::string depthHex,motionHex,colorHex;
    for(unsigned i=0;i<9;++i){depthHex+="0000003f";motionHex+="00b40038";colorHex+="003400380040003c";}
    if(json.find("\"state\":3")==std::string::npos||json.find("\"ordinals\":[200,201,202,220,230]")==std::string::npos||
       json.find(depthHex)==std::string::npos||json.find(motionHex)==std::string::npos||json.find(colorHex)==std::string::npos)return 6;
    if(json.find("\"dense\":{\"state\":3,\"pixels\":9216,\"depth_nonfinite\":1,\"depth_out_of_range\":1,\"depth_zero\":1,\"motion_nonfinite\":1,\"motion_zero\":1,\"motion_half_max\":1}")==std::string::npos)return 7;
    if(json.find("\"write_leads\":{\"draws\":5,\"dispatches\":1,\"depth\":1,\"motion\":1,\"color\":0,\"expected_copy\":1,\"truncated\":false}")==std::string::npos)return 10;
    // Failed one-shot probes retire their dense staging even when no
    // completion event was submitted. Split color observation is separate.
    for(unsigned mode=0;mode<2;++mode){
        P exhausted;
        if(FAILED(exhausted.arm(c.Get(),128,72,mode==0,mode==1)))return 952;
        for(unsigned i=0;i<7;++i)exhausted.depth(c.Get(),P::depthShader,300+i,0,0,0);
        if(!exhausted.wantsDepth()||exhausted.json().find("\"state\":1")!=1)return 953;
        exhausted.depth(c.Get(),P::depthShader,307,0,0,0);
        const auto failed=exhausted.json();
        if(exhausted.wantsDepth()||exhausted.wantsPixel()!=(mode==1)||
           failed.find("\"state\":4")!=1||
           failed.find(mode?"\"native_motion_pair\":{\"state\":4}":"\"dense\":{\"state\":4}")==std::string::npos)return 954;
        exhausted.boundary();
        if(exhausted.wantsDepth()||exhausted.json().find("\"attempts\":8")==std::string::npos)return 955;
    }
    P expired;
    if(FAILED(expired.arm(c.Get(),128,72,true)))return 956;
    for(unsigned i=0;i<7;++i)expired.depth(c.Get(),P::depthShader,320+i,0,0,0);
    c->ClearState();auto* expiredIn=input.srv.Get();auto* expiredUav=depth.uav.Get();
    c->CSSetShaderResources(0,1,&expiredIn);c->CSSetUnorderedAccessViews(0,1,&expiredUav,nullptr);
    expired.depth(c.Get(),P::depthShader,330,8,5,1);c->ClearState();
    if(expired.wantsDepth()||!expired.wantsPixel())return 957;
    expired.boundary();
    if(expired.wantsPixel()||expired.json().find("\"dense\":{\"state\":4}")==std::string::npos)return 958;
    P bounded;
    if(FAILED(bounded.arm(c.Get(),4096,4096,true))||
       bounded.json().find("\"dense\":{\"state\":4}")==std::string::npos)return 8;
    P defaultProbe;
    if(FAILED(defaultProbe.arm(c.Get(),128,72))||
       defaultProbe.json().find("\"dense\"")!=std::string::npos)return 9;
    P split;
    if(FAILED(split.arm(c.Get(),128,72,false,true)))return 11;
    c->ClearState();auto* dep=input.srv.Get();auto* u=depth.uav.Get();c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    split.depth(c.Get(),P::depthShader,400,8,5,1);c->ClearState();split.boundary();
    const FLOAT incomingColor[]{.25f,.125f,0,0};c->ClearRenderTargetView(motion.rtv.Get(),incomingColor);
    D3D11_BOX pairBox{0,0,0,5,1,1};
    const UINT incomingWords[]{0x30003400,0x80000000,0x3c007c00,0x30003400,0x80003400};
    const UINT correctedWords[]{0x30003400,0,0,0x7c003400,0x00003400};
    c->UpdateSubresource(motion.t.Get(),0,&pairBox,incomingWords,sizeof(incomingWords),0);
    c->UpdateSubresource(corrected.t.Get(),0,&pairBox,correctedWords,sizeof(correctedWords),0);
    std::array<float,256> cbWords{};cbWords[208]=128.f;cbWords[209]=72.f;cbWords[210]=1.f/128;cbWords[211]=1.f/72;cbWords[212]=.25f;cbWords[213]=-.125f;
    D3D11_BUFFER_DESC cbDesc{};cbDesc.ByteWidth=1024;cbDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA cbData{cbWords.data(),0,0};ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&cbDesc,&cbData,cb.GetAddressOf())))return 14;
    auto* cbRaw=cb.Get();
    ID3D11RenderTargetView* mrt[5]{};mrt[4]=motion.rtv.Get();c->OMSetRenderTargets(5,mrt,nullptr);
    // First eligible geometry draw has no b0. A different motion target
    // cannot replace it even with valid constants. A same-target retry can.
    split.observeGeometry(c.Get(),"597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55",497);
    c->PSSetConstantBuffers(0,1,&cbRaw);mrt[4]=corrected.rtv.Get();c->OMSetRenderTargets(5,mrt,nullptr);
    split.observeGeometry(c.Get(),"597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55",498);
    mrt[4]=motion.rtv.Get();c->OMSetRenderTargets(5,mrt,nullptr);
    D3D11_SAMPLER_DESC sampling{};sampling.Filter=D3D11_FILTER_ANISOTROPIC;
    sampling.AddressU=sampling.AddressV=sampling.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    sampling.MaxAnisotropy=8;sampling.MipLODBias=-.5f;sampling.MinLOD=0;sampling.MaxLOD=4;
    sampling.ComparisonFunc=D3D11_COMPARISON_NEVER;
    ComPtr<ID3D11SamplerState> sampler;
    if(FAILED(d->CreateSamplerState(&sampling,sampler.GetAddressOf())))return 28;
    auto* samplerRaw=sampler.Get();c->PSSetSamplers(3,1,&samplerRaw);
    auto* material=color.srv.Get();c->PSSetShaderResources(7,1,&material);
    split.observeGeometry(c.Get(),"3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449",499);c->ClearState();
    c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);split.depth(c.Get(),P::depthShader,500,8,5,1);c->ClearState();
    std::array<float,28> matrixWords{};matrixWords[0]=1.f;matrixWords[15]=2.f;
    D3D11_BUFFER_DESC matrixDesc{};matrixDesc.ByteWidth=112;matrixDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA matrixData{matrixWords.data(),0,0};ComPtr<ID3D11Buffer> matrix;
    if(FAILED(d->CreateBuffer(&matrixDesc,&matrixData,matrix.GetAddressOf())))return 19;
    auto* matrixRaw=matrix.Get();c->PSSetConstantBuffers(0,1,&matrixRaw);
    auto* r=corrected.rtv.Get();ID3D11ShaderResourceView* srcs[]{input.srv.Get(),motion.srv.Get()};c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);split.pixel(c.Get(),P::motionShader,501);c->ClearState();
    if(!split.nativeMatrixAt(501)||split.matrixJson().find("\"command_ordinal\":0")==std::string::npos)return 20;
    r=motion.rtv.Get();auto* in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);split.pixel(c.Get(),P::copyShader,502);c->ClearState();
    c->PSSetConstantBuffers(0,1,&cbRaw);split.pixel(c.Get(),P::bloomShader,503);c->ClearState();
    split.boundary();
    // Prior interval's raw windows must not leak into this compose.
    cbWords[64]=.5f;cbWords[80]=2.f;c->UpdateSubresource(cb.Get(),0,nullptr,cbWords.data(),0,0);
    c->PSSetConstantBuffers(0,1,&cbRaw);split.pixel(c.Get(),P::bloomShader,899);c->ClearState();
    // No anchor, and deliberately a different observed interval for color.
    in=color.srv.Get();r=sdr.rtv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(1,&r,nullptr);split.pixel(c.Get(),P::composeShader,900);c->ClearState();c->Flush();
    for(unsigned i=0;i<2000;++i){split.poll();auto j=split.json();if(j.find("\"state\":3")!=std::string::npos&&j.find("\"color_state\":3")!=std::string::npos&&j.find("\"geometry_constant_state\":3")!=std::string::npos&&j.find("\"native_motion_pair\":{\"state\":3")!=std::string::npos&&split.matrixJson().find("\"state\":3")!=std::string::npos&&j.find("\"luminance_windows\":{\"state\":3")!=std::string::npos)break;Sleep(1);}
    auto j=split.json();if(j.find("\"ordinals\":[500,501,502,0,0]")==std::string::npos||j.find("\"expired\":1")==std::string::npos||j.find("\"color_ordinal\":900")==std::string::npos||j.find(depthHex)==std::string::npos||j.find(motionHex)==std::string::npos||j.find(colorHex)==std::string::npos)return 12;
    if(j.find("\"pair_interval\":2,\"color_interval\":3")==std::string::npos)return 16;
    if(j.find("\"native_motion_pair\":{\"state\":3,\"pixels\":9216,\"input_nonfinite\":1,\"input_zero\":1,\"input_nonzero\":9214,\"nonzero_equal\":2,\"nonzero_different\":9211,\"nonzero_output_nonfinite\":1,\"peak_abs_half_x\":13312,\"peak_abs_half_y\":12288}")==std::string::npos)return 27;
    if(j.find("\"luminance_windows\":{\"state\":3,\"attempts\":2,\"ordinal\":899,\"buffer_bytes\":1024,\"hex\":\"0000003f00000000000000000000000000000040000000000000000000000000\"")==std::string::npos)return 24;
    std::string incomingHex;for(unsigned i=0;i<9;++i)incomingHex+="00340030";
    if(j.find("\"geometry_match_ordinal\":499")==std::string::npos||j.find("\"incoming_motion_hex\":\""+incomingHex+"\"")==std::string::npos)return 13;
    if(j.find("\"geometry_sampling\":{\"samplers\":[[3,85,8,1,1,1,3204448256,0,1082130432]],\"textures\":[[7,128,72,1,10,0,1]]}")==std::string::npos)return 29;
    if(j.find("\"geometry_constant_state\":3")==std::string::npos||
       j.find("\"geometry_constant_copies\":1")==std::string::npos||
       j.find("\"geometry_constant_attempts\":2")==std::string::npos||
       j.find("\"geometry_match_sha256\":\"3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449\"")==std::string::npos||
       j.find("\"geometry_binding\":{\"result\":1,\"buffer_bytes\":1024,\"first_constant\":0,")==std::string::npos||
       j.find("\"geometry_constants_hex\":\"00000043000090420000003c398e633c0000803e000000be\"")==std::string::npos)return 15;
    std::string matrixHex="0000803f";for(unsigned i=1;i<15;++i)matrixHex+="00000000";matrixHex+="00000040";
    auto matrixReport=split.matrixJson();
    if(matrixReport.find("\"state\":3,\"command_ordinal\":501,\"buffer_bytes\":112")==std::string::npos||
       matrixReport.find(matrixHex)==std::string::npos)return 21;
    // Rejection and internal route cleanup must not create a new interval.
    P together;if(FAILED(together.arm(c.Get(),128,72,false,true)))return 17;
    c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    together.depth(c.Get(),P::depthShader,990,8,5,1);c->ClearState();
    c->PSSetConstantBuffers(0,1,&matrixRaw);r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
    together.pixel(c.Get(),P::motionShader,991);c->ClearState();
    together.pixel(c.Get(),P::copyShader,993); // rejected: no adjacent copy
    if(together.matrixJson().find("\"command_ordinal\":0")==std::string::npos)return 22;
    c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    together.depth(c.Get(),P::depthShader,1000,7,5,1);
    c->ClearState();
    // Exact shader/RTV without PS b0: preserve the matched failure reason.
    c->OMSetRenderTargets(5,mrt,nullptr);
    together.observeGeometry(c.Get(),"597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55",1000);c->ClearState();
    c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    together.depth(c.Get(),P::depthShader,1001,8,5,1);c->ClearState();
    r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
    together.pixel(c.Get(),P::motionShader,1002);c->ClearState();
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    together.pixel(c.Get(),P::copyShader,1003);c->ClearState();
    in=color.srv.Get();r=sdr.rtv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(1,&r,nullptr);
    together.pixel(c.Get(),P::composeShader,1010);c->ClearState();
    if(together.json().find("\"pair_interval\":1,\"color_interval\":1")==std::string::npos)return 18;
    if(together.matrixJson().find("\"state\":4,\"command_ordinal\":0,\"buffer_bytes\":0")==std::string::npos)return 23;
    if(together.json().find("\"luminance_windows\":{\"state\":4,\"attempts\":0,\"ordinal\":0,\"buffer_bytes\":0}")==std::string::npos)return 25;
    if(together.json().find("\"geometry_binding\":{\"result\":2,\"buffer_bytes\":0,\"first_constant\":0,\"constant_count\":0}")==std::string::npos)return 26;
    // The existing native AA-off route now feeds actual borrowed views
    // directly to a host, without diagnostic staging allocations.
    Tex luma;if(!make(d.Get(),luma,DXGI_FORMAT_R8_UNORM,DXGI_FORMAT_R8_UNORM,rt,1,0))return 30;
    LiveCheck x;x.depth=depth.uav.Get();x.motion=corrected.srv.Get();x.color=color.srv.Get();x.sdr=sdr.rtv.Get();x.luma=luma.rtv.Get();
    FC4NativeDlaaCallbacks cbLive{&x,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
    P live;if(FAILED(live.armLive(c.Get(),128,72,cbLive)))return 31;
    auto earlyFor=[&](P& route,UINT64 base){
        c->ClearState();c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
        route.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
        r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
        if(route.liveDraw(c.Get(),P::motionShader,base+1,4,0))return false;
        c->ClearState();r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);
        c->PSSetShaderResources(0,1,&in);
        const bool suppressed=route.liveDraw(c.Get(),P::copyShader,base+2,4,0);c->ClearState();return !suppressed;
    };
    auto early=[&](UINT64 base){return earlyFor(live,base);};
    HRESULT composeStatus=S_OK;
    auto late=[&](UINT64 ordinal,bool both){
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* pair[]{sdr.rtv.Get(),luma.rtv.Get()};
        c->OMSetRenderTargets(both?2u:1u,pair,nullptr);
        const bool submitted=live.liveDraw(c.Get(),P::composeShader,ordinal,4,0,&composeStatus);c->ClearState();return submitted;
    };
    if(!early(2000)||x.capture!=1||x.compose||!x.valid)return 32;
    live.boundary();if(x.cancel!=1||late(2010,true))return 33;
    if(!early(3000)||late(3010,false)||composeStatus!=E_UNEXPECTED||x.cancel!=2||x.compose)return 34;
    live.boundary();x.accept=false;
    if(!early(4000)||late(4010,true)||composeStatus!=E_FAIL||x.compose!=1||x.cancel!=3)return 35;
    live.boundary();x.accept=true;
    if(!early(5000)||!late(5010,true)||composeStatus!=S_OK||late(5011,true)||composeStatus!=E_UNEXPECTED||x.capture!=4||x.compose!=2||x.cancel!=3||!x.valid)return 36;
    live.boundary();if(x.cancel!=3)return 37;
    // A callback reporting an already-submitted but revoked native draw
    // must suppress replay without ever offering provisional history.
    {
        LiveCheck cancelled;cancelled.depth=x.depth;cancelled.motion=x.motion;cancelled.color=x.color;cancelled.sdr=x.sdr;cancelled.luma=x.luma;
        cancelled.submittedCancelled=true;
        FC4NativeDlaaCallbacks callbacks{&cancelled,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,callbacks)!=S_OK||!earlyFor(route,5050))return 1549;
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* targets[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,targets,nullptr);
        HRESULT status{};
        if(!route.liveDraw(c.Get(),P::composeShader,5060,4,0,&status)||status!=FC4_NATIVE_SUBMITTED_CANCELLED||
           route.completedNativePublication()||cancelled.compose!=1||cancelled.cancel!=1||route.liveStage())return 1550;
        route.confirmLivePublication(true);route.confirmLivePublication(false);
        if(route.completedNativePublication()||cancelled.cancel!=1||route.takeLiveEvaluationOnly()||route.wantsDepth())return 1551;
        c->ClearState();route.boundary();
    }
    // Independent fixture: opaque work cancels pending work, does not
    // advance the logical interval, and cannot permit a second capture.
    {
        LiveCheck opaque;opaque.depth=x.depth;opaque.motion=x.motion;opaque.color=x.color;opaque.sdr=x.sdr;opaque.luma=x.luma;
        FC4NativeDlaaCallbacks cbOpaque{&opaque,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,cbOpaque)!=S_OK)return 580;
        if(!earlyFor(route,5100)||opaque.capture!=1||!route.wantsPixel())return 581;
        const auto priorInterval=opaque.interval;
        route.invalidateLiveInterval();route.invalidateLiveInterval();
        if(opaque.cancel!=1||route.wantsDepth()||route.wantsPixel()||route.takeLiveEvaluationOnly())return 582;
        if(!earlyFor(route,5200)||opaque.capture!=1)return 583;
        route.boundary();if(!route.wantsDepth()||!earlyFor(route,5300)||opaque.capture!=2||opaque.interval!=priorInterval+1)return 584;
        route.invalidateLiveInterval();if(opaque.cancel!=2)return 585;
        route.boundary();
        // A coverage refusal after the adjacent copy cancels the pending
        // snapshot once, never invokes compose, and cannot reacquire until
        // a genuine boundary. A valid geometry check leaves it untouched.
        if(!earlyFor(route,5400)||route.liveStage()!=3||opaque.capture!=3)return 980;
        route.validatePendingGeometry(true);
        if(route.liveStage()!=3||opaque.cancel!=2)return 981;
        route.validatePendingGeometry(false);route.validatePendingGeometry(false);
        if(opaque.cancel!=3||route.liveStage()||route.wantsDepth()||route.wantsPixel())return 982;
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* outputs[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,outputs,nullptr);
        if(route.liveDraw(c.Get(),P::composeShader,5410,4,0)||opaque.compose)return 983;
        c->ClearState();
        if(!earlyFor(route,5500)||opaque.capture!=3)return 984;
        route.boundary();
        if(!earlyFor(route,5600)||opaque.capture!=4||opaque.interval!=priorInterval+3)return 985;
        route.validatePendingGeometry(false);
        if(opaque.cancel!=4)return 986;
    }
    // Explicit loss between acquisitions must retire previously confirmed
    // history exactly once, without inventing a new logical boundary.
    {
        LiveCheck check;check.depth=x.depth;check.motion=x.motion;check.color=x.color;check.sdr=x.sdr;check.luma=x.luma;
        FC4NativeDlaaCallbacks callbacks{&check,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,callbacks)!=S_OK)return 1300;
        if(!earlyFor(route,5700)||check.capture!=1)return 1301;
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* outputs[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,outputs,nullptr);
        if(!route.liveDraw(c.Get(),P::composeShader,5710,4,0)||check.compose!=1||check.cancel)return 1302;
        c->ClearState();route.confirmLivePublication(true);route.boundary();
        const auto interval=route.liveInterval();
        if(check.cancel||!route.wantsDepth())return 1303;
        route.invalidateLiveInterval();route.invalidateLiveInterval();
        if(check.cancel!=1||route.liveInterval()!=interval||route.wantsDepth()||route.wantsPixel())return 1304;
        route.boundary();if(!earlyFor(route,5800)||check.capture!=2)return 1305;
        route.invalidateLiveInterval();route.invalidateLiveInterval();
        if(check.cancel!=2||route.wantsDepth())return 1306;
    }
    // Real WARP Begin/End with an isolated snapshot. Keep the snapshot
    // during unrelated native work; execute compose only after End.
    {
        LiveCheck check;check.depth=x.depth;check.motion=x.motion;check.color=x.color;check.sdr=x.sdr;check.luma=x.luma;
        FC4NativeDlaaCallbacks callbacks{&check,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,callbacks)!=S_OK)return 1200;
        fc4native::NativeActiveQueries queries;
        D3D11_QUERY_DESC desc{D3D11_QUERY_OCCLUSION,0};ComPtr<ID3D11Query> q;
        if(FAILED(d->CreateQuery(&desc,q.GetAddressOf())))return 1201;
        if(!earlyFor(route,6000)||!route.canAwaitLiveCompose(6003)||
           route.canAwaitLiveCompose(6002)||!route.canAwaitLiveCompose(16002)||
           route.canAwaitLiveCompose(16003))return 1202;
        const auto oldEpoch=queries.beginEpoch();
        queries.begin(q.Get());c->Begin(q.Get());
        if(!fc4native::prototypePendingQueryWait(true,queries.knownActive(),route.canAwaitLiveCompose(6003),false)||
           queries.clear()||check.compose||check.cancel)return 1203;
        c->End(q.Get());queries.end(q.Get());
        if(!queries.clear()||queries.clearSince(oldEpoch)||!queries.clearSince(queries.beginEpoch())||
           !route.canAwaitLiveCompose(6010))return 1204;
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* outputs[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,outputs,nullptr);
        if(!route.liveDraw(c.Get(),P::composeShader,6010,4,0)||check.compose!=1||check.cancel)return 1205;
        c->ClearState();route.confirmLivePublication(true);route.boundary();
        if(!earlyFor(route,6100))return 1206;
        queries.begin(q.Get());c->Begin(q.Get());
        if(fc4native::prototypePendingQueryWait(true,queries.knownActive(),route.canAwaitLiveCompose(6110),true))return 1207;
        route.validatePendingGeometry(false);
        c->End(q.Get());queries.end(q.Get());
        if(route.liveStage()||check.cancel!=1||check.compose!=1||route.canAwaitLiveCompose(6111))return 1208;
    }
    // Exercise recovery with real WARP resources and all three pending
    // route phases. The host is a fixture, not NGX. Recovery never retries
    // the failed logical interval and cannot reuse its input snapshot.
    {
        LiveCheck check;check.depth=x.depth;check.motion=x.motion;check.color=x.color;check.sdr=x.sdr;check.luma=x.luma;
        FC4NativeDlaaCallbacks callbacks{&check,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,callbacks)!=S_OK)return 1210;
        fc4native::NativeGeometryWarmup warm;warm.presentPrototype(true,false,false);
        for(unsigned phase=1;phase<=3;++phase){
            const UINT64 base=7000+phase*100,oldInterval=route.liveInterval();
            if(!warm.armed())return 1211;
            c->ClearState();c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
            route.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
            if(route.liveStage()!=1)return 1212;
            if(phase>=2){
                r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
                if(route.liveDraw(c.Get(),P::motionShader,base+1,4,0)||route.liveStage()!=2)return 1213;
                c->ClearState();
            }
            if(phase==3){
                r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
                if(route.liveDraw(c.Get(),P::copyShader,base+2,4,0)||route.liveStage()!=3)return 1214;
                c->ClearState();
            }
            warm.noteExperimentalSubmission(true);
            const auto captures=check.capture,cancels=check.cancel;
            route.validatePendingGeometry(false);
            if(route.liveStage()||route.wantsDepth()||check.compose||
               check.cancel!=cancels+(phase==3?1u:0u))return 1215; // corrected-motion fixture captures at the adjacent copy
            route.boundary();warm.presentPrototype(true,false,false,true);
            const unsigned delay=8u<<(phase-1);
            if(warm.armed()||warm.experimentalFailed()||warm.prototypeCooldown()!=delay)return 1216;
            for(unsigned k=0;k<delay;++k){
                route.boundary();warm.presentPrototype(true,false,false,true);
                if(warm.armed()!=(k+1==delay)||check.capture!=captures||check.compose)return 1217;
            }
            if(route.liveInterval()!=oldInterval+1+delay||!route.wantsDepth())return 1218;
        }
        if(!earlyFor(route,8000)||route.liveStage()!=3)return 1219;
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* outputs[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,outputs,nullptr);
        warm.noteExperimentalSubmission(true);warm.notePrototypeComposeAttempt();
        if(!route.liveDraw(c.Get(),P::composeShader,8010,4,0)||check.compose!=1||!check.valid)return 1220;
        c->ClearState();route.confirmLivePublication(true);route.boundary();warm.presentPrototype(true,true,true,true);
        if(!warm.armed()||warm.experimentalFailed()||warm.prototypeRetries()!=3)return 1221;
    }
    // Same raw depth identity is written AFTER the adjacent motion copy.
    // A private scalar refresh must see the new depth, preserve bindings,
    // and leave both the earlier native conversion and motion untouched.
    {
        LiveCheck check;check.depth=x.depth;check.motion=x.motion;check.color=x.color;check.sdr=x.sdr;check.luma=x.luma;check.allowDepthRefresh=true;
        FC4NativeDlaaCallbacks callbacks{&check,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P route;if(route.armLive(c.Get(),128,72,callbacks,nullptr,nullptr,false,nullptr,nullptr,false,128,72,false,false,true)!=S_OK)return 1230;
        D3D11_DEPTH_STENCIL_VIEW_DESC dd{};dd.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;dd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        Tex lateInput;
        if(!make(d.Get(),lateInput,DXGI_FORMAT_R32G8X24_TYPELESS,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,
            srv|D3D11_BIND_DEPTH_STENCIL,8,0x3e800000))return 1240;
        ComPtr<ID3D11DepthStencilView> dsv,otherDsv;
        if(FAILED(d->CreateDepthStencilView(lateInput.t.Get(),&dd,dsv.GetAddressOf()))||
           FAILED(d->CreateDepthStencilView(input.t.Get(),&dd,otherDsv.GetAddressOf())))return 1231;
        auto lateEarly=[&](P& candidate,UINT64 base){
            c->ClearState();auto* raw=lateInput.srv.Get();c->CSSetShaderResources(0,1,&raw);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
            candidate.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
            r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);
            ID3D11ShaderResourceView* pair[]{raw,motion.srv.Get()};c->PSSetShaderResources(0,2,pair);
            if(candidate.liveDraw(c.Get(),P::motionShader,base+1,4,0))return false;
            c->ClearState();r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
            const auto suppressed=candidate.liveDraw(c.Get(),P::copyShader,base+2,4,0);c->ClearState();
            return !suppressed&&candidate.liveStage()==3;
        };
        if(!lateEarly(route,9000)||route.notePrototypeLateDepth(c.Get(),otherDsv.Get(),9003)||
           !route.notePrototypeLateDepth(c.Get(),dsv.Get(),9003)||
           !route.prototypeLateDepthDirty()||!route.prototypeLateDepthWriter(9003)||route.prototypeLateDepthWriter(9004))return 1232;
        auto readWords=[&](ID3D11Texture2D* source,std::vector<unsigned char>& words){
            D3D11_TEXTURE2D_DESC desc{};source->GetDesc(&desc);
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(desc.Format==DXGI_FORMAT_R32_TYPELESS)desc.Format=DXGI_FORMAT_R32_FLOAT;
            if(desc.Format==DXGI_FORMAT_R16G16_TYPELESS)desc.Format=DXGI_FORMAT_R16G16_FLOAT;
            ComPtr<ID3D11Texture2D> read;if(FAILED(d->CreateTexture2D(&desc,nullptr,read.GetAddressOf())))return false;
            c->CopyResource(read.Get(),source);D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)))return false;
            words.resize(size_t(desc.Width)*desc.Height*4);
            for(UINT y=0;y<desc.Height;++y)std::memcpy(words.data()+size_t(y)*desc.Width*4,
                static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch,size_t(desc.Width)*4);
            c->Unmap(read.Get(),0);return true;
        };
        std::vector<unsigned char> depthBefore,motionBefore,depthAfter,motionAfter;
        if(!readWords(depth.t.Get(),depthBefore)||!readWords(motion.t.Get(),motionBefore))return 1246;
        c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,.75f,7);
        c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
        ID3D11RenderTargetView* targets[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,targets,nullptr);
        D3D11_QUERY_DESC predicateDesc{D3D11_QUERY_OCCLUSION_PREDICATE,0};
        ComPtr<ID3D11Predicate> pred;
        if(FAILED(d->CreatePredicate(&predicateDesc,pred.GetAddressOf())))return 1241;
        c->SetPredication(pred.Get(),TRUE);
        if(route.refreshPrototypeLateDepth(c.Get(),9010)==S_OK||check.refresh)return 1242;
        c->SetPredication(nullptr,FALSE);
        if(route.refreshPrototypeLateDepth(c.Get(),9010)!=S_OK||route.prototypeLateDepthDirty()||check.refresh!=1||
           route.refreshPrototypeLateDepth(c.Get(),9010)==S_OK)return 1233;
        ComPtr<ID3D11ShaderResourceView> stillColor;c->PSGetShaderResources(0,1,stillColor.GetAddressOf());
        ComPtr<ID3D11RenderTargetView> stillTarget;c->OMGetRenderTargets(1,stillTarget.GetAddressOf(),nullptr);
        if(stillColor.Get()!=color.srv.Get()||stillTarget.Get()!=sdr.rtv.Get())return 1234;
        if(!readWords(depth.t.Get(),depthAfter)||!readWords(motion.t.Get(),motionAfter)||
           depthBefore!=depthAfter||motionBefore!=motionAfter)return 1247;
        ComPtr<ID3D11Texture2D> copied; if(FAILED(check.refreshedDepth.As(&copied)))return 1235;
        D3D11_TEXTURE2D_DESC td{};copied->GetDesc(&td);td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> read;if(FAILED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())))return 1236;
        c->CopyResource(read.Get(),copied.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)))return 1237;
        bool equal=true;for(UINT y=0;y<72;++y)for(UINT x0=0;x0<128;++x0){
            float v{};std::memcpy(&v,static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch+x0*4,4);equal=equal&&v==.75f;}
        c->Unmap(read.Get(),0);
        if(!equal||!route.liveDraw(c.Get(),P::composeShader,9010,4,0)||check.compose!=1||check.cancel)return 1238;
        c->ClearState();route.confirmLivePublication(true);route.boundary();
        if(route.prototypeLateDepthDirty()||route.notePrototypeLateDepth(c.Get(),dsv.Get(),9011))return 1239;
        // A dirty late source cannot be consumed without its refresh.
        if(!lateEarly(route,9100)||!route.notePrototypeLateDepth(c.Get(),dsv.Get(),9103))return 1243;
        in=color.srv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(2,targets,nullptr);
        if(route.liveDraw(c.Get(),P::composeShader,9110,4,0)||check.compose!=1||check.cancel!=1)return 1244;
        c->ClearState();route.boundary();
        // Strict route never retains a late-depth writer.
        P strict;if(strict.armLive(c.Get(),128,72,callbacks)!=S_OK||!lateEarly(strict,9200)||
           strict.notePrototypeLateDepth(c.Get(),dsv.Get(),9203))return 1245;
        strict.boundary();c->ClearState();
    }
    // Controlled SR: 128x72 temporal inputs, separate 192x108
    // publication targets. The game still has to establish this geometry.
    Tex srSdr,srLuma,srWrongScene;
    if(!make(d.Get(),srSdr,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0,192,108)||
       !make(d.Get(),srLuma,DXGI_FORMAT_R8_UNORM,DXGI_FORMAT_R8_UNORM,rt,1,0,192,108)||
       !make(d.Get(),srWrongScene,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,srv,8,0,192,108))return 500;
    LiveCheck srCheck;srCheck.depth=x.depth;srCheck.motion=x.motion;srCheck.color=x.color;
    srCheck.sdr=srSdr.rtv.Get();srCheck.luma=srLuma.rtv.Get();
    FC4NativeDlaaCallbacks srCb{&srCheck,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
    P srRoute;
    auto armSr=[&](UINT w,UINT h){return srRoute.armLive(c.Get(),128,72,srCb,nullptr,nullptr,false,nullptr,nullptr,false,w,h);};
    if(armSr(192,0)!=E_INVALIDARG||armSr(64,36)!=E_INVALIDARG||
       armSr(192,120)!=E_INVALIDARG||armSr(16385,108)!=E_INVALIDARG||
       armSr(192,108)!=S_OK)return 501;
    auto srLate=[&](UINT64 ordinal,ID3D11ShaderResourceView* scene,ID3D11RenderTargetView* target,ID3D11RenderTargetView* luminance){
        c->ClearState();c->PSSetShaderResources(0,1,&scene);
        ID3D11RenderTargetView* pair[]{target,luminance};c->OMSetRenderTargets(2,pair,nullptr);
        const bool submitted=srRoute.liveDraw(c.Get(),P::composeShader,ordinal,4,0,&composeStatus);
        c->ClearState();return submitted;
    };
    if(!earlyFor(srRoute,6000)||srCheck.capture!=1||
       srLate(6010,x.color,sdr.rtv.Get(),luma.rtv.Get())||srCheck.compose||srCheck.cancel!=1)return 502;
    srRoute.boundary();
    if(!earlyFor(srRoute,6100)||srCheck.capture!=2||
       srLate(6110,srWrongScene.srv.Get(),srCheck.sdr,srCheck.luma)||srCheck.compose||srCheck.cancel!=2)return 503;
    srRoute.boundary();
    if(!earlyFor(srRoute,6200)||srCheck.capture!=3||
       srLate(6210,x.color,srCheck.sdr,luma.rtv.Get())||srCheck.compose||srCheck.cancel!=3)return 504;
    srRoute.boundary();
    if(!earlyFor(srRoute,6300)||srCheck.capture!=4||
       !srLate(6310,x.color,srCheck.sdr,srCheck.luma)||composeStatus!=S_OK||
       srCheck.compose!=1||!srCheck.valid)return 505;
    srRoute.confirmLivePublication(true);srRoute.boundary();
    if(srCheck.cancel!=3)return 506;
    // Explicit private composition preserves native render-size MRTs.
    // Callback acknowledgement must never suppress the original draw.
    {
        Tex privateColor;
        if(!make(d.Get(),privateColor,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt|srv,4,0,192,108))return 530;
        LiveCheck v;v.depth=x.depth;v.motion=x.motion;v.color=x.color;
        v.sdr=sdr.rtv.Get();v.luma=luma.rtv.Get();v.privateCompose=true;v.privateSrv=privateColor.srv.Get();
        FC4NativeDlaaCallbacks callbacks{&v,LiveCheck::early,LiveCheck::late,LiveCheck::clear,LiveCheck::privateColor};
        P privateRoute;
        if(privateRoute.armLive(c.Get(),128,72,callbacks,nullptr,nullptr,false,nullptr,nullptr,false,192,108,true)!=S_OK)return 531;
        auto composePrivate=[&](UINT64 ordinal){
            c->ClearState();auto* scene=color.srv.Get();c->PSSetShaderResources(0,1,&scene);
            ID3D11RenderTargetView* pair[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,pair,nullptr);
            const bool suppressed=privateRoute.liveDraw(c.Get(),P::composeShader,ordinal,4,0,&composeStatus);
            c->ClearState();return suppressed;
        };
        ComPtr<ID3D11ShaderResourceView> result;
        if(privateRoute.readPrivateColor(result.GetAddressOf())!=E_INVALIDARG||
           !earlyFor(privateRoute,7000)||composePrivate(7010)||composeStatus!=FC4_NATIVE_PRIVATE_COMPOSED||
           v.cancel||v.compose!=1||privateRoute.readPrivateColor(result.GetAddressOf())!=S_OK||
           result.Get()!=privateColor.srv.Get())return 532;
        result.Reset();if(privateRoute.readPrivateColor(result.GetAddressOf())!=E_INVALIDARG)return 533;
        privateRoute.boundary();privateRoute.confirmLivePublication(false);
        if(v.cancel!=1)return 534;
        privateRoute.confirmLivePublication(false);if(v.cancel!=1)return 535;
        if(!earlyFor(privateRoute,7100)||composePrivate(7110)||composeStatus!=FC4_NATIVE_PRIVATE_COMPOSED||
           privateRoute.readPrivateColor(result.GetAddressOf())!=S_OK)return 536;
        privateRoute.boundary();privateRoute.confirmLivePublication(true);if(v.cancel!=1)return 537;
        result.Reset();
        // Even an unread private SRV is tied to its compose interval;
        // a Present boundary cannot make it available for the next image.
        if(!earlyFor(privateRoute,7200)||composePrivate(7210)||composeStatus!=FC4_NATIVE_PRIVATE_COMPOSED)return 538;
        privateRoute.boundary();
        if(privateRoute.readPrivateColor(result.GetAddressOf())!=E_INVALIDARG||result)return 539;
        privateRoute.confirmLivePublication(false);if(v.cancel!=2)return 562;
        if(!earlyFor(privateRoute,7300)||composePrivate(7310)||composeStatus!=FC4_NATIVE_PRIVATE_COMPOSED)return 586;
        privateRoute.invalidateLiveInterval();privateRoute.invalidateLiveInterval();
        if(v.cancel!=3||privateRoute.wantsDepth()||privateRoute.readPrivateColor(result.GetAddressOf())!=E_INVALIDARG||result)return 587;
        privateRoute.boundary();if(!privateRoute.wantsDepth())return 588;
    }
    // Both input-only DLAA and Quality refuse any functional compose
    // status without suppressing the game draw or exposing a private image.
    for(bool subresolution:{false,true}){
        LiveCheck v;v.depth=x.depth;v.motion=x.motion;v.color=x.color;v.sdr=x.sdr;v.luma=x.luma;
        FC4NativeDlaaCallbacks cbInput{&v,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P inputRoute;
        auto forbiddenSource=cbInput;forbiddenSource.privateColor=LiveCheck::privateColor;
        const UINT ow=subresolution?192u:128u,oh=subresolution?108u:72u;
        if(inputRoute.armLive(c.Get(),128,72,forbiddenSource,nullptr,nullptr,false,nullptr,nullptr,false,ow,oh,subresolution,true)!=E_INVALIDARG)return 567;
        if(inputRoute.armLive(c.Get(),128,72,cbInput,nullptr,nullptr,false,nullptr,nullptr,false,ow,oh,subresolution,true)!=S_OK)return 563;
        for(UINT i=0;i<3;++i){
            v.privateCompose=i==1;v.evaluateOnly=i==2;
            const UINT64 ordinal=7300+100*i;
            if(!earlyFor(inputRoute,ordinal))return 564;
            c->ClearState();auto* scene=color.srv.Get();c->PSSetShaderResources(0,1,&scene);
            ID3D11RenderTargetView* pair[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,pair,nullptr);
            if(inputRoute.liveDraw(c.Get(),P::composeShader,ordinal+10,4,0,&composeStatus)||
               composeStatus!=(i==2?FC4_NATIVE_EVALUATED:E_INVALIDARG)||
               inputRoute.takeLiveEvaluationOnly()!=(i==2))return 565;
            ComPtr<ID3D11ShaderResourceView> result;
            if(inputRoute.readPrivateColor(result.GetAddressOf())!=E_INVALIDARG||result||v.cancel!=i+1)return 566;
            inputRoute.confirmLivePublication(true);inputRoute.boundary();
        }
        c->ClearState();
    }
    LiveCheck y;y.depth=x.depth;y.motion=x.motion;y.color=x.color;y.sdr=x.sdr;y.luma=x.luma;
    FC4NativeDlaaCallbacks cbMatrix{&y,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
    P withMatrix;if(withMatrix.armLive(c.Get(),128,72,cbMatrix,LiveCheck::matrix,LiveCheck::camera)!=S_OK)return 38;
    ComPtr<ID3D11DepthStencilView> cameraDsv;
    D3D11_DEPTH_STENCIL_VIEW_DESC cameraDesc{};cameraDesc.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;cameraDesc.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
    if(FAILED(d->CreateDepthStencilView(input.t.Get(),&cameraDesc,cameraDsv.GetAddressOf())))return 46;
    // A different full-size depth target can satisfy the camera layout but
    // must not poison the entire interval after a failed identity join.
    Tex otherDepth;
    if(!make(d.Get(),otherDepth,DXGI_FORMAT_R32G8X24_TYPELESS,DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,srv|D3D11_BIND_DEPTH_STENCIL,8,0x3f000000))return 47;
    ComPtr<ID3D11DepthStencilView> otherDsv;
    if(FAILED(d->CreateDepthStencilView(otherDepth.t.Get(),&cameraDesc,otherDsv.GetAddressOf())))return 48;
    auto pair=[&](UINT64 base,bool bind){
        c->ClearState();
        D3D11_VIEWPORT view{0,0,128,72,0,1};c->RSSetViewports(1,&view);
        c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());c->VSSetConstantBuffers(0,1,&cbRaw);
        withMatrix.observeLiveCamera(c.Get(),true,base-1);c->ClearState();
        c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
        withMatrix.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
        r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
        if(bind)c->PSSetConstantBuffers(0,1,&matrixRaw);
        withMatrix.liveDraw(c.Get(),P::motionShader,base+1,4,0);c->ClearState();
        r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
        withMatrix.liveDraw(c.Get(),P::copyShader,base+2,4,0);c->ClearState();
    };
    pair(6000,false);if(y.capture||y.matrices)return 39;
    withMatrix.boundary();
    D3D11_VIEWPORT wrongView{0,0,128,72,0,1};c->RSSetViewports(1,&wrongView);
    c->OMSetRenderTargets(0,nullptr,otherDsv.Get());c->VSSetConstantBuffers(0,1,&cbRaw);
    withMatrix.observeLiveCamera(c.Get(),true,6900);c->ClearState();
    if(withMatrix.wantsLiveCamera())return 49;
    c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    withMatrix.depth(c.Get(),P::depthShader,6901,8,5,1);c->ClearState();
    if(!withMatrix.wantsLiveCamera()||y.capture||y.cameras||y.matrices)return 50;
    pair(7000,true);if(y.capture!=1)return 40;
    matrixWords[0]=9.f;c->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    // Only the synthetic test flushes/waits; production maps once.
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> ready;
    if(FAILED(d->CreateQuery(&qd,ready.GetAddressOf())))return 41;
    c->End(ready.Get());c->Flush();BOOL done=FALSE;
    for(unsigned i=0;i<2000&&!done;++i){
        if(FAILED(c->GetData(ready.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH)))return 42;
        if(!done)Sleep(1);
    }
    if(!done)return 43;
    in=color.srv.Get();c->PSSetShaderResources(0,1,&in);
    ID3D11RenderTargetView* targets[]{sdr.rtv.Get(),luma.rtv.Get()};c->OMSetRenderTargets(2,targets,nullptr);
    if(!withMatrix.liveDraw(c.Get(),P::composeShader,7010,4,0)||y.matrices!=1||y.cameras!=1||y.compose!=1||!y.valid)return 44;
    c->ClearState();withMatrix.boundary();
    if(y.cancel)return 45;
    // Distinct incoming-motion ABI captures t1 before native matrix draw.
    LiveCheck rawCheck;rawCheck.depth=x.depth;rawCheck.motion=motion.srv.Get();rawCheck.color=x.color;rawCheck.sdr=x.sdr;rawCheck.luma=x.luma;
    FC4NativeDlaaCallbacks rawCb{&rawCheck,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
    static bool mirrorFresh=false;
    static unsigned cameraFault=0;
    static ID3D11Buffer* expectedCameraBuffer=nullptr;
    auto readCamera=[](ID3D11DeviceContext*,ID3D11Buffer* buffer,float* words,UINT count,UINT64* epoch) noexcept -> HRESULT {
        if(!mirrorFresh||(expectedCameraBuffer&&buffer!=expectedCameraBuffer)||!words||count!=240||!epoch)return S_FALSE;
        for(UINT i=0;i<count;++i)words[i]=0;
        words[208]=128.f;words[209]=72.f;
        // Synthetic RH reverse-Z camera, not the old all-zero matrices.
        words[120]=1.f;words[125]=128.f/72.f;words[130]=.0001f;words[131]=.1f;words[134]=-1.f;
        for(unsigned base:{176u,192u}){
            words[base]=words[120];words[base+5]=words[125];
            words[base+10]=words[130];words[base+11]=words[131];words[base+14]=-1.f;
        }
        if(cameraFault==1)words[208]=64.f;
        if(cameraFault==2)words[104]=std::numeric_limits<float>::quiet_NaN();
        if(cameraFault==3)words[178]=.1f;
        if(cameraFault==4)words[206]=0.f;
        if(cameraFault==5)words[178]=-2.f*.25f/128.f;
        if(cameraFault==6)words[194]=-2.f*.25f/128.f;
        if(cameraFault==7)words[0]=42.f;
        // Zero apparent jitter alone is insufficient to select a camera.
        if(cameraFault==8){words[176]*=2.f;words[181]*=2.f;}
        if(cameraFault==9)words[197]*=2.f;
        if(cameraFault==10)words[186]*=2.f;
        if(cameraFault==11)words[203]*=2.f;
        // Previous FOV can differ during ADS, preserving aspect and depth.
        if(cameraFault==12){words[192]*=1.5f;words[197]*=1.5f;}
        if(cameraFault==13)words[36]=2.f;
        *epoch=17+cameraFault;return S_OK;
    };
    static bool motionFresh=false;
    auto readMotion=[](ID3D11DeviceContext*,ID3D11Buffer*,float* words,UINT count,UINT64* epoch) noexcept -> HRESULT {
        if(!motionFresh||!words||(count!=28&&count!=32)||!epoch)return S_FALSE;
        for(UINT i=0;i<count;++i)words[i]=0;
        words[0]=1.f;words[15]=2.f;*epoch=18;return S_OK;
    };
    D3D11_BUFFER_DESC rawCameraDesc=cbDesc;rawCameraDesc.ByteWidth=960;
    rawCameraDesc.Usage=D3D11_USAGE_DYNAMIC;rawCameraDesc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> rawCamera;
    if(FAILED(d->CreateBuffer(&rawCameraDesc,&cbData,rawCamera.GetAddressOf())))return 91;
    auto* rawCameraPtr=rawCamera.Get();
    P rawRoute;
    if(rawRoute.armLive(c.Get(),128,72,rawCb,nullptr,nullptr,true)!=E_INVALIDARG)return 75;
    if(rawRoute.armLive(c.Get(),128,72,rawCb,LiveCheck::matrix,LiveCheck::camera,true,readCamera,readMotion)!=S_OK)return 76;
    // Validate the actual dispatch contract before handing its canonical
    // depth identity to the geometry seal. No GPU dispatch is required.
    c->ClearState();c->CSSetShaderResources(0,1,&dep);
    if(rawRoute.nativeDepthCandidate(c.Get(),8,5,1))return 221;
    c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    ComPtr<IUnknown> canonicalDepth;
    if(FAILED(input.t.As(&canonicalDepth)))return 222;
    if(rawRoute.nativeDepthCandidate(c.Get(),7,5,1)||rawRoute.nativeDepthCandidate(c.Get(),8,5,2)||
       rawRoute.nativeDepthCandidate(c.Get(),8,5,1).Get()!=canonicalDepth.Get()||
       rawRoute.liveStage()!=0||rawCheck.capture)return 223;
    c->ClearState();
    // A fresh CPU snapshot alone cannot witness a stream-output draw.
    D3D11_BUFFER_DESC streamDesc{};streamDesc.ByteWidth=64;streamDesc.Usage=D3D11_USAGE_DEFAULT;
    streamDesc.BindFlags=D3D11_BIND_STREAM_OUTPUT;
    ComPtr<ID3D11Buffer> streamBuffer;
    if(FAILED(d->CreateBuffer(&streamDesc,nullptr,streamBuffer.GetAddressOf())))return 224;
    D3D11_VIEWPORT cameraViewport{0,0,128,72,0,1};
    c->RSSetViewports(1,&cameraViewport);c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());
    c->VSSetConstantBuffers(0,1,&rawCameraPtr);auto* stream=streamBuffer.Get();UINT streamOffset=0;
    c->SOSetTargets(1,&stream,&streamOffset);mirrorFresh=true;
    rawRoute.observeLiveCamera(c.Get(),true,7800);
    if(!rawRoute.wantsLiveCamera())return 225;
    c->SOSetTargets(0,nullptr,nullptr);
    for(cameraFault=1;cameraFault<=4;++cameraFault){
        rawRoute.observeLiveCamera(c.Get(),true,7800+cameraFault);
        if(!rawRoute.wantsLiveCamera())return 227;
    }
    for(cameraFault=8;cameraFault<=11;++cameraFault){
        rawRoute.observeLiveCamera(c.Get(),true,7805+cameraFault);
        if(!rawRoute.wantsLiveCamera())return 273;
    }
    // A legitimate previous-FOV change remains a possible camera
    // witness; the independent temporal-matrix check still owns admission.
    cameraFault=12;
    rawRoute.observeLiveCamera(c.Get(),true,7820);
    if(rawRoute.wantsLiveCamera()||!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),7821))return 274;
    rawRoute.boundary();
    cameraFault=0;
    rawRoute.observeLiveCamera(c.Get(),true,7805);
    if(rawRoute.wantsLiveCamera()||!rawRoute.wantsLiveCameraComparison())return 226;
    // A different material upload is not a jitter conflict; a valid but
    // different current or previous native raster shift is.
    cameraFault=7;rawRoute.observeLiveCamera(c.Get(),true,7806,false,nullptr,true);
    if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),7807))return 228;
    // Repeated compatible or numerically malformed generations must not
    // exhaust the inspection budget after a valid witness is retained.
    // Each still needs a fresh mirror read; no malformed witness is used.
    for(unsigned i=0;i<16400;++i){
        // More than 16384 malformed observations even with occasional
        // valid generations: the old positive-only cache must fail here.
        cameraFault=(i%4096==0)?((i/4096)&1?7u:0u):1u+i%4;
        rawRoute.observeLiveCamera(c.Get(),true,7807+i,false,nullptr,true);
    }
    if(!rawRoute.wantsLiveCameraComparison()||!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),25000))return 233;
    cameraFault=5;rawRoute.observeLiveCamera(c.Get(),true,25001,false,nullptr,true);
    if(rawRoute.wantsLiveCameraComparison()||rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),25002))return 229;
    c->ClearState();c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    rawRoute.depth(c.Get(),P::depthShader,25002,8,5,1);
    if(rawRoute.liveStage()||rawCheck.capture)return 230;
    rawRoute.boundary();c->ClearState();
    c->RSSetViewports(1,&cameraViewport);c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());c->VSSetConstantBuffers(0,1,&rawCameraPtr);
    cameraFault=0;rawRoute.observeLiveCamera(c.Get(),true,7810,false,nullptr,true);
    if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),7811))return 231;
    cameraFault=6;rawRoute.observeLiveCamera(c.Get(),true,7811,false,nullptr,true);
    if(rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),7812))return 232;
    rawRoute.boundary();cameraFault=0;c->ClearState();
    // Real HS/DS bindings; structural reflection is tested independently.
    const char* hullText=R"(
struct CP{float4 p:POSITION;};
struct F{float e[3]:SV_TessFactor;float i:SV_InsideTessFactor;};
F factors(InputPatch<CP,3> p){F f;f.e[0]=f.e[1]=f.e[2]=f.i=1;return f;}
[domain("tri")][partitioning("integer")][outputtopology("triangle_cw")]
[outputcontrolpoints(3)][patchconstantfunc("factors")]
CP main(InputPatch<CP,3> p,uint i:SV_OutputControlPointID){return p[i];}
)";
    const char* domainText=R"(
struct CP{float4 p:POSITION;};
struct F{float e[3]:SV_TessFactor;float i:SV_InsideTessFactor;};
[domain("tri")]float4 main(F f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p):SV_Position{return p[0].p*uv.x+p[1].p*uv.y+p[2].p*uv.z;}
)";
    ComPtr<ID3DBlob> hsCode,dsCode;ComPtr<ID3D11HullShader> hs;
    ComPtr<ID3D11DomainShader> ds;
    if(FAILED(D3DCompile(hullText,std::strlen(hullText),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,hsCode.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(domainText,std::strlen(domainText),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,dsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateHullShader(hsCode->GetBufferPointer(),hsCode->GetBufferSize(),nullptr,hs.GetAddressOf()))||
       FAILED(d->CreateDomainShader(dsCode->GetBufferPointer(),dsCode->GetBufferSize(),nullptr,ds.GetAddressOf())))return 234;
    c->RSSetViewports(1,&cameraViewport);c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());
    c->DSSetShader(ds.Get(),nullptr,0);c->DSSetConstantBuffers(0,1,&rawCameraPtr);
    expectedCameraBuffer=rawCameraPtr;
    // Drive the exact production post-projection class dispatch rather
    // than calling the DS observer directly. These shaders are synthetic.
    const char* fixtureText="float4 vs(uint i:SV_VertexID):POSITION{return float4(float(i),0,0,1);} float4 ps():SV_Target{return 1;}";
    ComPtr<ID3DBlob> fixtureVsCode,fixturePsCode;
    ComPtr<ID3D11VertexShader> fixtureVs;ComPtr<ID3D11PixelShader> fixturePs;
    if(FAILED(D3DCompile(fixtureText,std::strlen(fixtureText),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,fixtureVsCode.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(fixtureText,std::strlen(fixtureText),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,fixturePsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateVertexShader(fixtureVsCode->GetBufferPointer(),fixtureVsCode->GetBufferSize(),nullptr,fixtureVs.GetAddressOf()))||
       FAILED(d->CreatePixelShader(fixturePsCode->GetBufferPointer(),fixturePsCode->GetBufferSize(),nullptr,fixturePs.GetAddressOf())))return 243;
    c->VSSetShader(fixtureVs.Get(),nullptr,0);c->PSSetShader(fixturePs.Get(),nullptr,0);
    FC4NativeGeometryDraw projection{};
    projection.context=c.Get();projection.source=rawCameraPtr;projection.vertex=fixtureVs.Get();projection.pixel=fixturePs.Get();
    projection.vertexClass=10;projection.projectionHull=hs.Get();projection.projectionDomain=ds.Get();
    auto dsObserve=[&](UINT64 ordinal,bool viewport=true){
        projection.ordinal=ordinal;projection.viewportZeroVerified=viewport?TRUE:FALSE;
        rawRoute.observeProjectionCamera(projection,true);
    };
    dsObserve(26000);if(!rawRoute.wantsLiveCamera())return 235;
    c->HSSetShader(hs.Get(),nullptr,0);
    dsObserve(26001,false);if(!rawRoute.wantsLiveCamera())return 236;
    c->VSSetConstantBuffers(0,1,&rawCameraPtr);
    rawRoute.observeLiveCamera(c.Get(),true,26002,true,nullptr,true);
    if(!rawRoute.wantsLiveCamera())return 237;
    c->DSSetConstantBuffers(0,1,&cbRaw);dsObserve(26003);
    if(!rawRoute.wantsLiveCamera())return 238;
    c->DSSetConstantBuffers(0,1,&rawCameraPtr);mirrorFresh=false;dsObserve(26004);
    if(!rawRoute.wantsLiveCamera())return 239;
    mirrorFresh=true;
    projection.vertexClass=9;dsObserve(26005);
    if(!rawRoute.wantsLiveCamera())return 244;
    projection.vertexClass=8;dsObserve(26005);
    if(!rawRoute.wantsLiveCamera())return 245;
    projection.vertexClass=10;projection.projectionHull=nullptr;dsObserve(26005);
    if(!rawRoute.wantsLiveCamera())return 246;
    projection.projectionHull=hs.Get();dsObserve(26005);
    if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26006))return 240;
    cameraFault=5;c->DSSetShader(nullptr,nullptr,0);dsObserve(26006);
    if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26007))return 241;
    c->DSSetShader(ds.Get(),nullptr,0);dsObserve(26007);
    if(rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26008)||rawRoute.wantsLiveCameraComparison())return 242;
    // Final GS after tessellation must read restored GS b0 rather than
    // the DS or VS allocation; neither structural fixture is a game proof.
    rawRoute.boundary();cameraFault=0;mirrorFresh=true;
    constexpr char gsText[]="struct V{float4 p:SV_Position;};[maxvertexcount(3)] void main(triangle V v[3],inout TriangleStream<V> s){s.Append(v[0]);s.Append(v[1]);s.Append(v[2]);}";
    ComPtr<ID3DBlob> gsCode;ComPtr<ID3D11GeometryShader> finalGs;
    if(FAILED(D3DCompile(gsText,sizeof(gsText)-1,nullptr,nullptr,nullptr,"main","gs_5_0",0,0,gsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateGeometryShader(gsCode->GetBufferPointer(),gsCode->GetBufferSize(),nullptr,finalGs.GetAddressOf())))return 275;
    c->GSSetShader(finalGs.Get(),nullptr,0);c->GSSetConstantBuffers(0,1,&rawCameraPtr);
    c->DSSetConstantBuffers(0,1,&cbRaw);c->VSSetConstantBuffers(0,1,&cbRaw);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    projection.vertexClass=14;projection.geometry=finalGs.Get();
    projection.projectionTopology=D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST;
    dsObserve(26100);if(!rawRoute.wantsLiveCamera())return 276;
    projection.projectionTopology=D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST;
    c->HSSetShader(nullptr,nullptr,0);dsObserve(26101);if(!rawRoute.wantsLiveCamera())return 277;
    c->HSSetShader(hs.Get(),nullptr,0);
    c->GSSetConstantBuffers(0,1,&cbRaw);dsObserve(26102);if(!rawRoute.wantsLiveCamera())return 278;
    c->GSSetConstantBuffers(0,1,&rawCameraPtr);
    projection.vertexClass=13;dsObserve(26103);if(!rawRoute.wantsLiveCamera())return 279;
    projection.vertexClass=14;dsObserve(26104);if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26105))return 280;
    cameraFault=5;c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST);
    dsObserve(26105);if(!rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26106))return 281;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    dsObserve(26106);if(rawRoute.matchesLiveCameraDepthIdentity(canonicalDepth.Get(),26107))return 282;
    expectedCameraBuffer=nullptr;rawRoute.boundary();cameraFault=0;mirrorFresh=false;c->ClearState();
    auto computeWrite=[&](ID3D11UnorderedAccessView* view){
        c->CSSetUnorderedAccessViews(3,1,&view,nullptr);
        fc4native::visitComputeUavResources(c.Get(),d->GetFeatureLevel(),
            [&](ID3D11Resource* resource) noexcept {rawRoute.opaqueLiveWrite(resource);});
        c->ClearState();
    };
    auto rawEarly=[&](UINT64 base,ID3D11Resource* opaqueWrite=nullptr,ID3D11BlendState* blend=nullptr,
        ID3D11UnorderedAccessView* compute=nullptr){
        c->ClearState();
        D3D11_VIEWPORT vp{0,0,128,72,0,1};c->RSSetViewports(1,&vp);
        c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());c->VSSetConstantBuffers(0,1,&rawCameraPtr);
        rawRoute.observeLiveCamera(c.Get(),true,base-1);c->ClearState();
        c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
        rawRoute.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
        if(opaqueWrite)rawRoute.opaqueLiveWrite(opaqueWrite);
        if(compute)computeWrite(compute);
        r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
        c->PSSetConstantBuffers(0,1,&matrixRaw);
        if(blend)c->OMSetBlendState(blend,nullptr,0xffffffff);
        const bool suppressed=rawRoute.liveDraw(c.Get(),P::motionShader,base+1,4,0);
        c->ClearState();return !suppressed;
    };
    if(!rawEarly(7900)||rawCheck.capture||!rawRoute.wantsLiveCamera())return 82;
    rawRoute.boundary();mirrorFresh=true;
    if(!rawEarly(7950)||rawCheck.capture)return 92;
    rawRoute.boundary();motionFresh=true;
    if(!rawEarly(8000)||rawCheck.capture!=1||!rawCheck.valid)return 77;
    rawRoute.liveDraw(c.Get(),P::copyShader,8003,4,0); // ordinal gap
    if(rawCheck.cancel!=1||rawCheck.compose)return 78;
    rawRoute.boundary();
    if(!rawEarly(9000)||rawCheck.capture!=2||!rawCheck.valid)return 79;
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);
    c->PSSetShaderResources(0,1,&in);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,9002,4,0)||rawCheck.capture!=2||rawCheck.cancel!=1)return 80;
    c->ClearState();
    rawRoute.boundary();if(rawCheck.cancel!=2)return 81;
    // Both CPU snapshots are used with no GPU constant readback or wait.
    if(!rawEarly(10000)||rawCheck.capture!=3)return 85;
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,10002,4,0))return 86;
    c->ClearState();motionFresh=false; // captured words are immutable for this route
    in=color.srv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(2,targets,nullptr);
    if(!rawRoute.liveDraw(c.Get(),P::composeShader,10010,4,0)||rawCheck.cameras!=1||rawCheck.matrices!=1||rawCheck.compose!=1||!rawCheck.valid)return 89;
    c->ClearState();rawRoute.boundary();if(rawCheck.cancel!=2)return 90;
    rawRoute.confirmLivePublication(false);if(rawCheck.cancel!=3)return 182;
    rawRoute.confirmLivePublication(false);if(rawCheck.cancel!=3)return 183;
    live.confirmLivePublication(true);if(x.cancel!=3)return 184;
    live.confirmLivePublication(false);if(x.cancel!=3)return 185;
    // Isolated success must preserve native Draw and must never generate
    // an ordinary publication acknowledgment. Consume its witness once.
    live.boundary();x.evaluateOnly=true;
    if(!early(21000)||late(21010,true)||!live.takeLiveEvaluationOnly()||live.takeLiveEvaluationOnly()||x.cancel!=4)return 209;
    live.confirmLivePublication(false);if(x.cancel!=4)return 210;
    live.boundary();if(live.takeLiveEvaluationOnly())return 211;
    // An opaque API write has no draw ordinal. It must nevertheless break
    // the pending native depth/motion/copy join, without a second cancel.
    motionFresh=true;
    if(!rawEarly(11000,nullptr,nullptr,depth.uav.Get())||rawCheck.capture!=3||rawRoute.liveStage()!=0)return 186;
    rawRoute.boundary();
    if(!rawEarly(12000,input.t.Get())||rawCheck.capture!=3||rawRoute.liveStage()!=0)return 187;
    rawRoute.boundary();
    if(!rawEarly(13000,wrong.t.Get())||rawCheck.capture!=4||rawRoute.liveStage()!=2)return 188;
    rawRoute.opaqueLiveWrite(wrong.t.Get());
    if(rawRoute.liveStage()!=2||rawCheck.cancel!=3)return 189;
    rawRoute.opaqueLiveWrite(corrected.t.Get());
    if(rawRoute.liveStage()!=0||rawCheck.cancel!=4)return 190;
    rawRoute.opaqueLiveWrite(motion.t.Get());rawRoute.boundary();
    if(rawCheck.cancel!=4)return 191;
    if(!rawEarly(14000)||rawCheck.capture!=5||rawRoute.liveStage()!=2)return 192;
    rawRoute.opaqueLiveWrite(motion.t.Get());
    if(rawRoute.liveStage()!=0||rawCheck.cancel!=5)return 193;
    rawRoute.boundary();
    if(!rawEarly(15000)||rawCheck.capture!=6)return 194;
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,15002,4,0)||rawRoute.liveStage()!=3)return 195;
    c->ClearState();computeWrite(depth.uav.Get());
    if(rawRoute.liveStage()!=3||rawCheck.cancel!=5)return 196;
    rawRoute.boundary();if(rawCheck.cancel!=6)return 197;
    // An RG target with a partial write mask or blending is not a copy.
    D3D11_BLEND_DESC motionBlend{};auto& mt=motionBlend.RenderTarget[0];
    mt.SrcBlend=D3D11_BLEND_ONE;mt.DestBlend=D3D11_BLEND_ZERO;mt.BlendOp=D3D11_BLEND_OP_ADD;
    mt.SrcBlendAlpha=D3D11_BLEND_ONE;mt.DestBlendAlpha=D3D11_BLEND_ZERO;mt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    mt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED;
    ComPtr<ID3D11BlendState> partialMotion;
    if(FAILED(d->CreateBlendState(&motionBlend,partialMotion.GetAddressOf())))return 198;
    if(!rawEarly(16000,nullptr,partialMotion.Get())||rawCheck.capture!=6||rawRoute.liveStage()!=0)return 199;
    rawRoute.boundary();
    mt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN;
    mt.BlendEnable=TRUE;ComPtr<ID3D11BlendState> blendedMotion;
    if(FAILED(d->CreateBlendState(&motionBlend,blendedMotion.GetAddressOf())))return 200;
    if(!rawEarly(17000)||rawCheck.capture!=7)return 201;
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    c->OMSetBlendState(blendedMotion.Get(),nullptr,0xffffffff);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,17002,4,0)||rawRoute.liveStage()!=0||rawCheck.cancel!=7)return 202;
    c->ClearState();rawRoute.boundary();
    if(!rawEarly(18000)||rawCheck.capture!=8)return 203;
    ID3D11RenderTargetView* extraMotion[]{motion.rtv.Get(),sdr.rtv.Get()};
    c->OMSetRenderTargets(2,extraMotion,nullptr);c->PSSetShaderResources(0,1,&in);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,18002,4,0)||rawRoute.liveStage()!=0||rawCheck.cancel!=8)return 204;
    c->ClearState();rawRoute.boundary();
    if(!rawEarly(19000)||rawCheck.capture!=9)return 205;
    r=motion.rtv.Get();c->OMSetRenderTargets(1,&r,cameraDsv.Get());c->PSSetShaderResources(0,1,&in);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,19002,4,0)||rawRoute.liveStage()!=0||rawCheck.cancel!=9)return 206;
    c->ClearState();rawRoute.boundary();
    if(!rawEarly(20000)||rawCheck.capture!=10)return 207;
    c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    c->OMSetBlendState(nullptr,nullptr,0);
    if(rawRoute.liveDraw(c.Get(),P::copyShader,20002,4,0)||rawRoute.liveStage()!=0||rawCheck.cancel!=10)return 208;
    c->ClearState();rawRoute.boundary();
    // A compute or OM binding after capture but before the adjacent
    // native copy must cancel a matching pending resource, not an unrelated UAV.
    Tex unrelatedCompute;
    if(!make(d.Get(),unrelatedCompute,DXGI_FORMAT_R32_TYPELESS,DXGI_FORMAT_R32_FLOAT,
        srv|D3D11_BIND_UNORDERED_ACCESS,4,0))return 256;
    if(!rawEarly(27000)||rawCheck.capture!=11||rawRoute.liveStage()!=2)return 257;
    computeWrite(unrelatedCompute.uav.Get());
    if(rawRoute.liveStage()!=2||rawCheck.cancel!=10)return 258;
    computeWrite(depth.uav.Get());
    if(rawRoute.liveStage()!=0||rawCheck.cancel!=11)return 259;
    rawRoute.boundary();if(rawCheck.cancel!=11)return 260;
    fc4native::NativeSceneWriterLedger omWriters;
    auto outputWrite=[&](ID3D11UnorderedAccessView* view){
        c->OMSetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,3,1,&view,nullptr);
        const bool found=omWriters.recordOutputUavs(c.Get(),d->GetFeatureLevel(),128,72,
            [&](ID3D11Resource* resource) noexcept {rawRoute.opaqueLiveWrite(resource);});
        c->ClearState();return found;
    };
    if(!rawEarly(28000)||rawCheck.capture!=12||rawRoute.liveStage()!=2)return 261;
    if(!outputWrite(unrelatedCompute.uav.Get())||rawRoute.liveStage()!=2||rawCheck.cancel!=11)return 262;
    if(!outputWrite(depth.uav.Get())||rawRoute.liveStage()!=0||rawCheck.cancel!=12)return 263;
    rawRoute.boundary();if(rawCheck.cancel!=12)return 264;
    // Real bound RTV identities. Shader digest is supplied by the fixture
    // as for liveDraw; the native hook obtains it from the bound PS.
    auto rasterWrite=[&](UINT slot,UINT64 ordinal,std::string_view sha){
        ID3D11RenderTargetView* views[8]{};
        c->OMGetRenderTargets(8,views,nullptr);
        for(UINT i=0;i<8;++i){
            ComPtr<ID3D11RenderTargetView> view;view.Attach(views[i]);
            if(i!=slot||!view)continue;
            ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
            rawRoute.observeLiveRasterWrite(resource.Get(),i,ordinal,sha);
        }
    };
    if(!rawEarly(29000)||rawCheck.capture!=13||!rawRoute.watchesLiveRasterWrites())return 265;
    r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,1,&in);
    rasterWrite(0,29002,P::copyShader);
    if(rawRoute.liveStage()!=2||rawCheck.cancel!=12)return 266;
    if(rawRoute.liveDraw(c.Get(),P::copyShader,29002,4,0)||rawRoute.liveStage()!=3||rawRoute.watchesLiveRasterWrites())return 267;
    c->ClearState();r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);
    rasterWrite(0,29003,{});
    if(rawRoute.liveStage()!=3||rawCheck.cancel!=12)return 268;
    c->ClearState();rawRoute.boundary();if(rawCheck.cancel!=13)return 269;
    // No blanket exemption for RT0, wrong ordinal or other output slots.
    for(UINT variant=0;variant<4;++variant){
        const UINT64 base=30000+100*variant;
        if(!rawEarly(base)||rawRoute.liveStage()!=2)return 270;
        ID3D11RenderTargetView* views[2]{};
        const UINT slot=variant==2?1:0;
        views[slot]=variant==3?corrected.rtv.Get():motion.rtv.Get();
        c->OMSetRenderTargets(slot+1,views,nullptr);
        rasterWrite(slot,base+(variant==1?3:2),variant==0?P::motionShader:P::copyShader);
        if(rawRoute.liveStage()!=0||rawCheck.cancel!=14+variant)return 271;
        c->ClearState();rawRoute.boundary();
        if(rawCheck.cancel!=14+variant)return 272;
    }
    // Private candidate selection delivers matrix first, rejects an
    // unmatched first camera, deduplicates equivalent uploads and selects
    // a later same-depth candidate. The mock selects a marker; full
    // numerical matching is covered in dunia_constants_test.
    {
        LiveCheck choice;choice.depth=x.depth;choice.motion=motion.srv.Get();choice.color=x.color;
        choice.sdr=x.sdr;choice.luma=x.luma;choice.selectCamera=true;
        FC4NativeDlaaCallbacks cb{&choice,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P candidate;
        if(candidate.armLive(c.Get(),128,72,cb,LiveCheck::matrix,LiveCheck::camera,true,readCamera,readMotion,true)!=S_OK)return 275;
        for(UINT variant=0;variant<3;++variant){
            const UINT64 base=32000+100*variant;
            choice.corruptRestore=variant==2;
            c->ClearState();c->RSSetViewports(1,&cameraViewport);c->OMSetRenderTargets(0,nullptr,cameraDsv.Get());
            c->VSSetConstantBuffers(0,1,&rawCameraPtr);
            cameraFault=0;candidate.observeLiveCamera(c.Get(),true,base-4,false,nullptr,true);
            cameraFault=7;candidate.observeLiveCamera(c.Get(),true,base-3,false,nullptr,true);
            if(variant!=1){cameraFault=13;candidate.observeLiveCamera(c.Get(),true,base-2,false,nullptr,true);}
            c->ClearState();c->CSSetShaderResources(0,1,&dep);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
            candidate.depth(c.Get(),P::depthShader,base,8,5,1);c->ClearState();
            r=corrected.rtv.Get();c->OMSetRenderTargets(1,&r,nullptr);c->PSSetShaderResources(0,2,srcs);
            c->PSSetConstantBuffers(0,1,&matrixRaw);
            if(candidate.liveDraw(c.Get(),P::motionShader,base+1,4,0)||candidate.liveStage()!=2)return 276;
            c->ClearState();r=motion.rtv.Get();in=corrected.srv.Get();c->OMSetRenderTargets(1,&r,nullptr);
            c->PSSetShaderResources(0,1,&in);
            if(candidate.liveDraw(c.Get(),P::copyShader,base+2,4,0)||candidate.liveStage()!=3)return 277;
            c->ClearState();in=color.srv.Get();c->PSSetShaderResources(0,1,&in);c->OMSetRenderTargets(2,targets,nullptr);
            P::LiveComposeDetails details{};
            HRESULT outcome=E_PENDING;
            const bool delivered=candidate.liveDraw(c.Get(),P::composeShader,base+10,4,0,&outcome,&details);
            const bool matched=variant!=1;
            if(delivered!=matched||choice.compose!=(variant==2?2u:1u)||choice.selectedCameras!=(variant==2?2u:1u)||
               choice.matrices!=variant+1||choice.cameras!=(variant==2?5u:2u+variant)||!choice.valid)return 278;
            using Refusal=P::LiveComposeRefusal;
            if(details.matrixResult!=S_OK||details.candidateCount!=(matched?2u:1u)||details.refused!=1u||
               details.accepted!=(matched?1u:0u)||details.callbackReached!=matched||
               details.reason!=(variant==2?Refusal::restoration:matched?Refusal::none:Refusal::noMatchingCamera)||
               details.restorationMask!=(variant==2?1u:0u)||outcome!=(matched?S_OK:E_UNEXPECTED))return 280;
            // Submitted result is preserved even on a restoration failure;
            // the caller rejects the publication rather than replaying draw.
            candidate.confirmLivePublication(variant!=2);c->ClearState();candidate.boundary();
        }
        if(choice.cancel!=2)return 279;
        candidate.discardLiveHistory();if(choice.cancel!=3)return 281;
        cameraFault=0;
    }
    // Actual WARP resource identities with a synthetic selected destination.
    // The fixture supplies the known shader boundary; the production caller
    // hashes actual shaders and gets the real selected chain backbuffer.
    Tex composed,back,alternate;
    if(!make(d.Get(),composed,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,srv|rt,4,0)||
       !make(d.Get(),back,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0)||
       !make(d.Get(),alternate,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0))return 51;
    fc4native::NativePublicationGate publication;
    auto composedPair=[&](UINT64 ordinal,ID3D11RenderTargetView* destination,UINT64 blitOrdinal){
        c->ClearState();ID3D11RenderTargetView* pair[]{composed.rtv.Get(),luma.rtv.Get()};
        c->OMSetRenderTargets(2,pair,nullptr);
        if(!publication.inspect()||!publication.compose(c.Get(),back.t.Get(),ordinal))return false;
        c->ClearState();auto* input=composed.srv.Get();
        c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&destination,nullptr);
        const auto result=publication.inspect()&&publication.blit(c.Get(),back.t.Get(),blitOrdinal);
        c->ClearState();return result;
    };
    if(publication.ready()||composedPair(1,alternate.rtv.Get(),2))return 52;
    publication.present(true);if(publication.ready())return 53;
    if(composedPair(3,back.rtv.Get(),5))return 54;
    publication.present(true);if(publication.ready())return 55;
    if(!composedPair(6,back.rtv.Get(),7)||publication.ready())return 56;
    publication.present(false);if(publication.ready())return 57;
    if(!composedPair(8,back.rtv.Get(),9))return 58;
    publication.present(true);if(!publication.ready())return 59;
    publication.present(true);if(publication.ready())return 60;
    if(!composedPair(10,back.rtv.Get(),11))return 589;
    publication.invalidateInterval();publication.invalidateInterval();
    if(publication.ready()||composedPair(12,back.rtv.Get(),13))return 590;
    publication.present(true);if(publication.ready())return 591;
    if(!composedPair(14,back.rtv.Get(),15))return 592;
    publication.present(true);if(!publication.ready())return 593;
    publication.invalidateInterval();if(publication.ready()||composedPair(16,back.rtv.Get(),17))return 594;
    publication.present(true);if(publication.ready())return 595;
    // Observed v0.55 shape: render-sized BGRA8/R8 compose, adjacent
    // native blit to a distinct display-sized destination. No inference
    // from a smaller texture; only explicitly configured geometry qualifies.
    {
        Tex srBack,srAlternate;
        if(!make(d.Get(),srBack,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0,192,108)||
           !make(d.Get(),srAlternate,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,rt,4,0,192,108))return 510;
        fc4native::NativePublicationGate sr;
        auto composeSmall=[&](UINT64 ordinal,ID3D11Texture2D* destination,ID3D11RenderTargetView* luminance){
            c->ClearState();ID3D11RenderTargetView* pair[]{composed.rtv.Get(),luminance};
            c->OMSetRenderTargets(2,pair,nullptr);
            return sr.inspect()&&sr.compose(c.Get(),destination,ordinal);
        };
        auto blitSmall=[&](UINT64 ordinal,ID3D11Texture2D* destination,ID3D11RenderTargetView* view,ID3D11ShaderResourceView* input){
            c->ClearState();c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&view,nullptr);
            const bool ok=sr.inspect()&&sr.blit(c.Get(),destination,ordinal);c->ClearState();return ok;
        };
        if(composeSmall(1,srBack.t.Get(),luma.rtv.Get()))return 511;
        sr.present(true);if(sr.ready())return 512;
        sr={};
        if(sr.configureSubresolution(128,72,128,72)||sr.configureSubresolution(128,72,192,120)||
           !sr.configureSubresolution(128,72,192,108)||sr.configureSubresolution(128,72,192,108))return 513;
        if(composeSmall(10,back.t.Get(),luma.rtv.Get()))return 514;
        sr.present(true);
        if(!composeSmall(20,srBack.t.Get(),luma.rtv.Get())||
           blitSmall(21,srBack.t.Get(),srAlternate.rtv.Get(),composed.srv.Get()))return 515;
        sr.present(true);if(sr.ready())return 516;
        if(!composeSmall(30,srBack.t.Get(),luma.rtv.Get())||
           blitSmall(32,srBack.t.Get(),srBack.rtv.Get(),composed.srv.Get()))return 517;
        sr.present(true);
        if(!composeSmall(40,srBack.t.Get(),luma.rtv.Get())||
           !blitSmall(41,srBack.t.Get(),srBack.rtv.Get(),composed.srv.Get())||sr.ready())return 518;
        sr.present(false);if(sr.ready())return 519;
        if(!composeSmall(50,srBack.t.Get(),luma.rtv.Get())||
           !blitSmall(51,srBack.t.Get(),srBack.rtv.Get(),composed.srv.Get()))return 520;
        sr.present(true);if(!sr.ready())return 521;
        sr.present(true);if(sr.ready())return 522;
    }
    // Two real DXGI swapchains on the same WARP device, equal extent.
    // Exact shader boundaries are injected only in this unit fixture.
    HWND windowA=CreateWindowExW(0,L"STATIC",L"FC4 late chain A",WS_OVERLAPPEDWINDOW,0,0,128,72,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    HWND windowB=CreateWindowExW(0,L"STATIC",L"FC4 late chain B",WS_OVERLAPPEDWINDOW,0,0,128,72,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!windowA||!windowB)return 61;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 62;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=128;desc.BufferDesc.Height=72;desc.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> a,b;desc.OutputWindow=windowA;
    if(FAILED(factory->CreateSwapChain(d.Get(),&desc,a.GetAddressOf())))return 63;
    desc.OutputWindow=windowB;if(FAILED(factory->CreateSwapChain(d.Get(),&desc,b.GetAddressOf())))return 64;
    ComPtr<ID3D11Device> unrelated;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,unrelated.GetAddressOf(),nullptr,nullptr)))return 80;
    if(fc4native::independentPresentDevice(a.Get(),d.Get())||fc4native::independentPresentDevice(b.Get(),d.Get())||
       fc4native::independentPresentDevice(nullptr,d.Get())||fc4native::independentPresentDevice(a.Get(),nullptr)||
       !fc4native::independentPresentDevice(a.Get(),unrelated.Get()))return 81;
    if(!fc4native::samePresentDevice(a.Get(),d.Get())||!fc4native::samePresentDevice(b.Get(),d.Get())||
       fc4native::samePresentDevice(a.Get(),unrelated.Get())||fc4native::samePresentDevice(nullptr,d.Get())||
       fc4native::samePresentDevice(a.Get(),nullptr))return 596;
    for(auto hr:{DXGI_ERROR_DEVICE_REMOVED,DXGI_ERROR_DEVICE_RESET,DXGI_ERROR_DEVICE_HUNG,DXGI_ERROR_DRIVER_INTERNAL_ERROR})
        if(!fc4native::terminalDeviceFailure(hr))return 597;
    for(HRESULT hr:{S_OK,DXGI_STATUS_OCCLUDED,DXGI_ERROR_WAS_STILL_DRAWING,DXGI_ERROR_INVALID_CALL,E_FAIL})
        if(fc4native::terminalDeviceFailure(hr))return 598;
    if(!fc4native::privateAlternatePresent(a.Get(),b.Get(),d.Get(),0,true)||
       !fc4native::privateAlternatePresent(a.Get(),b.Get(),d.Get(),DXGI_PRESENT_TEST,true)||
       fc4native::privateAlternatePresent(a.Get(),a.Get(),d.Get(),0,true)||
       fc4native::privateAlternatePresent(a.Get(),b.Get(),unrelated.Get(),0,true)||
       fc4native::privateAlternatePresent(a.Get(),b.Get(),d.Get(),0,false)||
       fc4native::privateAlternatePresent(a.Get(),b.Get(),d.Get(),DXGI_PRESENT_DO_NOT_WAIT,true)||
       fc4native::privateAlternatePresent(nullptr,b.Get(),d.Get(),0,true))return 181;
    if(!fc4native::privateSelectedTestPresent(b.Get(),b.Get(),DXGI_PRESENT_TEST,true)||
       fc4native::privateSelectedTestPresent(a.Get(),b.Get(),DXGI_PRESENT_TEST,true)||
       fc4native::privateSelectedTestPresent(b.Get(),b.Get(),0,true)||
       fc4native::privateSelectedTestPresent(b.Get(),b.Get(),DXGI_PRESENT_TEST|DXGI_PRESENT_DO_NOT_WAIT,true)||
       fc4native::privateSelectedTestPresent(b.Get(),b.Get(),DXGI_PRESENT_TEST,false)||
       fc4native::privateSelectedTestPresent(nullptr,nullptr,DXGI_PRESENT_TEST,true))return 220;
    // Both selected TEST and same-device alternate use the same retention
    // gate. Cover every Boolean combination and non-S_OK native results.
    for(HRESULT hr:{S_OK,S_FALSE,DXGI_STATUS_OCCLUDED,DXGI_ERROR_DEVICE_REMOVED,
        DXGI_ERROR_WAS_STILL_DRAWING,E_FAIL}){
        for(unsigned mask=0;mask<16;++mask){
            const bool preserve=fc4native::privateNonlogicalPresentPreserves(
                (mask&1)!=0,hr,(mask&2)!=0,(mask&4)!=0,(mask&8)!=0);
            if(preserve!=(hr==S_OK&&mask==15))return 1120;
        }
    }
    ComPtr<ID3D11Texture2D> bb;ComPtr<ID3D11RenderTargetView> br;
    if(FAILED(b->GetBuffer(0,IID_PPV_ARGS(bb.GetAddressOf())))||FAILED(d->CreateRenderTargetView(bb.Get(),nullptr,br.GetAddressOf())))return 65;
    {
        fc4native::LatePublicationSelection select;
        fc4native::NativePublicationActivationOnce activation;
        if(activation.claim(true,true,true)||!activation.arm()||activation.arm()||
           activation.claim(false,true,true)||activation.claim(true,false,true)||
           activation.claim(true,true,false))return 75;
        if(select.present(a.Get(),true)||select.present(b.Get(),true))return 66;
        auto pair=[&](UINT64 ordinal,UINT64 finalOrdinal){
            c->ClearState();ID3D11RenderTargetView* mrt[]{composed.rtv.Get(),luma.rtv.Get()};
            c->OMSetRenderTargets(2,mrt,nullptr);select.draw(c.Get(),ordinal,true,false);
            c->ClearState();auto* input=composed.srv.Get();auto* dest=br.Get();
            c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&dest,nullptr);
            select.draw(c.Get(),finalOrdinal,false,true);c->ClearState();
        };
        pair(10,11);if(select.present(a.Get(),true))return 67; // wrong Present
        pair(12,13);if(select.present(b.Get(),true))return 68; // one match
        pair(14,16);if(select.present(b.Get(),true))return 69; // gap resets
        pair(17,18);if(select.present(b.Get(),true))return 70;
        pair(19,20);if(select.present(b.Get(),false))return 71; // special/fail
        pair(21,22);if(select.present(b.Get(),true))return 72;
        pair(23,24);if(select.present(b.Get(),true)!=b.Get())return 73;
        if(!activation.claim(select.selected()==b.Get(),true,true)||
           activation.claim(true,true,true)||activation.arm())return 76;
        if(select.present(a.Get(),true)!=b.Get()||select.selected()!=b.Get())return 74;
        // Frozen-chain post-selection continuation. Real WARP resources
        // and DXGI identities; injected boundary results and clock (no SDK).
        if(select.inspecting()||select.camera(128,72)||select.selectedInterval(b.Get(),true))return 1500;
        if(!select.beginSelectedObservation()||select.beginSelectedObservation()||!select.inspecting())return 1501;
        fc4native::DeferredNativeActivation deferred;
        fc4native::NativePublicationActivationOnce delayedClaim;
        fc4native::NativePublicationResizeGuard delayedResize;
        if(!delayedClaim.arm()||!delayedResize.arm(b.Get())||delayedResize.suspend(a.Get()))return 1502;
        UINT64 seq=10000;
        auto freshPair=[&](bool camera,UINT w=128,UINT h=72){
            if(camera&&!select.camera(w,h))return false;
            pair(seq,seq+1);seq+=2;return true;
        };
        // Fresh exact route, not just a successful Present or a stale camera.
        if(select.selectedInterval(b.Get(),true))return 1503;
        if(!freshPair(false)||select.selectedInterval(b.Get(),true))return 1504;
        if(!freshPair(true,64,36)||select.selectedInterval(b.Get(),true))return 1505;
        if(!freshPair(true)||!select.selectedInterval(b.Get(),true))return 1506;
        if(!freshPair(false)||select.selectedInterval(b.Get(),true))return 1507;
        if(!freshPair(true)||select.selectedInterval(a.Get(),true)||select.selected()!=b.Get())return 1508;
        if(select.selectedInterval(b.Get(),true))return 1509;
        if(!freshPair(true)||select.selectedInterval(b.Get(),false))return 1510;
        if(select.selectedInterval(b.Get(),true))return 1511;
        // An interruption just before the threshold discards the entire window.
        for(unsigned i=0;i<300;++i){
            if(!freshPair(true)||!select.selectedInterval(b.Get(),true)||
               deferred.sample(i*100,true,0,false))return 1512;
        }
        if(!freshPair(true)||select.selectedInterval(a.Get(),true)||
           deferred.sample(30000,false,0,false))return 1513;
        for(unsigned i=0;i<=300;++i){
            if(!freshPair(true))return 1514;
            const bool witness=select.selectedInterval(b.Get(),!delayedResize.suspended());
            if(!witness||deferred.sample(30100+i*100,witness,0,false)!=(i==300))return 1515;
        }
        if(!delayedClaim.claim(select.selected()==b.Get(),true,true)||
           delayedClaim.claim(true,true,true))return 1516;
        if(!delayedResize.suspend(b.Get())||!freshPair(true)||
           select.selectedInterval(b.Get(),!delayedResize.suspended()))return 1517;
        select.endSelectedObservation();
        if(select.inspecting()||select.selectedInterval(b.Get(),true)||select.selected()!=b.Get())return 1518;
        // Real resource witness gaps may be tolerated only at an otherwise
        // safe selected boundary; no stale camera counts as a fresh sample.
        if(!select.beginSelectedObservation())return 1519;
        fc4native::DeferredNativeActivation sparseDeferred;
        for(unsigned i=0;i<300;++i){
            const bool expected=(i%20)!=19;
            if(!freshPair(expected))return 1520;
            const bool witness=select.selectedInterval(b.Get(),true);
            if(witness!=expected)return 1521;
            if(witness?sparseDeferred.sample(i*100,true,0,false):
                sparseDeferred.missSafeWitness(i*100,0,false))return 1522;
        }
        for(unsigned i=300;i<=307;++i){
            if(!freshPair(true)||!select.selectedInterval(b.Get(),true)||
                sparseDeferred.sample(i*100,true,0,false)!=(i==307))return 1523;
        }
        select.endSelectedObservation();
        std::puts("WARP deferred activation: frozen chain, fresh witness, reset and resize fixtures passed");
        // Exercise the terminal latch with actual native WARP Presents.
        // TEST does not reopen private intervention. This is a
        // controlled latch/forwarding fixture, not installed detour coverage.
        fc4native::PrivateTerminalPassthrough terminal;
        fc4native::NativeGeometryWarmup aborted;
        aborted.presentPrototype(true,false,false);
        aborted.noteExperimentalSubmission(true);
        aborted.notePrototypeComposeAttempt();
        aborted.presentPrototype(true,false,false,true);
        if(!aborted.experimentalFailed()||!terminal.latchAfterBoundary(true,aborted.experimentalFailed(),true))return 1530;
        unsigned nativePresents=0,privateObservations=0;
        for(unsigned i=0;i<2048;++i){
            if(!terminal.bypass()){++privateObservations;select.present(b.Get(),true);}
            const auto hr=b->Present(0,0);
            if(hr!=S_OK&&hr!=DXGI_STATUS_OCCLUDED)return 1531;
            ++nativePresents;
        }
        if(nativePresents!=2048||privateObservations||!terminal.bypass())return 1532;
        if(FAILED(b->Present(0,DXGI_PRESENT_TEST))||!terminal.bypass())return 1533;
        std::puts("WARP terminal passthrough: 2048 native Present calls, zero private observations");
        fc4native::NativePublicationResizeGuard resize;
        if(resize.suspended()||resize.suspend(b.Get())||resize.arm(nullptr)||
           !resize.arm(b.Get())||resize.arm(a.Get())||resize.suspend(a.Get())||
           resize.suspended())return 77;
        if(!resize.suspend(b.Get())||!resize.suspended()||resize.suspend(b.Get())||
           resize.arm(b.Get())||!resize.suspended())return 78;
        // Real DXGI resize with the selected chain and private allocations
        // retained. The negative control intentionally holds a backbuffer;
        // only fixture-owned native views are released before the retry.
        LiveCheck retainedCheck;
        FC4NativeDlaaCallbacks retainedCallbacks{&retainedCheck,LiveCheck::early,LiveCheck::late,LiveCheck::clear};
        P retainedRoute;
        if(retainedRoute.armLive(c.Get(),128,72,retainedCallbacks,nullptr,nullptr,false,nullptr,nullptr,false,128,72,false,false,true)!=S_OK)return 1534;
        fc4native::NativePublicationGate retainedGate;
        c->ClearState();ID3D11RenderTargetView* retainedMrt[]{composed.rtv.Get(),luma.rtv.Get()};
        c->OMSetRenderTargets(2,retainedMrt,nullptr);
        if(!retainedGate.compose(c.Get(),bb.Get(),1))return 1535;
        c->ClearState();retainedRoute.invalidateLiveInterval();
        if(SUCCEEDED(b->ResizeBuffers(1,160,96,DXGI_FORMAT_B8G8R8A8_UNORM,0)))return 1536;
        br.Reset();bb.Reset();
        if(b->ResizeBuffers(1,160,96,DXGI_FORMAT_B8G8R8A8_UNORM,0)!=S_OK)return 1537;
        {ComPtr<ID3D11Texture2D> resized;
         if(FAILED(b->GetBuffer(0,IID_PPV_ARGS(resized.GetAddressOf()))))return 1538;
         D3D11_TEXTURE2D_DESC extent{};resized->GetDesc(&extent);
         if(extent.Width!=160||extent.Height!=96)return 1539;}
        if(!terminal.bypass()||!resize.suspended()||select.selected()!=b.Get()||retainedCheck.capture||retainedCheck.compose)return 1540;
        const auto resizedPresent=b->Present(0,0);
        if(resizedPresent!=S_OK&&resizedPresent!=DXGI_STATUS_OCCLUDED)return 1541;
        // Restore only the fixture extent for subsequent independent tests.
        if(b->ResizeBuffers(1,128,72,DXGI_FORMAT_B8G8R8A8_UNORM,0)!=S_OK||
           FAILED(b->GetBuffer(0,IID_PPV_ARGS(bb.GetAddressOf())))||
           FAILED(d->CreateRenderTargetView(bb.Get(),nullptr,br.GetAddressOf())))return 1542;
        std::puts("WARP terminal resize: held-buffer negative control; live private storage and selected chain retained");
        // Same scoped hold used by the actual Present hook. With no
        // fixture-native references left, it alone prevents resizing.
        fc4native::ScopedPresentBackbuffer presentHold(b.Get());
        if(!presentHold.get()||presentHold.retireForResize(true,false)||
           presentHold.retireForResize(false,true)||!presentHold.get())return 1543;
        br.Reset();bb.Reset();
        if(SUCCEEDED(b->ResizeBuffers(1,160,96,DXGI_FORMAT_B8G8R8A8_UNORM,0)))return 1544;
        if(!presentHold.retireForResize(false,false)||presentHold.get()||
           presentHold.retireForResize(false,false))return 1545;
        if(b->ResizeBuffers(1,160,96,DXGI_FORMAT_B8G8R8A8_UNORM,0)!=S_OK)return 1546;
        if(b->ResizeBuffers(1,128,72,DXGI_FORMAT_B8G8R8A8_UNORM,0)!=S_OK||
           FAILED(b->GetBuffer(0,IID_PPV_ARGS(bb.GetAddressOf())))||
           FAILED(d->CreateRenderTargetView(bb.Get(),nullptr,br.GetAddressOf())))return 1547;
        // A resize during an already-issued shifted interval is terminal,
        // not a reset that silently forgets the submission.
        fc4native::NativeGeometryWarmup interrupted;
        interrupted.presentPrototype(true,false,false);
        interrupted.noteExperimentalSubmission(true);
        interrupted.notePrototypeComposeAttempt();
        interrupted.presentPrototype(false,false,true);
        if(!interrupted.experimentalFailed()||interrupted.prototypeCooldown())return 1548;
        std::puts("WARP scoped Present backbuffer: guarded retirement and real resize passed");
        resize.reset(); // quiescent cleanup only
        if(resize.suspended()||resize.suspend(b.Get())||!resize.arm(a.Get())||
           !resize.suspend(a.Get()))return 79;
    }
    {
        // Read-only Quality selection with a real 192x108 swapchain,
        // actual 128x72 compose resources, and same-frame camera evidence.
        HWND qw=CreateWindowExW(0,L"STATIC",L"FC4 Quality discovery",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,192,108,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!qw)return 540;
        auto qdesc=desc;qdesc.OutputWindow=qw;qdesc.BufferDesc.Width=192;qdesc.BufferDesc.Height=108;
        ComPtr<IDXGISwapChain> q;ComPtr<ID3D11Texture2D> qb;ComPtr<ID3D11RenderTargetView> qr;
        if(FAILED(factory->CreateSwapChain(d.Get(),&qdesc,q.GetAddressOf()))||
           FAILED(q->GetBuffer(0,IID_PPV_ARGS(qb.GetAddressOf())))||
           FAILED(d->CreateRenderTargetView(qb.Get(),nullptr,qr.GetAddressOf())))return 541;
        fc4native::LatePublicationSelection select;
        if(!select.configureQualityDiscovery()||select.configureQualityDiscovery()||select.present(q.Get(),true))return 542;
        auto pair=[&](UINT64 ordinal){
            c->ClearState();ID3D11RenderTargetView* mrt[]{composed.rtv.Get(),luma.rtv.Get()};
            c->OMSetRenderTargets(2,mrt,nullptr);select.draw(c.Get(),ordinal,true,false);
            c->ClearState();auto* input=composed.srv.Get();auto* dest=qr.Get();
            c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&dest,nullptr);
            select.draw(c.Get(),ordinal+1,false,true);c->ClearState();
        };
        if(!select.camera(192,108))return 543;
        pair(100);if(select.present(q.Get(),true))return 544; // display camera is wrong
        if(!select.camera(128,72))return 545;
        pair(102);if(select.present(q.Get(),true))return 546;
        pair(104);if(select.present(q.Get(),true))return 547; // stale camera
        if(!select.camera(128,72))return 548;
        pair(106);if(select.present(q.Get(),true))return 549;
        if(!select.camera(128,72))return 550;
        pair(108);if(select.present(q.Get(),true)!=q.Get())return 551;
        if(select.beginSelectedObservation()||select.inspecting())return 1519;
        qr.Reset();qb.Reset();q.Reset();DestroyWindow(qw);
    }
    {
        // Rounded Quality extents are observed, never guessed. A different
        // rounded extent between two frames must restart the selection streak.
        HWND qw=CreateWindowExW(0,L"STATIC",L"FC4 rounded Quality",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,193,109,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!qw)return 552;
        auto qdesc=desc;qdesc.OutputWindow=qw;qdesc.BufferDesc.Width=193;qdesc.BufferDesc.Height=109;
        ComPtr<IDXGISwapChain> q;ComPtr<ID3D11Texture2D> qb;ComPtr<ID3D11RenderTargetView> qr;
        if(FAILED(factory->CreateSwapChain(d.Get(),&qdesc,q.GetAddressOf()))||
           FAILED(q->GetBuffer(0,IID_PPV_ARGS(qb.GetAddressOf())))||
           FAILED(d->CreateRenderTargetView(qb.Get(),nullptr,qr.GetAddressOf())))return 553;
        Tex r0,l0,r1,l1;
        if(!make(d.Get(),r0,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,srv|rt,4,0,129,73)||
           !make(d.Get(),l0,DXGI_FORMAT_R8_UNORM,DXGI_FORMAT_R8_UNORM,rt,1,0,129,73)||
           !make(d.Get(),r1,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,srv|rt,4,0,128,73)||
           !make(d.Get(),l1,DXGI_FORMAT_R8_UNORM,DXGI_FORMAT_R8_UNORM,rt,1,0,128,73))return 554;
        fc4native::LatePublicationSelection select;
        if(!select.configureQualityDiscovery()||select.present(q.Get(),true))return 555;
        auto pair=[&](UINT64 ordinal,Tex& color,Tex& luminance,UINT w){
            if(!select.camera(w,73))return false;
            c->ClearState();ID3D11RenderTargetView* mrt[]{color.rtv.Get(),luminance.rtv.Get()};
            c->OMSetRenderTargets(2,mrt,nullptr);select.draw(c.Get(),ordinal,true,false);
            c->ClearState();auto* input=color.srv.Get();auto* dest=qr.Get();
            c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&dest,nullptr);
            select.draw(c.Get(),ordinal+1,false,true);c->ClearState();return true;
        };
        if(!pair(120,r0,l0,129)||select.present(q.Get(),true))return 556;
        if(!pair(122,r1,l1,128)||select.present(q.Get(),true))return 557;
        if(!pair(124,r0,l0,129)||select.present(q.Get(),true))return 558;
        UINT rw{},rh{},ow{},oh{};
        if(select.selectedQualityGeometry(rw,rh,ow,oh))return 560;
        if(!pair(126,r0,l0,129)||select.present(q.Get(),true)!=q.Get())return 559;
        if(!select.selectedQualityGeometry(rw,rh,ow,oh)||rw!=129||rh!=73||ow!=193||oh!=109)return 561;
        qr.Reset();qb.Reset();q.Reset();DestroyWindow(qw);
    }
    {
        // Private selection requires same-interval, pre-compose camera
        // corroboration in addition to the exact publication pair.
        fc4native::LatePublicationSelection select;
        auto pair=[&](UINT64 ordinal){
            c->ClearState();ID3D11RenderTargetView* mrt[]{composed.rtv.Get(),luma.rtv.Get()};
            c->OMSetRenderTargets(2,mrt,nullptr);select.draw(c.Get(),ordinal,true,false);
            c->ClearState();auto* input=composed.srv.Get();auto* dest=br.Get();
            c->PSSetShaderResources(0,1,&input);c->OMSetRenderTargets(1,&dest,nullptr);
            select.draw(c.Get(),ordinal+1,false,true);c->ClearState();
        };
        if(select.camera(128,72)||select.present(b.Get(),true,true))return 182;
        pair(30);if(select.present(b.Get(),true,true))return 183;
        pair(32);if(select.present(b.Get(),true,true))return 184;
        if(!select.camera(64,72))return 185;
        pair(34);if(select.present(b.Get(),true,true))return 186;
        pair(36);if(!select.camera(128,72)||select.present(b.Get(),true,true))return 187;
        if(!select.camera(128,72))return 188;
        pair(38);if(select.present(b.Get(),true,true))return 189;
        pair(40);if(select.present(b.Get(),true,true))return 190; // stale camera
        if(!select.camera(128,72))return 191;
        pair(42);if(select.present(b.Get(),true,true))return 192;
        if(!select.camera(128,72))return 193;
        pair(44);if(select.present(b.Get(),true,true)!=b.Get())return 194;
    }
    br.Reset();bb.Reset();b.Reset();a.Reset();DestroyWindow(windowB);DestroyWindow(windowA);
    return 0;
}
int main(){int r=run();if(r)std::fprintf(stderr,"frame surface probe check %d\n",r);return r;}
