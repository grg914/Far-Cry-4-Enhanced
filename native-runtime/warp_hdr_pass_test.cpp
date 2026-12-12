#include "hdr_pass.hpp"
#include <DirectXPackedVector.h>
#include <cmath>
#include <cstdio>
using Microsoft::WRL::ComPtr;
using DirectX::PackedVector::XMConvertHalfToFloat;
int run(ID3D11Device* d,ID3D11DeviceContext* c){
    fc4native::HdrPass pass;if(FAILED(pass.initialize(c)))return 2;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=2;desc.Height=1;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    float scene[]{1,1,1,1,8,4,2,1},ui[]{0,0,0,0,1,1,1,0.5f};
    D3D11_SUBRESOURCE_DATA sa{scene,32,0},sb{ui,32,0};
    ComPtr<ID3D11Texture2D> a,b,out,read;
    ComPtr<ID3D11ShaderResourceView> av,bv;
    if(FAILED(d->CreateTexture2D(&desc,&sa,a.GetAddressOf()))||FAILED(d->CreateTexture2D(&desc,&sb,b.GetAddressOf())))return 3;
    if(FAILED(d->CreateShaderResourceView(a.Get(),nullptr,av.GetAddressOf()))||FAILED(d->CreateShaderResourceView(b.Get(),nullptr,bv.GetAddressOf())))return 4;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11ShaderResourceView> outSrv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))||FAILED(d->CreateRenderTargetView(out.Get(),nullptr,rtv.GetAddressOf()))||FAILED(d->CreateShaderResourceView(out.Get(),nullptr,outSrv.GetAddressOf())))return 5;
    if(SUCCEEDED(pass.render(outSrv.Get(),bv.Get(),rtv.Get(),{})))return 6;
    if(SUCCEEDED(pass.render(av.Get(),bv.Get(),rtv.Get(),{0,203,180})))return 7;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11ShaderResourceView* before=av.Get();c->PSSetShaderResources(7,1,&before);
    if(FAILED(pass.render(av.Get(),bv.Get(),rtv.Get(),{})))return 8;
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11ShaderResourceView> after;c->PSGetShaderResources(7,1,after.GetAddressOf());
    if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||after.Get()!=before)return 9;
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,read.GetAddressOf())))return 10;
    c->CopyResource(read.Get(),out.Get());
    D3D11_MAPPED_SUBRESOURCE map{};if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 11;
    const auto* p=static_cast<const unsigned short*>(map.pData);
    float values[8]{};for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    const auto first=fc4::hdr::sceneToScRgb({1,1,1},{});
    const auto second=fc4::hdr::compositeUi(fc4::hdr::sceneToScRgb({8,4,2},{}),{1,1,1},0.5f,{});
    const float expected[]{first.r,first.g,first.b,1,second.r,second.g,second.b,1};
    for(unsigned i=0;i<8;++i)if(!std::isfinite(values[i])||std::fabs(values[i]-expected[i])>0.012f)return 12;
    if(values[0]<=1||values[4]<=values[5])return 13;
    // Repeat to exercise reusable shaders, state and constants.
    if(FAILED(pass.render(av.Get(),bv.Get(),rtv.Get(),{800,160,120})))return 14;
    // Calibrated scene exposure + near-black cutoff, then verify all pixels.
    // The fully opaque UI must be independent of scene exposure/black cutoff.
    const float newScene[]{0.001f,0.001f,0.001f,1,8,4,2,1};
    const float newUi[]{0,0,0,0,1,1,1,1};
    c->PSSetShaderResources(7,1,&before);
    c->UpdateSubresource(a.Get(),0,nullptr,newScene,32,0);
    c->UpdateSubresource(b.Get(),0,nullptr,newUi,32,0);
    const fc4::hdr::Settings calibrated{1000,200,160,1.f,0.5f};
    if(FAILED(pass.render(av.Get(),bv.Get(),rtv.Get(),calibrated)))return 21;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 22;
    p=static_cast<const unsigned short*>(map.pData);
    for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    for(unsigned i=0;i<8;++i){
        const float want=i<3?0.f:(i==3||i==7?1.f:2.f);
        if(!std::isfinite(values[i])||std::fabs(values[i]-want)>0.012f)return 23;
    }
    // Changing exposure affects bright scene data, not the opaque HUD.
    const float visibleScene[]{0.25f,0.125f,0.0625f,1,8,4,2,1};
    c->UpdateSubresource(a.Get(),0,nullptr,visibleScene,32,0);
    if(FAILED(pass.render(av.Get(),bv.Get(),rtv.Get(),calibrated)))return 24;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 25;
    p=static_cast<const unsigned short*>(map.pData);
    for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    const auto calibratedScene=fc4::hdr::sceneToScRgb({0.25f,0.125f,0.0625f},calibrated);
    const float expectedCalibrated[]{calibratedScene.r,calibratedScene.g,calibratedScene.b,1,2,2,2,1};
    for(unsigned i=0;i<8;++i)if(!std::isfinite(values[i])||std::fabs(values[i]-expectedCalibrated[i])>0.012f)return 26;
    if(SUCCEEDED(pass.render(av.Get(),bv.Get(),rtv.Get(),{1000,200,160,5,0})))return 27;
    // E10: non-default state and a ranged D3D11.1 constant buffer must
    // survive a private HDR draw, including bindings outside its two slots.
    ComPtr<ID3D11DeviceContext1> c1;if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return 28;
    D3D11_BUFFER_DESC cbDesc{};cbDesc.ByteWidth=1024;cbDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> priorCb;if(FAILED(d->CreateBuffer(&cbDesc,nullptr,priorCb.GetAddressOf())))return 29;
    D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
    if(FAILED(d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS,&options,sizeof(options))))return 30;
    auto* rawCb=priorCb.Get();UINT rangeFirst=16,rangeCount=16;
    if(options.ConstantBufferOffsetting)c1->PSSetConstantBuffers1(0,1,&rawCb,&rangeFirst,&rangeCount);
    else c->PSSetConstantBuffers(0,1,&rawCb);
    UINT beforeFirst=0,beforeCount=0;
    ComPtr<ID3D11Buffer> getCb;c1->PSGetConstantBuffers1(0,1,getCb.GetAddressOf(),&beforeFirst,&beforeCount);
    if(getCb.Get()!=priorCb.Get()||(options.ConstantBufferOffsetting&&(beforeFirst!=16||beforeCount!=16)))return 31;
    D3D11_RASTERIZER_DESC rdesc{};rdesc.FillMode=D3D11_FILL_WIREFRAME;rdesc.CullMode=D3D11_CULL_FRONT;rdesc.ScissorEnable=TRUE;rdesc.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> priorRs;if(FAILED(d->CreateRasterizerState(&rdesc,priorRs.GetAddressOf())))return 32;
    D3D11_VIEWPORT priorVp{1,2,4,8,0.2f,0.8f};
    c->RSSetState(priorRs.Get());c->RSSetViewports(1,&priorVp);
    D3D11_RECT priorRect{0,0,1,1};c->RSSetScissorRects(1,&priorRect);
    D3D11_BLEND_DESC bdesc{};auto& t=bdesc.RenderTarget[0];
    t.SrcBlend=t.SrcBlendAlpha=D3D11_BLEND_ONE;t.DestBlend=t.DestBlendAlpha=D3D11_BLEND_ZERO;
    t.BlendOp=t.BlendOpAlpha=D3D11_BLEND_OP_ADD;t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_GREEN;
    ComPtr<ID3D11BlendState> priorBlend;if(FAILED(d->CreateBlendState(&bdesc,priorBlend.GetAddressOf())))return 33;
    float factors[]{0.1f,0.2f,0.3f,0.4f};c->OMSetBlendState(priorBlend.Get(),factors,0x55555555u);
    D3D11_TEXTURE2D_DESC td{};td.Width=2;td.Height=1;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> oldTarget;ComPtr<ID3D11RenderTargetView> oldRtv;
    if(FAILED(d->CreateTexture2D(&td,nullptr,oldTarget.GetAddressOf()))||FAILED(d->CreateRenderTargetView(oldTarget.Get(),nullptr,oldRtv.GetAddressOf())))return 34;
    auto* old=oldRtv.Get();c->OMSetRenderTargets(1,&old,nullptr);
    auto* priorInput=bv.Get();c->PSSetShaderResources(0,1,&priorInput);
    if(FAILED(pass.render(av.Get(),bv.Get(),rtv.Get(),calibrated)))return 35;
    UINT afterFirst=0,afterCount=0;getCb.Reset();
    c1->PSGetConstantBuffers1(0,1,getCb.GetAddressOf(),&afterFirst,&afterCount);
    if(getCb.Get()!=priorCb.Get()||afterFirst!=beforeFirst||afterCount!=beforeCount)return 36;
    ComPtr<ID3D11RasterizerState> gotRs;c->RSGetState(gotRs.GetAddressOf());
    D3D11_VIEWPORT gotVp{};UINT nv=1;c->RSGetViewports(&nv,&gotVp);
    D3D11_RECT gotRect{};UINT nr=1;c->RSGetScissorRects(&nr,&gotRect);
    if(gotRs.Get()!=priorRs.Get()||nv!=1||gotVp.TopLeftX!=1||gotVp.Width!=4||gotVp.MinDepth!=0.2f||nr!=1||gotRect.right!=1)return 37;
    ComPtr<ID3D11BlendState> gotBlend;FLOAT gotFactors[4]{};UINT mask=0;c->OMGetBlendState(gotBlend.GetAddressOf(),gotFactors,&mask);
    if(gotBlend.Get()!=priorBlend.Get()||mask!=0x55555555u||gotFactors[2]!=factors[2])return 38;
    ComPtr<ID3D11RenderTargetView> gotRtv;c->OMGetRenderTargets(1,gotRtv.GetAddressOf(),nullptr);
    ComPtr<ID3D11ShaderResourceView> gotInput;c->PSGetShaderResources(0,1,gotInput.GetAddressOf());
    if(gotRtv.Get()!=oldRtv.Get()||gotInput.Get()!=priorInput)return 39;
    // Refuse an output alias in another stage; it must stay bound.
    auto* alias=outSrv.Get();c->VSSetShaderResources(17,1,&alias);
    if(pass.render(av.Get(),bv.Get(),rtv.Get(),calibrated)!=DXGI_ERROR_INVALID_CALL)return 40;
    ComPtr<ID3D11ShaderResourceView> gotAlias;c->VSGetShaderResources(17,1,gotAlias.GetAddressOf());
    if(gotAlias.Get()!=alias)return 41;
    ID3D11ShaderResourceView* nil=nullptr;c->VSSetShaderResources(17,1,&nil);
    // Refuse bound compute UAVs without changing their binding.
    td.Format=DXGI_FORMAT_R32_UINT;td.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> utex;ComPtr<ID3D11UnorderedAccessView> uav;
    if(FAILED(d->CreateTexture2D(&td,nullptr,utex.GetAddressOf()))||FAILED(d->CreateUnorderedAccessView(utex.Get(),nullptr,uav.GetAddressOf())))return 42;
    auto* rawUav=uav.Get();c->CSSetUnorderedAccessViews(3,1,&rawUav,nullptr);
    if(pass.render(av.Get(),bv.Get(),rtv.Get(),calibrated)!=DXGI_ERROR_INVALID_CALL)return 43;
    ComPtr<ID3D11UnorderedAccessView> gotUav;c->CSGetUnorderedAccessViews(3,1,gotUav.GetAddressOf());
    if(gotUav.Get()!=rawUav)return 44;
    ID3D11UnorderedAccessView* noUav=nullptr;c->CSSetUnorderedAccessViews(3,1,&noUav,nullptr);
    // Verify actual output while original wireframe, scissor and partial
    // color mask were bound; the private pass must not inherit them.
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 45;
    p=static_cast<const unsigned short*>(map.pData);
    for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    for(unsigned i=0;i<8;++i)if(!std::isfinite(values[i])||std::fabs(values[i]-expectedCalibrated[i])>0.012f)return 46;
    c->ClearState();return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    const int result=run(d.Get(),c.Get());
    if(result)std::fprintf(stderr,"HDR WARP fixture failed at check %d\n",result);
    return result;
}
