#include "latewarp_camera_capture.hpp"
#include <cstdio>
using namespace fc4direct;
__declspec(noinline) void testRenderSite(){volatile int x=1;(void)x;}
__declspec(noinline) void testLateSite(){volatile int x=2;(void)x;}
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
    // A recognized write followed by another recognized draw is render
    // input, not a late update. The snapshot must advance to that draw.
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);
    if(!cap.begin(c.Get(),buffer.Get(),5,64,36,reinterpret_cast<const void*>(&testRenderSite)))return 10;
    c->UpdateSubresource(buffer.Get(),0,nullptr,b.data(),0,0);cap.noteFullUpdate(c.Get(),buffer.Get(),reinterpret_cast<const void*>(&testLateSite));
    if(!cap.begin(c.Get(),buffer.Get(),5,64,36,reinterpret_cast<const void*>(&testRenderSite))||!cap.seal(c.Get(),5,true))return 11;
    LatewarpCameraCapture::ProducerWitness producer{};
    auto poll=[&](WarpCameraObservation& obs,unsigned& discards){
        c->Flush();auto status=WarpCameraResult::pending;const auto began=GetTickCount64();
        while(status==WarpCameraResult::pending&&GetTickCount64()-began<2000){
            status=cap.poll(c.Get(),frame,&updates,&obs,&discards,&producer);if(status==WarpCameraResult::pending)Sleep(1);
        }return status;
    };
    WarpCameraObservation obs{};unsigned discards=0;
    if(poll(obs,discards)!=WarpCameraResult::same||updates||discards||obs.rendered[143]!=2)return 12;
    if(!producer.draw.rva||!producer.renderUpdate.rva||producer.lateUpdate.rva||producer.lateEvents||
       std::strcmp(producer.draw.module,"process_exe")||producer.draw.rva==producer.renderUpdate.rva)return 22;
    // Reuse real WRITE_DISCARD / Unmap on WARP, no reads of mapped memory.
    desc.Usage=D3D11_USAGE_DYNAMIC;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> dyn;
    if(FAILED(d->CreateBuffer(&desc,nullptr,dyn.GetAddressOf())))return 13;
    auto upload=[&](const WarpCameraWords& words){
        D3D11_MAPPED_SUBRESOURCE mp{};
        if(FAILED(c->Map(dyn.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mp)))return false;
        cap.noteMap(c.Get(),dyn.Get(),0,D3D11_MAP_WRITE_DISCARD,reinterpret_cast<const void*>(&testRenderSite));
        std::memcpy(mp.pData,words.data(),sizeof(words));c->Unmap(dyn.Get(),0);cap.noteUnmap(c.Get(),dyn.Get(),0,reinterpret_cast<const void*>(&testLateSite));
        return true;
    };
    if(!upload(a)||!cap.begin(c.Get(),dyn.Get(),6,64,36)||!upload(b)||!cap.seal(c.Get(),6,true))return 14;
    if(poll(obs,discards)!=WarpCameraResult::viewChanged||updates||discards!=1||obs.target[143]!=2)return 15;
    if(producer.lateEvents!=1||!producer.lateMap.rva||!producer.lateUnmap.rva||producer.renderMap.rva)return 23;
    if(!cap.begin(c.Get(),dyn.Get(),7,64,36))return 16;
    cap.noteOpaqueWrite(c.Get(),dyn.Get());if(cap.seal(c.Get(),7,true))return 17;
    if(!cap.begin(c.Get(),dyn.Get(),8,64,36))return 18;
    cap.noteCommandList(c.Get());if(cap.seal(c.Get(),8,true))return 19;
    if(!cap.begin(c.Get(),dyn.Get(),9,64,36))return 20;
    cap.noteMap(c.Get(),dyn.Get(),0,D3D11_MAP_WRITE_DISCARD);
    if(cap.seal(c.Get(),9,true))return 21;
    // A current CPU candidate needs two full uploads separated by a
    // recognized draw, not the first (GPU-only) render snapshot.
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);
    if(!cap.begin(c.Get(),buffer.Get(),10,64,36))return 24;
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);
    cap.noteFullUpdate(c.Get(),buffer.Get(),nullptr,a.data());
    if(cap.currentCpuResult(c.Get(),10,true)!=WarpCameraResult::none||
       !cap.begin(c.Get(),buffer.Get(),10,64,36))return 25;
    c->UpdateSubresource(buffer.Get(),0,nullptr,b.data(),0,0);
    cap.noteFullUpdate(c.Get(),buffer.Get(),nullptr,b.data());
    WarpCameraObservation cpu{};
    if(!cap.currentCpuObservation(c.Get(),10,true,cpu)||cpu.target[143]!=2||
       cap.currentCpuObservation(c.Get(),11,true,cpu)||cap.currentCpuObservation(c.Get(),10,false,cpu)||
       cap.currentCpuResult(c.Get(),10,true)!=WarpCameraResult::viewChanged||
       cap.currentCpuResult(c.Get(),11,true)!=WarpCameraResult::none||
       cap.currentCpuResult(c.Get(),10,false)!=WarpCameraResult::none||
       !cap.seal(c.Get(),10,true))return 26;
    if(poll(obs,discards)!=WarpCameraResult::viewChanged||!producer.cpuPair||!producer.cpuMatchesGpu)return 27;
    // Negative control: mismatched CPU source cannot be promoted by a
    // successful asynchronous GPU readback.
    if(!cap.begin(c.Get(),buffer.Get(),11,64,36))return 28;
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);cap.noteFullUpdate(c.Get(),buffer.Get(),nullptr,a.data());
    if(!cap.begin(c.Get(),buffer.Get(),11,64,36))return 29;
    c->UpdateSubresource(buffer.Get(),0,nullptr,a.data(),0,0);cap.noteFullUpdate(c.Get(),buffer.Get(),nullptr,b.data());
    if(!cap.seal(c.Get(),11,true)||poll(obs,discards)!=WarpCameraResult::same||
       !producer.cpuPair||producer.cpuMatchesGpu)return 30;
    // Existing RAM-shadow path: stage only ordinary RAM, publish after
    // real Unmap; never inspect the write-only driver mapping.
    auto shadowUpload=[&](const WarpCameraWords& words){
        D3D11_MAPPED_SUBRESOURCE mp{};
        if(FAILED(c->Map(dyn.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mp)))return false;
        cap.noteMap(c.Get(),dyn.Get(),0,D3D11_MAP_WRITE_DISCARD);
        std::memcpy(mp.pData,words.data(),sizeof(words));
        cap.noteShadowBeforeUnmap(c.Get(),dyn.Get(),0,words.data(),sizeof(words));
        if(cap.currentCpuResult(c.Get(),12,true)!=WarpCameraResult::none){c->Unmap(dyn.Get(),0);return false;}
        c->Unmap(dyn.Get(),0);cap.noteUnmap(c.Get(),dyn.Get(),0);return true;
    };
    if(!cap.begin(c.Get(),dyn.Get(),12,64,36)||!shadowUpload(a)||
       !cap.begin(c.Get(),dyn.Get(),12,64,36)||!shadowUpload(b)||
       cap.currentCpuResult(c.Get(),12,true)!=WarpCameraResult::viewChanged||!cap.seal(c.Get(),12,true))return 31;
    if(poll(obs,discards)!=WarpCameraResult::viewChanged||!producer.cpuPair||!producer.cpuMatchesGpu||discards!=1)return 32;
    std::puts("Latewarp GPU/CPU camera snapshots: current pair, mismatch, stale/ambiguous refusal, nonblocking poll passed.");return 0;
}
