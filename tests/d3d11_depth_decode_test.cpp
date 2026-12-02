#include "d3d11_frame.hpp"
#include <cmath>
#include <cstring>
using namespace fc4;
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    D3DFrameExecutor e;if(FAILED(e.initialize(c.Get(),d.Get())))return 2;
    constexpr UINT w=9,h=7;constexpr float n=.5f,f=50.f;
    float data[w*h]{};
    for(UINT i=0;i<w*h;++i)data[i]=float(i)/float(w*h-1);
    D3D11_TEXTURE2D_DESC x{};x.Width=w;x.Height=h;x.MipLevels=x.ArraySize=x.SampleDesc.Count=1;
    x.Format=DXGI_FORMAT_R32_FLOAT;x.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{data,w*4,0};
    ComPtr<ID3D11Texture2D> raw,out;ComPtr<ID3D11ShaderResourceView> srv,alias;
    if(FAILED(d->CreateTexture2D(&x,&init,raw.GetAddressOf()))||FAILED(d->CreateShaderResourceView(raw.Get(),nullptr,srv.GetAddressOf()))||
       FAILED(createProjectiveDepth(d.Get(),w,h,out.GetAddressOf()))||FAILED(d->CreateShaderResourceView(out.Get(),nullptr,alias.GetAddressOf())))return 3;
    auto* v=srv.Get();c->PSSetShaderResources(5,1,&v);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    DepthDecode m{};m.scale=f-n;m.bias=n;m.nearPlane=n;m.farPlane=f;
    m.frame=m.sourceFrame=7;m.encodingVerified=m.projectionVerified=m.sameFrameVerified=m.denseValid=m.safeBoundary=true;
    m.projection[0]={1,0,0,0};m.projection[1]={0,1,0,0};m.projection[2]={0,0,f/(f-n),1};m.projection[3]={0,0,-n*f/(f-n),0};
    auto bad=m;bad.sourceFrame=6;if(SUCCEEDED(e.projectDepth(srv.Get(),out.Get(),bad)))return 4;
    bad=m;bad.projectionVerified=false;if(SUCCEEDED(e.projectDepth(srv.Get(),out.Get(),bad)))return 5;
    bad=m;bad.projection[0].z=.1f;if(SUCCEEDED(e.projectDepth(srv.Get(),out.Get(),bad)))return 6;
    bad=m;bad.reversedZ=true;if(SUCCEEDED(e.projectDepth(srv.Get(),out.Get(),bad)))return 7;
    if(SUCCEEDED(e.projectDepth(alias.Get(),out.Get(),m)))return 8;
    out->GetDesc(&x);x.Usage=D3D11_USAGE_STAGING;x.BindFlags=0;x.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;
    if(FAILED(d->CreateTexture2D(&x,nullptr,read.GetAddressOf())))return 9;
    for(unsigned reverse=0;reverse<2;++reverse){
        if(reverse){m.reversedZ=true;m.frame=m.sourceFrame=8;m.projection[2].z=-n/(f-n);m.projection[3].z=n*f/(f-n);}
        if(FAILED(e.projectDepth(srv.Get(),out.Get(),m)))return 10;
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(5,1,restored.GetAddressOf());
        if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||restored.Get()!=srv.Get())return 11;
        c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 12;
        bool ok=true;
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            float actual;std::memcpy(&actual,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4,4);
            const double z=double(data[y*w+x])*(f-n)+n;
            const double expected=reverse?n/(f-n)*(f/z-1):f/(f-n)*(1-n/z);
            ok=ok&&std::isfinite(actual)&&actual>=0&&actual<=1&&std::abs(actual-expected)<1e-5;
        }
        c->Unmap(read.Get(),0);if(!ok)return 13;
    }
    // Host validity is an attestation, not a readback. An out-of-domain
    // synthetic input must produce NaN rather than a plausible near/far value.
    data[0]=-1.f;c->ClearState();c->UpdateSubresource(raw.Get(),0,nullptr,data,w*4,0);
    if(FAILED(e.projectDepth(srv.Get(),out.Get(),m)))return 14;
    c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 15;
    float actual;std::memcpy(&actual,map.pData,4);c->Unmap(read.Get(),0);
    return std::isnan(actual)?0:16;
}
