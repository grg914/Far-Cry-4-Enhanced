// Controlled WARP validation of vendored HenDGS/Luma components, not a game hook.
#include "../third_party/fc5-dlss/upload_snapshot.h"
#include "native_upload_mirror.hpp"
#include "../third_party/fc5-dlss/gpu_probe.h"
#include <cstdio>
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if(!(expr)){std::fprintf(stderr,"Failed at %d: %s\n",__LINE__,#expr);return 1;} } while(0)
int main(){
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx)));
    // Exercise real D3D11 dynamic upload, including nonzero CB binding offset.
    using Snapshot=FC5::UploadSnapshot<928>;
    constexpr UINT offset=256,bytes=1280;
    D3D11_BUFFER_DESC d{};d.ByteWidth=bytes;d.Usage=D3D11_USAGE_DYNAMIC;
    d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> cb,staging;CHECK(SUCCEEDED(device->CreateBuffer(&d,nullptr,&cb)));
    d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device->CreateBuffer(&d,nullptr,&staging)));
    Snapshot s;s.offset=offset;
    D3D11_MAPPED_SUBRESOURCE m{};
    CHECK(SUCCEEDED(ctx->Map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    auto* raw=static_cast<unsigned char*>(m.pData);
    for(UINT i=0;i<bytes;++i)raw[i]=static_cast<unsigned char>(i*37+5);
    s.Begin(raw,0,bytes,bytes,true,7,1,true);
    CHECK(!s.Fresh(1,7));CHECK(s.End(7,1));
    // Withhold publication until original Unmap returns.
    CHECK(!s.Fresh(1,7));ctx->Unmap(cb.Get(),0);CHECK(s.Publish(7,1));
    CHECK(s.Fresh(1,7)&&!s.Fresh(2,7)&&!s.Fresh(1,8));
    ctx->CopyResource(staging.Get(),cb.Get());
    CHECK(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)));
    bool match=std::memcmp(s.rows.data(),static_cast<unsigned char*>(m.pData)+offset,Snapshot::Bytes)==0;
    ctx->Unmap(staging.Get(),0);CHECK(match);
    s.Invalidate();CHECK(!s.Fresh(1,7));
    unsigned char fake[bytes]{};
    s.Begin(fake,0,offset+927,bytes,true,7,2,true);CHECK(!s.End(7,2));
    s.Begin(fake,0,bytes,bytes,true,7,2,false);CHECK(s.End(7,2)&&s.Publish(7,2)&&!s.Fresh(2,7));
    s.Begin(fake,0,bytes,bytes,true,7,2,true);CHECK(!s.End(8,2));
    s.Begin(fake,0,bytes,bytes,true,7,3,true);CHECK(s.End(7,3)&&!s.Fresh(3,7));
    CHECK(!s.Publish(8,3));
    s.Begin(fake,0,bytes,bytes,true,7,4,true);s.Begin(fake,0,bytes,bytes,true,7,4,true);CHECK(!s.End(7,4));
    fc4native::NativeUploadMirror mirror;
    CHECK(!mirror.watch(cb.Get()));
    D3D11_BUFFER_DESC nd{};nd.ByteWidth=960;nd.Usage=D3D11_USAGE_DYNAMIC;
    nd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;nd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> native;CHECK(SUCCEEDED(device->CreateBuffer(&nd,nullptr,&native)));
    CHECK(mirror.watch(native.Get()));std::array<float,240> copy{};UINT64 epoch=0;
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x35,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,true);CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(mirror.read(native.Get(),copy.data(),240,&epoch)&&epoch==1);
    CHECK(reinterpret_cast<unsigned char*>(copy.data())[959]==0x35);
    CHECK(!mirror.read(native.Get(),copy.data(),232,&epoch));mirror.boundary();
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x42,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,false);ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x52,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,true);ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(mirror.read(native.Get(),copy.data(),240,&epoch)&&epoch==2);
    mirror.invalidate(cb.Get());CHECK(mirror.read(native.Get(),copy.data(),240,&epoch));
    mirror.invalidate(native.Get());CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    mirror.reset();CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    fc4native::MotionUpload128 motionMirror;
    D3D11_BUFFER_DESC md{};md.ByteWidth=128;md.Usage=D3D11_USAGE_DEFAULT;md.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> matrix;CHECK(SUCCEEDED(device->CreateBuffer(&md,nullptr,&matrix)));
    CHECK(motionMirror.watch(matrix.Get()));std::array<float,32> matrixWords{},matrixCopy{};
    matrixWords[0]=1.f;matrixWords[15]=2.f;
    ctx->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&epoch==1&&matrixCopy==matrixWords);
    D3D11_BOX partial{0,0,0,16,1,1};motionMirror.update(matrix.Get(),0,&partial,matrixWords.data(),true);
    CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),false);CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),true);motionMirror.boundary();
    CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    FC5::UploadTrust trust;
    for(unsigned i=1;i<=4;++i)trust.Confirm(i,2560,1440);
    CHECK(trust.Ready(4,2560,1440)&&!trust.Ready(124,2560,1440));
    CHECK(!trust.Ready(4,3840,2160));trust.Invalidate();CHECK(!trust.Ready(4,2560,1440));
    for(unsigned i:{1u,2u,1u,2u})trust.Confirm(i,2560,1440);
    CHECK(!trust.Ready(2,2560,1440));trust.Invalidate();
    for(unsigned i=1;i<=4;++i)trust.Confirm(1,2560,1440);
    CHECK(!trust.Ready(1,2560,1440));
    FC5::UploadDeviceGate gate;CHECK(!gate.Safe());
    gate.device_seen=gate.immediate_seen=gate.native_capture=true;CHECK(!gate.Safe());
    gate.write_coverage_verified=true;CHECK(gate.Safe());
    gate.deferred_seen=true;CHECK(!gate.Safe());gate.deferred_seen=false;CHECK(gate.Safe());
    gate.audit_failed=true;CHECK(!gate.Safe());
    // WARP timestamp queries can be unsupported; the upstream probe must fail closed.
    FC5::GPUProbe probe;
    {FC5::GPUProbe::Scope disabled(probe,device.Get(),ctx.Get(),false);CHECK(!disabled.slot);}
    {FC5::GPUProbe::Scope enabled(probe,device.Get(),ctx.Get(),true);
     if(enabled.slot){
        FC5::GPUProbe::Scope nested(probe,device.Get(),ctx.Get(),true);CHECK(!nested.slot);
        enabled.Mark(2);CHECK(enabled.slot->mask==1);probe.Poll(ctx.Get());CHECK(enabled.slot->active);
        enabled.Mark(1);enabled.Mark(2);CHECK(enabled.slot->mask==7);
     }
     else CHECK(probe.failed);}
    probe.Poll(ctx.Get()); // No Flush, no wait, no timing claim on WARP.
    CHECK(probe.samples<=1&&probe.invalid<=1);
    std::puts("PASS: FC5 upload snapshot (928 bytes, real WARP copy), freshness, trust, timing query guard.");
}
