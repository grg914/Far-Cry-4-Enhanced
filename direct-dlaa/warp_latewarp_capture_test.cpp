#include "latewarp_capture.hpp"
#include "latewarp_hud_witness.hpp"
#include "latewarp_hud_composite.hpp"
#include "latewarp_query_boundary.hpp"
#include "../private-ngx/latewarp_submission.hpp"
#include "latewarp_present_pass.hpp"
#include "latewarp_fixed_layers.hpp"
#include "latewarp_hdr_range.hpp"
#include "latewarp_historical_join.hpp"
#include <vector>
#include <array>
#include <cstdio>
#include <cstring>
using Microsoft::WRL::ComPtr;
using fc4direct::LatewarpCapture;
void desc(ID3D11Texture2D* t,D3D11_TEXTURE2D_DESC* d) noexcept {t->GetDesc(d);}
// Different scene translations, identical display-space HUD. Odd sizes test
// the compute group edges; check every output byte and both original inputs.
bool compositeTest(ID3D11Device* d,ID3D11DeviceContext* c) {
    fc4direct::LatewarpHudComposite pass;
    constexpr unsigned w=17,h=11;
    using Bytes=std::array<unsigned char,4>;
    std::vector<Bytes> scene(w*h),ui(w*h),expected(w*h);
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    auto make=[&](const std::vector<Bytes>& pixels,ComPtr<ID3D11Texture2D>& tex,UINT extra=0){
        auto a=td;a.BindFlags|=extra;D3D11_SUBRESOURCE_DATA init{};init.pSysMem=pixels.data();init.SysMemPitch=w*4;
        return SUCCEEDED(d->CreateTexture2D(&a,&init,tex.GetAddressOf()));
    };
    auto read=[&](ID3D11Texture2D* tex,const std::vector<Bytes>& pixels,unsigned tolerance){
        auto a=td;a.Usage=D3D11_USAGE_STAGING;a.BindFlags=0;a.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> st;if(FAILED(d->CreateTexture2D(&a,nullptr,st.GetAddressOf())))return false;
        c->CopyResource(st.Get(),tex);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(st.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=w*4;
        for(unsigned y=0;good&&y<h;++y)for(unsigned x=0;x<w;++x){
            const auto* actual=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch+x*4;
            for(unsigned k=0;k<4;++k){int delta=int(actual[k])-int(pixels[y*w+x][k]);good&=delta>=-int(tolerance)&&delta<=int(tolerance);}
        }
        c->Unmap(st.Get(),0);return good;
    };
    for(unsigned mode=0;mode<2;++mode)for(unsigned shift:{0u,5u}){
        c->ClearState();
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            const unsigned i=y*w+x,sx=(x+shift)%w;
            scene[i]={static_cast<unsigned char>(sx*13),static_cast<unsigned char>(y*17),static_cast<unsigned char>(sx+y),255};
            const unsigned a=(x==4&&y==6)?255u:((x>=9&&y<=3)?128u:0u);
            ui[i]={static_cast<unsigned char>(mode?(240*a+127)/255:240),static_cast<unsigned char>(mode?(120*a+127)/255:120),0,static_cast<unsigned char>(a)};
            for(unsigned k=0;k<3;++k){
                unsigned v=(unsigned(ui[i][k])*(mode?255:a)+unsigned(scene[i][k])*(255-a)+127)/255;
                expected[i][k]=static_cast<unsigned char>(v>255?255:v);
            }expected[i][3]=255;
        }
        ComPtr<ID3D11Texture2D> s,u,oldOut,result;
        if(!make(scene,s)||!make(ui,u)||!make(scene,oldOut,D3D11_BIND_UNORDERED_ACCESS))return false;
        ComPtr<ID3D11ShaderResourceView> saved[2];ComPtr<ID3D11UnorderedAccessView> savedUav;
        if(FAILED(d->CreateShaderResourceView(u.Get(),nullptr,saved[0].GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(s.Get(),nullptr,saved[1].GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(oldOut.Get(),nullptr,savedUav.GetAddressOf())))return false;
        ID3D11ShaderResourceView* prior[]{saved[0].Get(),saved[1].Get()};
        c->CSSetShaderResources(0,2,prior);c->CSSetUnorderedAccessViews(0,1,savedUav.GetAddressOf(),nullptr);
        if(pass.submit(c,s.Get(),s.Get(),mode!=0,result)||result)return false;
        if(pass.submit(c,s.Get(),oldOut.Get(),mode!=0,result)||result)return false;
        if(!pass.submit(c,s.Get(),u.Get(),mode!=0,result)||!result||result.Get()==s.Get()||result.Get()==u.Get())return false;
        ComPtr<ID3D11ShaderResourceView> actual[2];ComPtr<ID3D11UnorderedAccessView> actualUav;
        c->CSGetShaderResources(0,1,actual[0].GetAddressOf());c->CSGetShaderResources(1,1,actual[1].GetAddressOf());
        c->CSGetUnorderedAccessViews(0,1,actualUav.GetAddressOf());
        if(actual[0].Get()!=prior[0]||actual[1].Get()!=prior[1]||actualUav.Get()!=savedUav.Get())return false;
        c->ClearState();
        if(!read(result.Get(),expected,1)||!read(s.Get(),scene,0)||!read(u.Get(),ui,0)||!read(oldOut.Get(),scene,0))return false;
    }
    return true;
}
// Asymmetric RGB pixels verify logical channel order for BGRA SRV.
bool bgraCompositeTest(ID3D11Device* d,ID3D11DeviceContext* c) {
    using Pixel=std::array<unsigned char,4>;
    fc4direct::LatewarpHudComposite pass;c->ClearState();
    D3D11_TEXTURE2D_DESC td{};td.Width=3;td.Height=1;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    const std::array<Pixel,3> scene{{{10,40,200,255},{90,20,10,255},{8,30,120,255}}};
    const std::array<Pixel,3> ui{{{220,30,5,0},{220,30,5,255},{0,20,240,128}}};
    const std::array<Pixel,3> expected{{{200,40,10,255},{220,30,5,255},{60,25,124,255}}};
    ComPtr<ID3D11Texture2D> s,u,out,stage;
    D3D11_SUBRESOURCE_DATA init{};init.SysMemPitch=12;init.pSysMem=scene.data();
    td.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    if(FAILED(d->CreateTexture2D(&td,&init,s.GetAddressOf())))return false;
    td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;init.pSysMem=ui.data();
    if(FAILED(d->CreateTexture2D(&td,&init,u.GetAddressOf()))||
       !pass.submit(c,s.Get(),u.Get(),false,out)||!out)return false;
    D3D11_TEXTURE2D_DESC actual{};out->GetDesc(&actual);
    if(actual.Format!=DXGI_FORMAT_R8G8B8A8_UNORM)return false;
    td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&td,nullptr,stage.GetAddressOf())))return false;
    c->CopyResource(stage.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
    bool good=m.pData&&m.RowPitch>=12;
    if(good)for(unsigned i=0;i<3;++i)for(unsigned k=0;k<4;++k){
        int delta=int(static_cast<const unsigned char*>(m.pData)[4*i+k])-int(expected[i][k]);good&=delta>=-1&&delta<=1;
    }
    c->Unmap(stage.Get(),0);return good;
}
// Exact binary16 fixtures: no tolerance that could conceal clipping,
// a double white scaling or loss of negative scRGB components.
bool hdrCompositeTest(ID3D11Device* d,ID3D11DeviceContext* c) {
    fc4direct::LatewarpHudComposite pass;
    fc4direct::LatewarpFixedLayers fixed;
    constexpr unsigned w=17,h=11;
    using Pixel=std::array<std::uint16_t,4>;
    constexpr std::uint16_t z=0,one=0x3c00,half=0x3800,quarter=0x3400;
    const Pixel background{0x4400,0xb800,0x4000,one}; // 4,-.5,2,1
    const Pixel straight{0x4000,half,0xbc00,half}; // 2,.5,-1,.5
    const Pixel premul{one,quarter,0xb800,half};
    const Pixel once{0x4200,z,half,one}; // 3,0,.5,1
    const Pixel twice{0x4100,quarter,0xb400,one}; // 2.5,.25,-.25,1
    const Pixel opaque{0x4800,0xbc00,half,one}; // 8,-1,.5,1
    std::vector<Pixel> scene(w*h,background),ui(w*h),expected(w*h),second(w*h);
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    auto make=[&](const std::vector<Pixel>& pixels,ComPtr<ID3D11Texture2D>& tex){
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=pixels.data();init.SysMemPitch=w*sizeof(Pixel);
        return SUCCEEDED(d->CreateTexture2D(&td,&init,tex.GetAddressOf()));
    };
    auto read=[&](ID3D11Texture2D* tex,const std::vector<Pixel>& pixels){
        D3D11_TEXTURE2D_DESC actual{};tex->GetDesc(&actual);
        if(actual.Format!=td.Format||actual.Width!=w||actual.Height!=h)return false;
        auto st=td;st.Usage=D3D11_USAGE_STAGING;st.BindFlags=0;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&st,nullptr,stage.GetAddressOf())))return false;
        c->CopyResource(stage.Get(),tex);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=w*sizeof(Pixel);
        for(unsigned y=0;good&&y<h;++y)good=std::memcmp(static_cast<const unsigned char*>(m.pData)+y*m.RowPitch,pixels.data()+y*w,w*sizeof(Pixel))==0;
        c->Unmap(stage.Get(),0);return good;
    };
    for(unsigned mode=0;mode<2;++mode){
        c->ClearState();
        for(unsigned i=0;i<w*h;++i){
            switch(i%3){
                case 0:ui[i]=mode?Pixel{z,z,z,z}:Pixel{0x4800,half,one,z};expected[i]=second[i]=background;break;
                case 1:ui[i]=mode?premul:straight;expected[i]=once;second[i]=twice;break;
                default:ui[i]=opaque;expected[i]=second[i]=opaque;break;
            }
        }
        ComPtr<ID3D11Texture2D> a,b,out,next,sdr;
        if(!make(scene,a)||!make(ui,b))return false;
        auto sd=td;sd.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        if(FAILED(d->CreateTexture2D(&sd,nullptr,sdr.GetAddressOf())))return false;
        if(pass.submit(c,a.Get(),b.Get(),mode!=0,out)||out||
           pass.submitScRgb(c,a.Get(),sdr.Get(),mode!=0,out)||out||
           pass.submitScRgb(c,a.Get(),a.Get(),mode!=0,out)||out)return false;
        if(!pass.submitScRgb(c,a.Get(),b.Get(),mode!=0,out)||!out||
           !pass.submitScRgb(c,out.Get(),b.Get(),mode!=0,next)||!next||
           out.Get()==a.Get()||out.Get()==b.Get()||next.Get()==out.Get())return false;
        if(!read(out.Get(),expected)||!read(next.Get(),second)||!read(a.Get(),scene)||!read(b.Get(),ui))return false;
        ComPtr<ID3D11Texture2D> another,joined;
        if(!make(ui,another))return false;
        fc4direct::FixedWarpLayer weapon{b.Get(),1,mode!=0,true};
        std::array<fc4direct::FixedWarpLayer,4> layers{};
        layers[0]={another.Get(),1,mode!=0,true};
        auto stale=weapon;stale.frame=2;
        auto unproven=weapon;unproven.coverageVerified=false;
        if(fixed.submit(c,a.Get(),1,true,true,stale,layers,1,joined)||joined||
           fixed.submit(c,a.Get(),1,true,true,unproven,layers,1,joined)||joined||
           fixed.submit(c,a.Get(),1,true,true,{},layers,1,joined)||joined||
           !fixed.submit(c,a.Get(),1,true,true,weapon,layers,1,joined)||!joined||
           !read(joined.Get(),second)||!read(another.Get(),ui))return false;
    }
    c->ClearState();return true;
}
bool hdrRangeTest(ID3D11Device* d,ID3D11DeviceContext* c) {
    fc4direct::LatewarpHdrRange pass;
    using Pixel=std::array<std::uint16_t,4>;
    constexpr unsigned w=9,h=3;
    const Pixel source{0x4400,0xb400,0x3800,0x3c00}; // 4,-.25,.5,1
    const Pixel encoded{0x3600,0x2f00,0x3100,0x3c00};
    const Pixel bad{0x4c00,0,0,0x3c00}; // 16 exceeds domain
    std::vector<Pixel> input(w*h,source);input.back()=bad;
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{};init.pSysMem=input.data();init.SysMemPitch=w*sizeof(Pixel);
    ComPtr<ID3D11Texture2D> src,packed,restored;
    if(FAILED(d->CreateTexture2D(&td,&init,src.GetAddressOf()))||
       !pass.submit(c,src.Get(),true,packed)||!pass.submit(c,packed.Get(),false,restored))return false;
    auto read=[&](ID3D11Texture2D* tex,const Pixel& expected,bool poison){
        auto st=td;st.Usage=D3D11_USAGE_STAGING;st.BindFlags=0;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&st,nullptr,stage.GetAddressOf())))return false;
        c->CopyResource(stage.Get(),tex);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=w*sizeof(Pixel);
        for(unsigned y=0;good&&y<h;++y)for(unsigned x=0;x<w;++x){
            Pixel actual{};std::memcpy(actual.data(),static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*sizeof(Pixel),sizeof(Pixel));
            if(y==h-1&&x==w-1){
                if(poison){for(auto v:actual)good&=(v&0x7c00u)==0x7c00u&&(v&0x03ffu)!=0;}
                else good&=actual==bad;
            }else good&=actual==expected;
        }
        c->Unmap(stage.Get(),0);return good;
    };
    return read(src.Get(),source,false)&&read(packed.Get(),encoded,true)&&read(restored.Get(),source,true);
}
bool queryBoundaryTest(ID3D11Device* d,ID3D11DeviceContext* c) {
    fc4native::NativeActiveQueries q;
    std::uint64_t epoch=99;
    if(!fc4direct::latewarpQueryBoundary(c,c,q,epoch)||epoch!=0||
       fc4direct::latewarpQueryBoundary(c,nullptr,q,epoch))return false;
    D3D11_QUERY_DESC desc{};desc.Query=D3D11_QUERY_OCCLUSION;
    ComPtr<ID3D11Query> query;if(FAILED(d->CreateQuery(&desc,query.GetAddressOf())))return false;
    q.begin(query.Get());c->Begin(query.Get());
    if(fc4direct::latewarpQueryBoundary(c,c,q,epoch)||!q.knownActive())return false;
    c->End(query.Get());q.end(query.Get());
    if(q.clearSince(0)||!fc4direct::latewarpQueryBoundary(c,c,q,epoch)||epoch!=1)return false;
    desc.Query=D3D11_QUERY_OCCLUSION_PREDICATE;
    ComPtr<ID3D11Predicate> pred;if(FAILED(d->CreatePredicate(&desc,pred.GetAddressOf())))return false;
    q.begin(pred.Get());c->Begin(pred.Get());c->End(pred.Get());q.end(pred.Get());
    c->SetPredication(pred.Get(),TRUE);
    if(fc4direct::latewarpQueryBoundary(c,c,q,epoch))return false;
    ComPtr<ID3D11Predicate> actual;BOOL value=FALSE;c->GetPredication(actual.GetAddressOf(),&value);
    if(actual.Get()!=pred.Get()||!value)return false;
    c->SetPredication(nullptr,FALSE);
    if(!fc4direct::latewarpQueryBoundary(c,c,q,epoch)||epoch!=2)return false;
    q.opaqueExecution();
    return !fc4direct::latewarpQueryBoundary(c,c,q,epoch)&&q.lossMask()==fc4native::NativeActiveQueries::opaqueList;
}
// Synthetic backend only: copies scene unchanged, records actual API
// handoff; never claims NGX inference or an independent game pose.
class TestWarpBackend final:public fc4direct::Backend {
public:
    bool fail{};unsigned calls{};
    HRESULT prepare(ID3D11DeviceContext*,UINT,UINT,UINT,UINT)noexcept override{return E_NOTIMPL;}
    HRESULT evaluate(ID3D11DeviceContext*,const fc4direct::BackendInputs&)noexcept override{return E_NOTIMPL;}
    void release(ID3D11DeviceContext*)noexcept override{}
    bool prepareLatewarp(ID3D11DeviceContext*,UINT,UINT,const fc4direct::WarpLiveBoundary& b)noexcept override{return b.verified();}
    bool evaluateLatewarp(ID3D11DeviceContext* c,const fc4warp::Inputs<ID3D11Texture2D>& in,const fc4direct::WarpLiveBoundary& b)noexcept override{
        ++calls;if(fail||!b.verified()||in.frame!=b.frame||in.depthConvention!=fc4warp::DepthConvention::reverseZ||
            !in.ui||!in.depth||!in.motion||!in.output||!in.scene)return false;
        c->CopyResource(in.output,in.scene);return true;
    }
};
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    D3D11_TEXTURE2D_DESC td{};td.Width=8;td.Height=8;td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
    td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::array<ComPtr<ID3D11Texture2D>,4> t;
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
    for(unsigned i=0;i<4;++i){td.Format=formats[i];td.BindFlags=D3D11_BIND_SHADER_RESOURCE|(i<2?D3D11_BIND_RENDER_TARGET:0);if(i==2)td.Width=td.Height=4;
        if(FAILED(d->CreateTexture2D(&td,nullptr,t[i].GetAddressOf())))return 1;}
    std::array<float,16> initialDepth{};initialDepth.fill(.5f);
    std::array<unsigned,16> initialMotion{};
    c->UpdateSubresource(t[2].Get(),0,nullptr,initialDepth.data(),16,0);
    c->UpdateSubresource(t[3].Get(),0,nullptr,initialMotion.data(),16,0);
    LatewarpCapture cap;using Seam=LatewarpCapture::Seam;
    auto capture=[&](unsigned frame){return cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),frame,Seam::engineEnlarge,desc);};
    if(cap.capture(c.Get(),t[0].Get(),t[1].Get(),t[2].Get(),t[3].Get(),1,Seam::compose,desc))return 1;
    if(!capture(1)||cap.before()||cap.finish(c.Get(),t[0].Get(),2,desc))return 1;
    if(!capture(2)||capture(2)||cap.finish(c.Get(),t[0].Get(),2,desc))return 1;
    if(!capture(3)||cap.finish(c.Get(),t[1].Get(),3,desc))return 1;
    std::array<unsigned,64> before{},after{};before.fill(0xff221144);after.fill(0xff775533);
    c->UpdateSubresource(t[0].Get(),0,nullptr,before.data(),32,0);
    if(!capture(4))return 1;
    c->UpdateSubresource(t[0].Get(),0,nullptr,after.data(),32,0);
    if(!cap.finish(c.Get(),t[0].Get(),4,desc)||!cap.before()||!cap.after()||!cap.depth()||!cap.motion())return 1;
    // The actual paired capture must join only its own frame to display guides.
    fc4direct::LatewarpDisplayGuides guides;fc4direct::LatewarpDisplayGuidePair pair{};
    if(cap.prepareDisplayGuides(c.Get(),3,guides,pair)||pair.frame||
       !cap.prepareDisplayGuides(c.Get(),4,guides,pair)||pair.frame!=4)return 16;
    D3D11_TEXTURE2D_DESC gd{},gm{};pair.depth->GetDesc(&gd);pair.motion->GetDesc(&gm);
    if(gd.Width!=8||gd.Height!=8||gm.Width!=8||gm.Height!=8||gd.Format!=formats[2]||gm.Format!=formats[3])return 17;
    td.Width=td.Height=8;td.Format=formats[0];td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&td,nullptr,stage.GetAddressOf())))return 1;
    for(unsigned i=0;i<2;++i){c->CopyResource(stage.Get(),i?cap.after():cap.before());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool equal=true;for(unsigned y=0;y<8;++y)equal&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,(i?after:before).data()+y*8,32)==0;
        c->Unmap(stage.Get(),0);if(!equal)return 1;}
    // Real WARP bindings and source snapshot; no claim of shader semantics.
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11BlendState> blend;
    D3D11_BLEND_DESC bd{};auto& b=bd.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_ONE;
    b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D11_BLEND_OP_ADD;
    b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.RenderTargetWriteMask=15;
    if(FAILED(d->CreateRenderTargetView(t[0].Get(),nullptr,rtv.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(t[1].Get(),nullptr,srv.GetAddressOf()))||
       FAILED(d->CreateBlendState(&bd,blend.GetAddressOf())))return 2;
    c->UpdateSubresource(t[1].Get(),0,nullptr,before.data(),32,0);
    cap.invalidate();if(!capture(5))return 3;
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    D3D11_VIEWPORT vp{0,0,8,8,0,1};c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
    cap.noteDraw(c.Get(),true,desc);
    if(!cap.finish(c.Get(),t[0].Get(),5,desc)||cap.tailDraws()!=1||!cap.hudSourceCandidate())return 4;
    c->CopyResource(stage.Get(),cap.hudSourceCandidate());D3D11_MAPPED_SUBRESOURCE hm{};
    if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&hm)))return 5;
    bool equal=true;for(unsigned y=0;y<8;++y)equal&=std::memcmp(static_cast<unsigned char*>(hm.pData)+y*hm.RowPitch,before.data()+y*8,32)==0;
    c->Unmap(stage.Get(),0);if(!equal)return 6;
    cap.invalidate();if(!capture(6))return 7;cap.noteDraw(c.Get(),true,desc);cap.noteDraw(c.Get(),true,desc);
    if(!cap.finish(c.Get(),t[0].Get(),6,desc)||cap.hudSourceCandidate()||cap.tailDraws()!=2||cap.hudLayerCount()!=2||cap.hudLayer(0)==cap.hudLayer(1))return 8;
    cap.invalidate();if(!capture(7))return 9;cap.noteDraw(c.Get(),true,desc);cap.noteOpaque();
    if(!cap.finish(c.Get(),t[0].Get(),7,desc)||cap.hudSourceCandidate()||!cap.tailOpaque())return 10;
    // Exercise real staging/readback and exact RGB algebra for both modes.
    // These CPU-authored expected bytes are not a Dunia shader qualification.
    fc4direct::LatewarpHudWitness witness;
    using Status=fc4direct::LatewarpHudWitness::Status;
    for(unsigned mode=0;mode<3;++mode){
        c->ClearState();cap.invalidate();
        std::array<unsigned,64> base{},ui{},final{};
        base.fill(0xff646464);ui.fill(mode==0?0x80323232:0x80646464);
        final.fill(0xff646464); // 50 + round(100*127/255) = 100; replace base for visible witness.
        base.fill(0xff141414);final.fill(0xff3c3c3c); // 50 + 10 = 60
        if(mode==2)final[17]=0xff000000;
        c->UpdateSubresource(t[0].Get(),0,nullptr,base.data(),32,0);
        c->UpdateSubresource(t[1].Get(),0,nullptr,ui.data(),32,0);
        if(!capture(10+mode))return 11;
        ComPtr<ID3D11BlendState> blendMode;b.SrcBlend=mode==0?D3D11_BLEND_ONE:D3D11_BLEND_SRC_ALPHA;
        if(FAILED(d->CreateBlendState(&bd,blendMode.GetAddressOf())))return 12;
        c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blendMode.Get(),nullptr,0xffffffffu);
        c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
        cap.noteDraw(c.Get(),true,desc);
        c->ClearState();c->UpdateSubresource(t[0].Get(),0,nullptr,final.data(),32,0);
        if(!cap.finish(c.Get(),t[0].Get(),10+mode,desc)||witness.begin(c.Get(),cap,11+mode)||!witness.begin(c.Get(),cap,10+mode))return 13;
        cap.invalidate();c->Flush();fc4direct::LatewarpHudWitness::Report report{};
        auto result=Status::pending;const auto start=GetTickCount64();
        while(result==Status::pending&&GetTickCount64()-start<2000){result=witness.poll(c.Get(),report);if(result==Status::pending)Sleep(1);}
        if(result!=(mode==2?Status::mismatch:Status::agrees)||report.pixels!=64||report.partialAlpha!=64||
           report.visibleChange!=64||report.mismatches!=(mode==2?1u:0u)||report.frame!=10+mode)return 14;
        if(!report.guidesPrepared||report.guidesNative||report.guideWidth!=8||report.guideHeight!=8||
           !report.gpuSubmitted||!report.gpuCompared||report.gpuExpectedMismatch||report.gpuAlphaMismatch||
           report.gpuNativeMismatch!=(mode==2?1u:0u))return 19;
    }
    // Full private handoff with WARP copy-only backend, same-frame HUD
    // composition and final copy to exact synthetic target. Failed dispatch
    // and stale/foreign/duplicate publication leave the target untouched.
    c->ClearState();cap.invalidate();
    std::array<unsigned,64> basePixels{},hudPixels{},finalPixels{};
    basePixels.fill(0xff141414);hudPixels.fill(0x80323232);finalPixels.fill(0xff3c3c3c);
    c->UpdateSubresource(t[0].Get(),0,nullptr,basePixels.data(),32,0);
    c->UpdateSubresource(t[1].Get(),0,nullptr,hudPixels.data(),32,0);
    if(!capture(20))return 25;
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());cap.noteDraw(c.Get(),true,desc);
    c->ClearState();c->UpdateSubresource(t[0].Get(),0,nullptr,finalPixels.data(),32,0);
    if(!cap.finish(c.Get(),t[0].Get(),20,desc))return 26;
    fc4direct::WarpLiveBoundary proof{20,true,true,true,true,true,true,true,false};
    fc4direct::QualifiedWarpMatrices matrices{};
    for(unsigned i=0;i<4;++i)matrices.targetView[i*5]=matrices.renderedView[i*5]=1.f;
    matrices.targetProjection={1,0,0,0,0,1,0,0,0,0,.001f,-1,0,0,.1f,0};
    matrices.renderedProjection=matrices.targetProjection;
    TestWarpBackend mock;fc4direct::LatewarpPresentPass pass;ComPtr<ID3D11Texture2D> composed;
    fc4direct::WarpSceneProof scene{};
    auto qualifyScene=[&](){
        for(auto* words:{&scene.renderedWords,&scene.lateWords}){
            auto& w=*words;
            w[208]=w[209]=8;
            for(unsigned i=0;i<4;++i)w[104+5*i]=w[140+5*i]=1.f;
            for(unsigned i=0;i<16;++i)
                w[120+i]=w[176+i]=w[192+i]=matrices.renderedProjection[(i%4)*4+i/4];
        }
        scene.rendered={1,2,3,4,proof.frame,100,9,false,true,false};
        scene.late={1,2,3,4,proof.frame,101,10,true,true,false};
        scene.presentSequence=102;scene.generation=cap.captureGeneration();
        scene.worldOnly=true;scene.foreground=fc4direct::Foreground::absent;
    };
    auto verifyLayers=[&](const fc4direct::FixedWarpLayer* fixed,Status expected){
        if(!witness.begin(c.Get(),cap,proof.frame,fixed))return false;
        c->Flush();fc4direct::LatewarpHudWitness::Report report{};
        auto result=Status::pending;const auto start=GetTickCount64();
        while(result==Status::pending&&GetTickCount64()-start<2000){
            result=witness.poll(c.Get(),report,&cap);
            if(result==Status::pending)Sleep(1);
        }
        return result==expected&&report.foreground==(fixed!=nullptr)&&cap.hudReadyForWarp()==(expected==Status::agrees);
    };
    qualifyScene();
    if(cap.hudReadyForWarp()||pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||
       !verifyLayers(nullptr,Status::agrees))return 107;
    scene.late.inputConsumed=9;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 92;
    qualifyScene();scene.foreground=fc4direct::Foreground::separate;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 93;
    qualifyScene();scene.worldOnly=false;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 94;
    qualifyScene();proof.nativeWithoutSr=true;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 95;
    proof.nativeWithoutSr=false;
    proof.independentLatePose=false;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||composed)return 27;
    proof.independentLatePose=true;
    proof.fp16Qualification=true;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||composed)return 49;
    proof.fp16Qualification=false;proof.poisonQualification=true;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||composed)return 50;
    proof.poisonQualification=false;proof.synchronousQualification=true;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||composed)return 51;
    proof.synchronousQualification=false;
    matrices.targetProjection[0]=2.f;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls||composed)return 45;
    // Identical non-default focal scales are allowed; do not reset FOV.
    matrices.renderedProjection[0]=2.f;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 106;
    matrices.renderedProjection[5]=matrices.targetProjection[5]=2.f;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls)return 112;
    qualifyScene();mock.fail=true;
    if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||composed||mock.calls!=1)return 28;
    mock.fail=false;
    fc4native::NativeActiveQueries publicationQueries;
    fc4direct::WarpPublicationStamp stamp{};
    if(!fc4direct::beginWarpPublication(c.Get(),c.Get(),publicationQueries,cap,20,stamp))return 67;
    ComPtr<ID3D11Texture2D> unrelated;
    D3D11_TEXTURE2D_DESC other{};t[0]->GetDesc(&other);other.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    if(FAILED(d->CreateTexture2D(&other,nullptr,unrelated.GetAddressOf())))return 108;
    auto badStamp=stamp;++badStamp.generation;
    if(!pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||!composed||mock.calls!=2||
       fc4direct::finishWarpPublication(c.Get(),c.Get(),publicationQueries,cap,t[0].Get(),unrelated.Get(),stamp,true,desc)||
       cap.publishQualified(c.Get(),t[1].Get(),composed.Get(),20,desc)||
       cap.publishQualified(c.Get(),t[0].Get(),composed.Get(),19,desc)||
       fc4direct::finishWarpPublication(c.Get(),c.Get(),publicationQueries,cap,t[0].Get(),composed.Get(),badStamp,true,desc)||
       fc4direct::finishWarpPublication(c.Get(),c.Get(),publicationQueries,cap,t[0].Get(),composed.Get(),stamp,false,desc)||
       !fc4direct::finishWarpPublication(c.Get(),c.Get(),publicationQueries,cap,t[0].Get(),composed.Get(),stamp,true,desc)||
       cap.publishQualified(c.Get(),t[0].Get(),composed.Get(),20,desc))return 29;
    c->CopyResource(stage.Get(),t[0].Get());D3D11_MAPPED_SUBRESOURCE out{};
    if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&out)))return 30;
    bool finalGood=true;
    for(unsigned y=0;y<8;++y)finalGood&=std::memcmp(static_cast<unsigned char*>(out.pData)+y*out.RowPitch,finalPixels.data()+y*8,32)==0;
    c->Unmap(stage.Get(),0);if(!finalGood)return 31;
    // Exact historical digest/length mapping, synthetic producer bindings.
    for(unsigned i=0;i<4;++i)if(fc4direct::warpHudVertexRole(fc4direct::kWarpHudVertexHashes[i],fc4direct::kWarpHudVertexBytes[i])!=(1u<<i)||
        fc4direct::warpHudVertexRole(fc4direct::kWarpHudVertexHashes[i],fc4direct::kWarpHudVertexBytes[i]+1))return 32;
    unsigned char altered[32]{};std::memcpy(altered,fc4direct::kWarpHudVertexHashes[0],32);altered[31]^=1;
    if(fc4direct::warpHudVertexRole(altered,fc4direct::kWarpHudVertexBytes[0]))return 33;
    ComPtr<ID3D11RenderTargetView> uiRtv;
    if(FAILED(d->CreateRenderTargetView(t[1].Get(),nullptr,uiRtv.GetAddressOf())))return 34;
    for(unsigned mode=0;mode<6;++mode){
        c->ClearState();cap.invalidate();const unsigned f=30+mode;
        c->OMSetRenderTargets(1,uiRtv.GetAddressOf(),nullptr);
        cap.noteHudProducer(c.Get(),mode==1?f-1:f,1,desc);
        cap.noteHudProducer(c.Get(),mode==1?f-1:f,4,desc);
        if(mode==2)cap.noteWrite(t[1].Get());
        if(mode==3)cap.noteOpaque();
        if(mode==4)cap.noteHudProducer(c.Get(),f,0,desc); // unknown draw to tracked UI target
        if(mode==5){c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);cap.noteHudProducer(c.Get(),f,0,desc);} // unrelated target
        c->ClearState();if(!capture(f))return 35;
        c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
        c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
        cap.noteDraw(c.Get(),true,desc);
        if(!cap.finish(c.Get(),t[0].Get(),f,desc)||!cap.hudSourceCandidate()||
           cap.sourceHudRoleLeads()!=((mode==0||mode==5)?5u:0u)||cap.directHudRoleLeads())return 36;
    }
    // Mixed straight/premultiplied layers, same original texture rewritten
    // between passes: copies are independent and order is not commutative.
    c->ClearState();cap.invalidate();
    std::array<unsigned,64> multiBase{},firstUi{},secondUi{},multiFinal{};
    multiBase.fill(0xff141414);firstUi.fill(0x80323232);secondUi.fill(0x80c8c8c8);
    // 20 -> 60 (premultiplied) -> 130 (straight), quantize per pass.
    multiFinal.fill(0xff828282);
    c->UpdateSubresource(t[0].Get(),0,nullptr,multiBase.data(),32,0);
    c->UpdateSubresource(t[1].Get(),0,nullptr,firstUi.data(),32,0);
    if(!capture(40))return 39;
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
    cap.noteDraw(c.Get(),true,desc);
    c->ClearState();c->UpdateSubresource(t[1].Get(),0,nullptr,secondUi.data(),32,0);cap.noteWrite(t[1].Get());
    ComPtr<ID3D11BlendState> straight;b.SrcBlend=D3D11_BLEND_SRC_ALPHA;
    if(FAILED(d->CreateBlendState(&bd,straight.GetAddressOf())))return 40;
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(straight.Get(),nullptr,0xffffffffu);
    c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());cap.noteDraw(c.Get(),true,desc);
    c->ClearState();c->UpdateSubresource(t[0].Get(),0,nullptr,multiFinal.data(),32,0);
    if(!cap.finish(c.Get(),t[0].Get(),40,desc)||cap.hudLayerCount()!=2||cap.hudSourceCandidate()||
       !cap.layerPremultiplied(0)||cap.layerPremultiplied(1)||!witness.begin(c.Get(),cap,40))return 41;
    c->Flush();fc4direct::LatewarpHudWitness::Report multiReport{};
    auto multiStatus=Status::pending;const auto multiStart=GetTickCount64();
    while(multiStatus==Status::pending&&GetTickCount64()-multiStart<2000){multiStatus=witness.poll(c.Get(),multiReport);if(multiStatus==Status::pending)Sleep(1);}
    if(multiStatus!=Status::agrees||multiReport.layers!=2||multiReport.pixels!=64||multiReport.mismatches||
       !multiReport.gpuCompared||multiReport.gpuExpectedMismatch||multiReport.gpuNativeMismatch||multiReport.gpuAlphaMismatch)return 42;
    // One rejected or excess draw must invalidate the entire layer list.
    for(unsigned mode=0;mode<2;++mode){
        c->ClearState();cap.invalidate();const unsigned f=41+mode;
        if(!capture(f))return 43;
        c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
        c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
        for(unsigned i=0;i<(mode?5u:3u);++i)cap.noteDraw(c.Get(),mode||i!=1,desc);
        if(!cap.finish(c.Get(),t[0].Get(),f,desc)||cap.hudLayerCount()||witness.begin(c.Get(),cap,f))return 44;
    }
    // Verify both SDR display routes and both grade targets without
    // creating a second presenter. The backbuffer is still D3D11 here.
    using Route=fc4direct::WarpPresentationRoute;
    for(unsigned mode=0;mode<4;++mode){
        c->ClearState();cap.invalidate();const unsigned f=50+mode;
        Route route{bool(mode&1),false,bool(mode&2),false};
        if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),f,Seam::compose,desc,route)||
           !cap.finish(c.Get(),t[0].Get(),f,desc,route)||!cap.presentationRoute().same(route))return 46;
    }
    for(unsigned mode=0;mode<3;++mode){
        cap.invalidate();Route old{},changed{};
        if(mode==0)changed.dx12=true;
        if(mode==1)changed.finalPost=true;
        if(mode==2){changed.dx12=true;changed.hdrRequested=true;}
        if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),54+mode,Seam::compose,desc,old)||
           cap.finish(c.Get(),t[0].Get(),54+mode,desc,changed)||cap.pairedFrame(54+mode))return 47;
    }
    for(Route hdr:{Route{true,true,false,false},Route{false,false,false,true}}){
        c->ClearState();cap.invalidate();
        if(cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),57,Seam::compose,desc,hdr))return 48;
        if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),58,Seam::compose,desc,hdr,true)||
           !cap.finish(c.Get(),t[0].Get(),58,desc,hdr)||!cap.diagnosticOnly()||cap.rgbaPublicationCandidate()||
           !witness.begin(c.Get(),cap,58))return 118;
        c->Flush();fc4direct::LatewarpHudWitness::Report report{};
        auto status=Status::pending;const auto start=GetTickCount64();
        while(status==Status::pending&&GetTickCount64()-start<2000){status=witness.poll(c.Get(),report,&cap);if(status==Status::pending)Sleep(1);}
        fc4direct::WarpPublicationStamp denied{};
        if(status!=Status::noHudAgrees||!report.preHdrDiagnostic||cap.hudReadyForWarp()||
           fc4direct::beginWarpPublication(c.Get(),c.Get(),publicationQueries,cap,58,denied))return 119;
    }
    {
        D3D11_VIEWPORT v[2]={{0,0,8,8,0,1},{0,0,8,8,.8f,1}};
        if(!fc4direct::warpRestrictedDepthViewport(v,2)||fc4direct::warpRestrictedDepthViewport(v,1))return 120;
        v[1].Width=0;if(fc4direct::warpRestrictedDepthViewport(v,2))return 121;
        v[1].Width=8;v[1].MinDepth=-1;if(fc4direct::warpRestrictedDepthViewport(v,2))return 122;
    }
    // A hidden native HUD is not a malformed HUD layer. Exact RGBA
    // equality is required before the private copy-only handoff can publish.
    for(unsigned mode=0;mode<3;++mode){
        c->ClearState();cap.invalidate();const unsigned f=60+mode;
        std::array<unsigned,64> plain{},changed{};plain.fill(0x80141414);changed=plain;
        if(mode==1)changed[3]^=0x01000000u; // alpha-only difference
        c->UpdateSubresource(t[0].Get(),0,nullptr,plain.data(),32,0);
        if(!capture(f))return 52;
        c->UpdateSubresource(t[0].Get(),0,nullptr,changed.data(),32,0);
        if(mode==2)cap.noteOpaque();
        if(!cap.finish(c.Get(),t[0].Get(),f,desc)||cap.hudAbsentCandidate()!=(mode!=2))return 53;
        proof.frame=f;qualifyScene();composed.Reset();const auto calls=mock.calls;
        if(cap.hudReadyForWarp()||pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls!=calls||composed)return 57;
        if(mode==2){if(witness.begin(c.Get(),cap,f))return 54;continue;}
        if(!witness.begin(c.Get(),cap,f))return 55;
        c->Flush();fc4direct::LatewarpHudWitness::Report emptyReport{};
        auto emptyStatus=Status::pending;const auto started=GetTickCount64();
        while(emptyStatus==Status::pending&&GetTickCount64()-started<2000){emptyStatus=witness.poll(c.Get(),emptyReport,&cap);if(emptyStatus==Status::pending)Sleep(1);}
        if(emptyStatus!=(mode?Status::mismatch:Status::noHudAgrees)||emptyReport.layers||
           emptyReport.pixels!=64||emptyReport.mismatches!=(mode?1u:0u)||!emptyReport.gpuCompared)return 56;
        if(cap.hudAbsentQualified()!=(mode==0))return 58;
        if(mode==0){
            if(!pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||!composed||mock.calls!=calls+1||
               !cap.publishQualified(c.Get(),t[0].Get(),composed.Get(),f,desc)||
               cap.publishQualified(c.Get(),t[0].Get(),composed.Get(),f,desc))return 59;
            c->CopyResource(stage.Get(),t[0].Get());D3D11_MAPPED_SUBRESOURCE m{};
            if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 60;
            bool good=true;for(unsigned y=0;y<8;++y)good&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,plain.data()+y*8,32)==0;
            c->Unmap(stage.Get(),0);if(!good)return 60;
        }else if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls!=calls||composed)return 61;
        cap.invalidate();if(cap.hudAbsentQualified()||cap.hudReadyForWarp())return 62;
    }
    // Even a successful old witness must not qualify a new capture with
    // the same nominal frame number (resize/reset/reuse regression).
    c->ClearState();cap.invalidate();
    c->UpdateSubresource(t[0].Get(),0,nullptr,before.data(),32,0);
    if(!capture(65)||!cap.finish(c.Get(),t[0].Get(),65,desc)||!witness.begin(c.Get(),cap,65))return 63;
    cap.invalidate();if(!capture(65)||!cap.finish(c.Get(),t[0].Get(),65,desc))return 63;
    c->Flush();fc4direct::LatewarpHudWitness::Report staleReport{};auto staleStatus=Status::pending;const auto staleStart=GetTickCount64();
    while(staleStatus==Status::pending&&GetTickCount64()-staleStart<2000){staleStatus=witness.poll(c.Get(),staleReport,&cap);if(staleStatus==Status::pending)Sleep(1);}
    if(staleStatus!=Status::noHudAgrees||cap.hudAbsentQualified()||cap.hudReadyForWarp())return 64;
    c->ClearState();cap.release();if(cap.before()||cap.after()||cap.depth()||cap.motion())return 1;
    if(!compositeTest(d.Get(),c.Get()))return 15;
    if(!bgraCompositeTest(d.Get(),c.Get()))return 76;
    {
        c->ClearState();
        D3D11_TEXTURE2D_DESC a{};t[0]->GetDesc(&a);a.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        a.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> bgra;
        if(FAILED(d->CreateTexture2D(&a,nullptr,bgra.GetAddressOf())))return 77;
        std::array<unsigned,64> pixels{};pixels.fill(0xffc8280au);
        c->UpdateSubresource(bgra.Get(),0,nullptr,pixels.data(),32,0);
        if(!cap.capture(c.Get(),bgra.Get(),bgra.Get(),t[2].Get(),t[3].Get(),80,Seam::finalBlit,desc)||
           !cap.finish(c.Get(),bgra.Get(),80,desc)||cap.rgbaPublicationCandidate()||
           !witness.begin(c.Get(),cap,80))return 78;
        c->Flush();fc4direct::LatewarpHudWitness::Report report{};auto result=Status::pending;
        const auto start=GetTickCount64();
        while(result==Status::pending&&GetTickCount64()-start<2000){result=witness.poll(c.Get(),report,&cap);if(result==Status::pending)Sleep(1);}
        if(result!=Status::noHudAgrees||report.pixels!=64||report.mismatches||cap.hudAbsentQualified()||cap.hudReadyForWarp())return 79;
        proof.frame=80;composed.Reset();const auto calls=mock.calls;
        if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls!=calls||composed||
           cap.publishQualified(c.Get(),bgra.Get(),t[1].Get(),80,desc))return 80;
        cap.release();
    }
    // Native-sized guides, no SR/NR, world + opaque fixed foreground +
    // half-transparent HUD. The final pixel must retain this exact order.
    {
        c->ClearState();cap.release();composed.Reset();
        ComPtr<ID3D11Texture2D> native[2],foreground;
        D3D11_TEXTURE2D_DESC a{};t[0]->GetDesc(&a);
        if(FAILED(d->CreateTexture2D(&a,nullptr,foreground.GetAddressOf())))return 96;
        std::array<unsigned,64> green{},red{},zero{};
        green.fill(0xff00ff00u);red.fill(0x800000ffu);
        c->UpdateSubresource(foreground.Get(),0,nullptr,green.data(),32,0);
        c->UpdateSubresource(t[1].Get(),0,nullptr,red.data(),32,0);
        c->UpdateSubresource(t[0].Get(),0,nullptr,basePixels.data(),32,0);
        a.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        for(unsigned i=0;i<2;++i){
            a.Format=formats[2+i];
            if(FAILED(d->CreateTexture2D(&a,nullptr,native[i].GetAddressOf())))return 97;
            c->UpdateSubresource(native[i].Get(),0,nullptr,zero.data(),32,0);
        }
        if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),native[0].Get(),native[1].Get(),81,Seam::compose,desc))return 98;
        c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(straight.Get(),nullptr,0xffffffffu);
        c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());cap.noteDraw(c.Get(),true,desc);
        c->ClearState();
        finalPixels.fill(0xff007f80u);
        c->UpdateSubresource(t[0].Get(),0,nullptr,finalPixels.data(),32,0);
        if(!cap.finish(c.Get(),t[0].Get(),81,desc)||cap.hudLayerCount()!=1)return 99;
        proof.frame=81;proof.nativeWithoutSr=true;qualifyScene();
        scene.foreground=fc4direct::Foreground::separate;
        scene.viewmodel={foreground.Get(),80,false,true};
        const auto calls=mock.calls;
        if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls!=calls)return 100;
        if(witness.begin(c.Get(),cap,81,&scene.viewmodel)||!verifyLayers(nullptr,Status::mismatch))return 109;
        scene.viewmodel.frame=81;
        if(!verifyLayers(&scene.viewmodel,Status::agrees))return 110;
        scene.viewmodel.premultiplied=true;
        if(pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||mock.calls!=calls)return 111;
        scene.viewmodel.premultiplied=false;
        // Recycling the producer after qualification cannot change the private pixels.
        c->UpdateSubresource(foreground.Get(),0,nullptr,zero.data(),32,0);
        if(!pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)||!composed||mock.calls!=calls+1)return 101;
        c->CopyResource(stage.Get(),composed.Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 102;
        bool good=true;
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
            const auto* pixel=static_cast<const unsigned char*>(m.pData)+m.RowPitch*y+4*x;
            good&=pixel[0]==128&&pixel[1]==127&&pixel[2]==0&&pixel[3]==255;
        }
        c->Unmap(stage.Get(),0);if(!good)return 103;
        // No UI draw. A transparent foreground cannot establish protection.
        for(unsigned mode=0;mode<2;++mode){
            c->ClearState();cap.release();composed.Reset();proof.frame=82+mode;
            c->UpdateSubresource(t[0].Get(),0,nullptr,basePixels.data(),32,0);
            if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),native[0].Get(),native[1].Get(),proof.frame,Seam::compose,desc))return 113;
            if(mode){
                c->UpdateSubresource(foreground.Get(),0,nullptr,green.data(),32,0);
                c->UpdateSubresource(t[0].Get(),0,nullptr,green.data(),32,0);
            }
            if(!cap.finish(c.Get(),t[0].Get(),proof.frame,desc))return 114;
            qualifyScene();scene.foreground=fc4direct::Foreground::separate;
            scene.viewmodel.frame=proof.frame;
            if(!verifyLayers(&scene.viewmodel,mode?Status::agrees:Status::indeterminate)||
               cap.hudAbsentQualified()||pass.submit(c.Get(),mock,cap,proof,matrices,scene,composed)!=(mode!=0))return 115;
        }
        proof.nativeWithoutSr=false;cap.release();
    }
    if(!hdrCompositeTest(d.Get(),c.Get()))return 66;
    if(!hdrRangeTest(d.Get(),c.Get()))return 68;
    {
        using namespace fc4direct;
        D3D11_VIEWPORT v[5]{};
        v[0]={0,0,8,8,0,1};v[1]={0,0,4,4,0,1};
        if(!historicalViewportCandidate(v,5,8,8)||historicalViewportCandidate(v,0,8,8)||
           historicalViewportCandidate(v,5,4,4))return 81;
        if(!historicalFinalViewport(v,5,8,8,true,true,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)||
           historicalFinalViewport(v,5,8,8,false,true,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)||
           historicalFinalViewport(v,5,8,8,true,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)||
           historicalFinalViewport(v,5,8,8,true,true,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST))return 116;
        const char vsCode[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(float(i),0,0,1);}";
        ComPtr<ID3DBlob> vsBytecode;
        if(FAILED(D3DCompile(vsCode,sizeof(vsCode)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vsBytecode.GetAddressOf(),nullptr))||
           !historicalVertexUsesViewportZero(vsBytecode->GetBufferPointer(),vsBytecode->GetBufferSize())||
           historicalVertexUsesViewportZero(nullptr,0)||historicalVertexUsesViewportZero(vsCode,sizeof(vsCode)))return 117;
        HistoricalComposeJoin join;
        auto* source=t[0].Get();auto* target=t[1].Get();
        if(historicalTailRole(kHistoricalTailHashes[1])!=HistoricalTailRole::finalBlit||
           historicalTailRole(kHistoricalTailHashes[4])!=HistoricalTailRole::dxgiLut)return 69;
        join.begin(source,1,10,3);
        if(!join.consume(source,target,target,1,11,3)||join.pending())return 70;
        join.begin(source,1,10,3);if(join.consume(source,target,target,1,12,3))return 71;
        join.begin(source,1,10,3);join.noteWrite(source);if(join.consume(source,target,target,1,11,3))return 72;
        join.begin(source,1,10,3);if(join.consume(source,target,target,2,11,3))return 73;
        join.begin(source,1,10,3);if(join.consume(source,target,target,1,11,4))return 74;
        join.begin(source,1,10,3);if(join.consume(source,target,source,1,11,3))return 75;
    }
    // Multi-viewport RGBA captures may be inspected, never published.
    c->ClearState();cap.invalidate();
    if(!cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),81,Seam::finalBlit,desc,{},true)||
       !cap.finish(c.Get(),t[0].Get(),81,desc)||cap.rgbaPublicationCandidate()||
       cap.publishQualified(c.Get(),t[0].Get(),t[1].Get(),81,desc))return 82;
    cap.release();
    if(!queryBoundaryTest(d.Get(),c.Get()))return 18;
    // The exact live-backend event helper: no SDK, real WARP event and
    // owned copies of all four matrices. Flush/wait only in this fixture.
    fc4warp::Submission work;
    using WorkState=fc4warp::Submission::State;
    float a[16]{},bmat[16]{},v[16]{},p[16]{};a[0]=1.f;bmat[0]=2.f;v[0]=3.f;p[0]=4.f;
    fc4warp::Submission::Input raw{t[0].Get(),t[1].Get(),t[2].Get(),t[3].Get(),t[0].Get(),
        a,bmat,v,p,8,8,1},held{};
    if(!work.begin(c.Get())||work.ready(c.Get())||work.begin(c.Get())||
       !work.retain(c.Get(),raw,held)||held.targetView==a||held.renderedProjection==p)return 20;
    a[0]=9.f;p[0]=9.f;
    if(static_cast<float*>(held.targetView)[0]!=1.f||static_cast<float*>(held.targetProjection)[0]!=2.f||
       static_cast<float*>(held.renderedView)[0]!=3.f||static_cast<float*>(held.renderedProjection)[0]!=4.f)return 21;
    c->CopyResource(stage.Get(),t[0].Get());
    if(!work.end(c.Get())||work.state()!=WorkState::pending||work.end(c.Get()))return 22;
    c->Flush();const auto retireStart=GetTickCount64();
    while(!work.ready(c.Get())&&GetTickCount64()-retireStart<2000)Sleep(1);
    if(work.state()!=WorkState::idle||!work.begin(c.Get())||!work.cancelUnused(c.Get())||!work.begin(c.Get()))return 23;
    work.quarantine();if(work.ready(c.Get())||work.begin(c.Get())||work.state()!=WorkState::terminal)return 24;
    std::puts("Latewarp same-frame private capture: identity, stale, ambiguous and pixel checks passed.");return 0;
}
