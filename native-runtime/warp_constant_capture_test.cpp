#include "constant_capture.hpp"
#include "checked_read_map.hpp"
#include "dunia_constants.hpp"
#include <cstring>
#include <initializer_list>
using Microsoft::WRL::ComPtr;
using namespace fc4native;
// Inject malformed API results without modifying the native WARP context.
struct ReadMapFixture {
    HRESULT result{S_OK};D3D11_MAPPED_SUBRESOURCE output{};
    unsigned maps{},unmaps{};
    HRESULT Map(ID3D11Resource*,UINT,D3D11_MAP,UINT,D3D11_MAPPED_SUBRESOURCE* out) noexcept {
        ++maps;*out=output;return result;
    }
    void Unmap(ID3D11Resource*,UINT) noexcept {++unmaps;}
};
static bool readMapContract(ID3D11Resource* resource) noexcept {
    ReadMapFixture f;D3D11_MAPPED_SUBRESOURCE m{};
    unsigned char data[32]{};
    if(checkedReadMap(&f,nullptr,m)!=E_INVALIDARG||f.maps||f.unmaps)return false;
    if(checkedReadMap(&f,resource,m)!=E_FAIL||f.maps!=1||f.unmaps!=1||m.pData)return false;
    f.output={data,8,0};
    if(checkedReadMap(&f,resource,m,16)!=E_FAIL||f.maps!=2||f.unmaps!=2||m.pData)return false;
    f.result=DXGI_ERROR_WAS_STILL_DRAWING;
    if(checkedReadMap(&f,resource,m)!=f.result||f.maps!=3||f.unmaps!=2||m.pData)return false;
    f.result=S_FALSE;
    if(checkedReadMap(&f,resource,m)!=E_FAIL||f.maps!=4||f.unmaps!=2||m.pData)return false;
    f.result=E_INVALIDARG;
    if(checkedReadMap(&f,resource,m)!=f.result||f.maps!=5||f.unmaps!=2||m.pData)return false;
    f.result=S_OK;f.output={data,32,0};
    if(checkedReadMap(&f,resource,m,16)!=S_OK||f.maps!=6||f.unmaps!=2||m.pData!=data)return false;
    f.Unmap(resource,0);
    // Buffer RowPitch is not used by these readback consumers.
    f.output={data,0,0};
    if(checkedReadMap(&f,resource,m)!=S_OK||f.maps!=7||f.unmaps!=3||m.pData!=data)return false;
    f.Unmap(resource,0);return f.unmaps==4;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    ConstantCapture cap;if(FAILED(cap.arm(c.Get()))||SUCCEEDED(cap.arm(c.Get())))return 2;
    float data[28]{};for(unsigned i=0;i<28;++i)data[i]=float(i);
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=112;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{data,0,0};ComPtr<ID3D11Buffer> source;
    if(FAILED(d->CreateBuffer(&desc,&initial,source.GetAddressOf())))return 3;
    if(!readMapContract(source.Get()))return 100;
    constexpr char sha[]="0512721bb227d75f92113cc1cd2f873ff268d2fc6a7dbe6adc2f60f6b63cd696";
    if(cap.submit(source.Get(),sha,1,7)||cap.submit(source.Get(),sha,0,6))return 4;
    unsigned char bytes[112]{};char digest[65]{};
    D3D11_QUERY_DESC pd{D3D11_QUERY_OCCLUSION_PREDICATE,0};
    ComPtr<ID3D11Predicate> predicate;
    if(FAILED(d->CreatePredicate(&pd,predicate.GetAddressOf())))return 16;
    c->Begin(predicate.Get());c->End(predicate.Get());
    for(BOOL value:{FALSE,TRUE}){
        c->SetPredication(predicate.Get(),value);
        if(cap.submit(source.Get(),sha,0,7)||cap.poll()!=CaptureState::armed||cap.read(bytes,digest))return 17;
        ComPtr<ID3D11Predicate> retained;BOOL actual=FALSE;
        c->GetPredication(retained.GetAddressOf(),&actual);
        if(retained.Get()!=predicate.Get()||actual!=value)return 18;
    }
    c->SetPredication(nullptr,FALSE);
    if(cap.read(bytes,digest)||!cap.submit(source.Get(),sha,0,7)||cap.submit(source.Get(),sha,0,7))return 5;
    // Only the test host flushes to guarantee completion; production poll never flushes.
    c->Flush();
    for(unsigned i=0;i<2000&&cap.poll()==CaptureState::pending;++i)Sleep(1);
    if(cap.state()!=CaptureState::ready||!cap.read(bytes,digest)||std::strcmp(sha,digest)||std::memcmp(bytes,data,112))return 6;
    fc4::DuniaTemporalRaw raw;
    if(!fc4::decodeDuniaTemporal(bytes,112,raw)||raw.jitter[0]!=16||raw.sceneSize[0]!=20||raw.temporal[3]!=27)return 7;
    cap.reset();if(cap.state()!=CaptureState::idle||cap.read(bytes,digest))return 8;
    // The exact FC4 partial shader has a reflected 112-byte layout in a
    // 128-byte allocation. Reject the same padding on another digest.
    constexpr char paddedSha[]="91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20";
    float padded[32]{};for(unsigned i=0;i<32;++i)padded[i]=100.f+float(i);
    desc.ByteWidth=128;D3D11_SUBRESOURCE_DATA paddedInitial{padded,0,0};
    ComPtr<ID3D11Buffer> paddedSource;
    if(FAILED(d->CreateBuffer(&desc,&paddedInitial,paddedSource.GetAddressOf()))||FAILED(cap.arm(c.Get())))return 9;
    if(cap.submit(paddedSource.Get(),sha,0,8)||cap.submit(paddedSource.Get(),paddedSha,1,8)||cap.submit(paddedSource.Get(),paddedSha,0,6))return 10;
    if(!cap.submit(paddedSource.Get(),paddedSha,0,8))return 11;
    c->Flush();for(unsigned i=0;i<2000&&cap.poll()==CaptureState::pending;++i)Sleep(1);
    if(!cap.read(bytes,digest)||std::strcmp(digest,paddedSha)||std::memcmp(bytes,padded,112))return 12;
    cap.reset();if(FAILED(cap.arm(c.Get())))return 13;
    constexpr char motionSha[]="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7";
    if(!cap.submit(paddedSource.Get(),motionSha,0,8))return 14;
    c->Flush();for(unsigned i=0;i<2000&&cap.poll()==CaptureState::pending;++i)Sleep(1);
    if(!cap.read(bytes,digest)||std::strcmp(digest,motionSha)||std::memcmp(bytes,padded,112))return 15;
    return 0;
}
