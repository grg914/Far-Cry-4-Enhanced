#include "nr_official_gate.hpp"
#include "nr_d3d11_preflight.hpp"
#include <cstdio>
#include <array>
using namespace fc4nr;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"NR D3D11 FAIL line %d: %s\n",__LINE__,#x); ++failures; } } while(0)
static bool device(ComPtr<ID3D11Device>& d, ComPtr<ID3D11DeviceContext>& c) {
    return SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,
        nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf()));
}
static D3D11_TEXTURE2D_DESC desc() {
    D3D11_TEXTURE2D_DESC d{};
    d.Width=4; d.Height=4; d.MipLevels=1; d.ArraySize=1;
    d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count=1;
    d.Usage=D3D11_USAGE_DEFAULT;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    return d;
}
static ComPtr<ID3D11Texture2D> texture(ID3D11Device* d, D3D11_TEXTURE2D_DESC td,
    const std::array<unsigned short,64>& data) {
    D3D11_SUBRESOURCE_DATA init{}; init.pSysMem=data.data(); init.SysMemPitch=32;
    ComPtr<ID3D11Texture2D> t;
    CHECK(SUCCEEDED(d->CreateTexture2D(&td,&init,t.GetAddressOf())));
    return t;
}
static void pixels(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* t,
    const std::array<unsigned short,64>& expected) {
    auto td=desc(); td.Usage=D3D11_USAGE_STAGING; td.BindFlags=0; td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(d->CreateTexture2D(&td,nullptr,staging.GetAddressOf()))) { CHECK(false); return; }
    c->CopyResource(staging.Get(),t);
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(c->Map(staging.Get(),0,D3D11_MAP_READ,0,&m))) { CHECK(false); return; }
    for (unsigned y=0;y<4;++y) {
        auto* row=reinterpret_cast<const unsigned short*>(static_cast<const unsigned char*>(m.pData)+y*m.RowPitch);
        for (unsigned x=0;x<16;++x) CHECK(row[x]==expected[y*16+x]);
    }
    c->Unmap(staging.Get(),0);
}

// A real GPU copy surrogate, deliberately NOT NVIDIA inference. Exercises
// the existing Controller with actual independent private D3D11 textures.
struct NativeCopy final : Backend {
    ID3D11DeviceContext* context;
    ID3D11Texture2D* source;
    ID3D11Texture2D* output;
    int probes{}, calls{};
    bool fail{};
    NativeCopy(ID3D11DeviceContext* c, ID3D11Texture2D* r, ID3D11Texture2D* n)
        : context(c), source(r), output(n) {}
    Capability capability() noexcept override { ++probes; return {true,true,true}; }
    Result evaluate(const Frame& f,bool) noexcept override {
        ++calls;
        if(fail) {
            std::array<unsigned short,64> poison{}; poison.fill(0x4400);
            context->UpdateSubresource(output,0,nullptr,poison.data(),32,0);
            return {};
        }
        context->CopyResource(output,source);
        // Copy and the fixture's subsequent readback are on the same
        // immediate context. Actual pixels are checked after selection.
        return {Status::complete,f.candidate,true,true};
    }
};
static void nativeSelection(ID3D11Device* d, ID3D11DeviceContext* c,
    ID3D11Texture2D* r,ID3D11Texture2D* n,Placement placement) {
    D3D11_TEXTURE2D_DESC rd{},nd{}; r->GetDesc(&rd); n->GetDesc(&nd);
    CHECK(validateOutputPair(d,c,r,rd,n,nd,{4,4})==D3D11Refusal::none);
    NativeCopy mock(c,r,n);
    Controller off, enabled({true,placement});
    Frame f{}; f.renderExtent={4,4};
    const bool pre=placement==Placement::preSR;
    f.outputExtent=pre?Extent{8,8}:Extent{4,4};
    f.preparedScene=pre; f.srSucceeded=!pre;
    f.hudFree=f.queriesSafe=f.ownershipSafe=f.inputsOrdered=true;
    std::array<unsigned short,64> p{},sentinel{}; sentinel.fill(0x4000);
    c->UpdateSubresource(n,0,nullptr,sentinel.data(),32,0);
    for(unsigned i=1;i<=32;++i) {
        f.stamp={1,i}; f.reference={1,1,{4,4},f.stamp}; f.candidate={2,1,{4,4},f.stamp};
        for(unsigned j=0;j<p.size();++j) p[j]=static_cast<unsigned short>(0x3000+(i*17+j)%0x800);
        c->UpdateSubresource(r,0,nullptr,p.data(),32,0);
        const auto disabled=off.select(f,&mock);
        CHECK(disabled.reason==Reason::disabled && !disabled.useCandidate);
        if(i==1) { CHECK(mock.probes==0 && mock.calls==0); pixels(d,c,n,sentinel); }
        const auto active=enabled.select(f,&mock);
        CHECK(active.useCandidate && active.resetHistory==(i==1));
        pixels(d,c,active.useCandidate?n:r,p);
        pixels(d,c,r,p);
    }
    CHECK(mock.probes==1 && mock.calls==32);
    f.stamp={1,33}; f.reference.stamp=f.candidate.stamp=f.stamp;
    mock.fail=true;
    const auto rejected=enabled.select(f,&mock);
    CHECK(!rejected.useCandidate && rejected.reason==Reason::evaluation_failed);
    pixels(d,c,rejected.useCandidate?n:r,p);
    sentinel.fill(0x4400); pixels(d,c,n,sentinel);
    f.stamp={1,34}; f.reference.stamp=f.candidate.stamp=f.stamp;
    CHECK(enabled.select(f,&mock).reason==Reason::session_disabled);
    CHECK(mock.calls==33);
}

