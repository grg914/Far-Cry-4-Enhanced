#include "d3d11_frame.hpp"
#include <cmath>
#include <limits>
#include <cstring>
using namespace fc4;
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    D3DFrameExecutor e;if(FAILED(e.initialize(c.Get(),d.Get())))return 2;
    constexpr UINT w=9,h=7;
    unsigned char data[w*h*2]{};
    for(UINT i=0;i<w*h;++i){data[2*i]=static_cast<unsigned char>(i*3);data[2*i+1]=static_cast<unsigned char>(255-i*2);}
    D3D11_TEXTURE2D_DESC x{};x.Width=w;x.Height=h;x.MipLevels=x.ArraySize=x.SampleDesc.Count=1;
    x.Format=DXGI_FORMAT_R8G8_UNORM;x.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{data,w*2,0};
    ComPtr<ID3D11Texture2D> raw,out;ComPtr<ID3D11ShaderResourceView> srv;
    if(FAILED(d->CreateTexture2D(&x,&init,raw.GetAddressOf()))||FAILED(d->CreateShaderResourceView(raw.Get(),nullptr,srv.GetAddressOf()))||
       FAILED(createNormalizedMotion(d.Get(),w,h,out.GetAddressOf())))return 3;
    // The source is deliberately bound in caller state; conversion must
    // restore it and the unrelated IA topology after dispatch.
    auto* v=srv.Get();c->PSSetShaderResources(5,1,&v);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    MotionDecode m{2.f,-.5f,-1.f,.25f,7,7,true,true,true,true};
    auto bad=m;bad.sourceFrame=6;
    if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 4;
    bad=m;bad.encodingVerified=false;if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 5;
    bad=m;bad.scaleY=std::numeric_limits<float>::infinity();if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 6;
    if(FAILED(e.normalizeMotion(srv.Get(),out.Get(),m)))return 7;
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(5,1,restored.GetAddressOf());
    if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||restored.Get()!=srv.Get())return 8;
    ComPtr<ID3D11ShaderResourceView> alias;
    if(FAILED(d->CreateShaderResourceView(out.Get(),nullptr,alias.GetAddressOf()))||
       SUCCEEDED(e.normalizeMotion(alias.Get(),out.Get(),m)))return 9;
    ComPtr<ID3D11Texture2D> wrong;
    if(FAILED(createNormalizedMotion(d.Get(),8,h,wrong.GetAddressOf()))||
       SUCCEEDED(e.normalizeMotion(srv.Get(),wrong.Get(),m)))return 10;
    // Reuse the allocated output and cached shader on the next frame.
    m.frame=m.sourceFrame=8;m.scaleX=-1.f;m.biasX=.5f;
    if(FAILED(e.normalizeMotion(srv.Get(),out.Get(),m)))return 11;
    out->GetDesc(&x);x.Usage=D3D11_USAGE_STAGING;x.BindFlags=0;x.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;
    if(FAILED(d->CreateTexture2D(&x,nullptr,read.GetAddressOf())))return 12;
    c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 13;
    bool ok=true;
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        float pixel[2];std::memcpy(pixel,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
        const auto i=y*w+x;const float ex=float(data[2*i])/255.f*m.scaleX+m.biasX,ey=float(data[2*i+1])/255.f*m.scaleY+m.biasY;
        ok=ok&&std::isfinite(pixel[0])&&std::isfinite(pixel[1])&&std::abs(pixel[0]-ex)<1e-5f&&std::abs(pixel[1]-ey)<1e-5f;
    }
    c->Unmap(read.Get(),0);return ok?0:14;
}
