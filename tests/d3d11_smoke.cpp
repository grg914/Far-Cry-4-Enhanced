#ifdef _WIN32
#include "d3d11_temporal_probe.hpp"
#include "d3d11_bridge.hpp"
#include <cassert>
#include <initializer_list>
int main(){
    using namespace fc4;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    D3D_FEATURE_LEVEL level{};
    HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),&level,ctx.GetAddressOf());assert(SUCCEEDED(hr));
    D3D11_TEXTURE2D_DESC d{};d.Width=64;d.Height=32;d.MipLevels=1;d.ArraySize=1;d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;d.SampleDesc={1,0};d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;assert(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,tex.GetAddressOf())));
    ComPtr<ID3D11ShaderResourceView> srv;assert(SUCCEEDED(dev->CreateShaderResourceView(tex.Get(),nullptr,srv.GetAddressOf())));
    TextureInfo info;assert(describeSRV(srv.Get(),info));assert(info.desc.Width==64&&info.desc.Height==32);
    // Real WARP MSAA resolve: predication must be refused before issuing
    // a void command or replacing the previously published output.
    D3D11_TEXTURE2D_DESC ms=d;ms.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    ms.SampleDesc={4,0};ms.BindFlags=D3D11_BIND_RENDER_TARGET;
    UINT quality=0;assert(SUCCEEDED(dev->CheckMultisampleQualityLevels(ms.Format,4,&quality))&&quality>0);
    TextureInfo source;assert(SUCCEEDED(dev->CreateTexture2D(&ms,nullptr,source.resource.GetAddressOf())));
    source.resource->GetDesc(&source.desc);
    ComPtr<ID3D11RenderTargetView> rt;assert(SUCCEEDED(dev->CreateRenderTargetView(source.resource.Get(),nullptr,rt.GetAddressOf())));
    const float red[]{1,0,0,1};ctx->ClearRenderTargetView(rt.Get(),red);
    TextureInfo output=info;
    ComPtr<ID3D11Predicate> predicate;D3D11_QUERY_DESC q{D3D11_QUERY_OCCLUSION_PREDICATE,0};
    assert(SUCCEEDED(dev->CreatePredicate(&q,predicate.GetAddressOf())));
    ctx->Begin(predicate.Get());ctx->End(predicate.Get());
    for(BOOL value:{FALSE,TRUE}){
        ctx->SetPredication(predicate.Get(),value);
        assert(resolveColor(ctx.Get(),source,output)==E_INVALIDARG);
        assert(output.resource.Get()==info.resource.Get()&&output.desc.Format==info.desc.Format);
        ComPtr<ID3D11Predicate> actual;BOOL actualValue=FALSE;
        ctx->GetPredication(actual.GetAddressOf(),&actualValue);
        assert(actual.Get()==predicate.Get()&&actualValue==value);
    }
    // StateScope must restore bindings and predication, not merely topology.
    D3D11_TEXTURE2D_DESC ud=d;ud.Format=DXGI_FORMAT_R32_UINT;ud.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> utex;ComPtr<ID3D11UnorderedAccessView> uav;
    assert(SUCCEEDED(dev->CreateTexture2D(&ud,nullptr,utex.GetAddressOf())));
    assert(SUCCEEDED(dev->CreateUnorderedAccessView(utex.Get(),nullptr,uav.GetAddressOf())));
    auto* bound=uav.Get();ctx->CSSetUnorderedAccessViews(0,1,&bound,nullptr);
    StateScope scope;assert(scope.enter(ctx.Get())==S_OK);
    ComPtr<ID3D11Predicate> actual;BOOL actualValue=FALSE;
    ctx->GetPredication(actual.GetAddressOf(),&actualValue);assert(!actual);
    ComPtr<ID3D11UnorderedAccessView> restored;
    ctx->CSGetUnorderedAccessViews(0,1,restored.GetAddressOf());assert(!restored);
    scope.restore();scope.restore();
    ctx->GetPredication(actual.GetAddressOf(),&actualValue);
    assert(actual.Get()==predicate.Get()&&actualValue==TRUE);
    ctx->CSGetUnorderedAccessViews(0,1,restored.GetAddressOf());assert(restored.Get()==uav.Get());
    ctx->ClearState();
    assert(resolveColor(ctx.Get(),source,output)==S_OK);
    assert(output.resource.Get()!=info.resource.Get()&&output.desc.SampleDesc.Count==1&&output.desc.Format==ms.Format);
    auto readDesc=output.desc;readDesc.Usage=D3D11_USAGE_STAGING;
    readDesc.BindFlags=0;readDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;assert(SUCCEEDED(dev->CreateTexture2D(&readDesc,nullptr,read.GetAddressOf())));
    ctx->CopyResource(read.Get(),output.resource.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};assert(SUCCEEDED(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
    const auto* pixel=static_cast<const unsigned char*>(mapped.pData);
    assert(pixel[0]==255&&pixel[1]==0&&pixel[2]==0&&pixel[3]==255);
    ctx->Unmap(read.Get(),0);
    TemporalShaderProbe probe;TemporalObservation o;assert(!probe.identify(nullptr,nullptr,0));assert(probe.observe(ctx.Get(),o)==ObservationStatus::UnknownShader);
}
#endif
