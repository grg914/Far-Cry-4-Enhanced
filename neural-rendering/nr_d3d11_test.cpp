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
    if (!failures) std::puts("NR official gate and WARP output resource checks passed");
    return failures ? 1 : 0;
}