int main() {
    CHECK(!officialMenuAvailable());
    CHECK(officialD3D11Admission(false,0,false)==OfficialReason::disabled);
    OfficialEvidence e{true,true,true,true,true};
    CHECK(officialMenuAvailable(e));
    for (int m=0;m<=4;++m) CHECK(officialD3D11Admission(true,m,false,e)==OfficialReason::ready);
    CHECK(officialD3D11Admission(true,5,false,e)==OfficialReason::native_mode);
    CHECK(officialD3D11Admission(true,6,false,e)==OfficialReason::native_mode);
    CHECK(officialD3D11Admission(true,0,true,e)==OfficialReason::diagnostic_copy);
    CHECK(officialD3D11Admission(true,0,false)==OfficialReason::sdk_missing);
    e.nativeD3D11=false; CHECK(officialD3D11Admission(true,0,false,e)==OfficialReason::api_unconfirmed);
    e.nativeD3D11=true; e.sameSessionSupported=false;
    CHECK(officialD3D11Admission(true,0,false,e)==OfficialReason::session_conflict);
    e.sameSessionSupported=true; e.integrationQualified=false;
    CHECK(officialD3D11Admission(true,0,false,e)==OfficialReason::integration_unqualified);
    ComPtr<ID3D11Device> d, other; ComPtr<ID3D11DeviceContext> c, oc, deferred;
    if (!device(d,c)||!device(other,oc)) return 1;
    std::array<unsigned short,64> a{}, b{}; a.fill(0x3c00); b.fill(0x4000);
    auto r=texture(d.Get(),desc(),a), n=texture(d.Get(),desc(),b), foreign=texture(other.Get(),desc(),b);
    if (!r||!n||!foreign) return 1;
    D3D11_TEXTURE2D_DESC rd{}, nd{}, fd{};
    r->GetDesc(&rd); n->GetDesc(&nd); foreign->GetDesc(&fd);
    auto check=[&](ID3D11DeviceContext* ctx,ID3D11Texture2D* candidate,D3D11_TEXTURE2D_DESC cd) {
        return validateOutputPair(d.Get(),ctx,r.Get(),rd,candidate,cd,{4,4});
    };
    CHECK(check(c.Get(),n.Get(),nd)==D3D11Refusal::none);
    CHECK(check(c.Get(),r.Get(),rd)==D3D11Refusal::alias);
    CHECK(check(c.Get(),foreign.Get(),fd)==D3D11Refusal::foreign_resource);
    CHECK(check(oc.Get(),n.Get(),nd)==D3D11Refusal::foreign_context);
    CHECK(check(c.Get(),nullptr,nd)==D3D11Refusal::missing);
    if (SUCCEEDED(d->CreateDeferredContext(0,deferred.GetAddressOf())))
        CHECK(check(deferred.Get(),n.Get(),nd)==D3D11Refusal::deferred_context);
    else CHECK(false);
    for(int i=0;i<7;++i) {
        auto bad=nd;
        switch(i) {
        case 0: bad.Width=8; break;
        case 1: bad.Format=DXGI_FORMAT_R8G8B8A8_UNORM; break;
        case 2: bad.SampleDesc.Count=2; break;
        case 3: bad.MipLevels=2; break;
        case 4: bad.MiscFlags=D3D11_RESOURCE_MISC_SHARED; break;
        case 5: bad.BindFlags=D3D11_BIND_SHADER_RESOURCE; break;
        case 6: bad.CPUAccessFlags=D3D11_CPU_ACCESS_READ; break;
        }
        CHECK(check(c.Get(),n.Get(),bad)==D3D11Refusal::descriptor);
    }
    // Actual GPU texture bytes after all preflight calls: neither surface changed.
    pixels(d.Get(),c.Get(),r.Get(),a); pixels(d.Get(),c.Get(),n.Get(),b);
    nativeSelection(d.Get(),c.Get(),r.Get(),n.Get(),Placement::postSR);
    nativeSelection(d.Get(),c.Get(),r.Get(),n.Get(),Placement::preSR);
    if (!failures) std::puts("NR official gate, WARP resource and native selection checks passed");
    return failures ? 1 : 0;
}
