#include "latewarp_camera_capture.hpp"
#include <cstdio>
using namespace fc4direct;
int main(){
    Microsoft::WRL::ComPtr<ID3D11Device> d;Microsoft::WRL::ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    WarpCameraWords a{};
    for(unsigned i=0;i<4;++i){a[104+i*5]=1;a[140+i*5]=1;}
    a[120]=1;a[125]=16.f/9;a[130]=.001f;a[131]=.1f;a[134]=-1;
    for(unsigned i=0;i<16;++i)a[176+i]=a[192+i]=a[120+i];
    a[208]=64;a[209]=36;auto b=a;b[143]=2;b[107]=-2;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=928;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer,other;
    if(FAILED(d->CreateBuffer(&desc,nullptr,buffer.GetAddressOf()))||FAILED(d->CreateBuffer(&desc,nullptr,other.GetAddressOf())))return 2;
    LatewarpCameraCapture cap;
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);
    if(!cap.begin(c.Get(),buffer.Get(),1,64,36)||cap.seal(c.Get(),2,true))return 3;
    if(!cap.begin(c.Get(),buffer.Get(),2,64,36)||cap.begin(c.Get(),other.Get(),2,64,36)||cap.seal(c.Get(),2,true))return 4;
    if(!cap.begin(c.Get(),buffer.Get(),3,64,36))return 5;
    cap.noteFullUpdate(c.Get(),other.Get());cap.noteFullUpdate(c.Get(),buffer.Get());
    if(!cap.begin(c.Get(),buffer.Get(),3,64,36))return 9;
    c->UpdateSubresource(buffer.Get(),0,nullptr,b.data(),0,0);cap.noteFullUpdate(c.Get(),buffer.Get());
    if(!cap.seal(c.Get(),3,true)||cap.begin(c.Get(),buffer.Get(),4,64,36))return 6;
    c->Flush();std::uint64_t frame=0;unsigned updates=0;WarpCameraResult result=WarpCameraResult::pending;
    const auto start=GetTickCount64();
    while(result==WarpCameraResult::pending&&GetTickCount64()-start<2000){result=cap.poll(c.Get(),frame,&updates);if(result==WarpCameraResult::pending)Sleep(1);}
    if(result!=WarpCameraResult::viewChanged||frame!=3||updates!=1||cap.pending())return 7;
    if(!cap.begin(c.Get(),buffer.Get(),4,64,36)||cap.seal(c.Get(),4,false))return 8;
    std::puts("Latewarp GPU camera snapshots: changed view, stale/ambiguous refusal, nonblocking poll passed.");return 0;
}
