#ifdef _WIN32
#include "d3d11_temporal_probe.hpp"
#include "d3d11_bridge.hpp"
#include <cassert>
#include <initializer_list>
#include <d3dcompiler.h>
// The game counter and the scratch counter belong to distinct views.
static void testScratchSideEffects(ID3D11Device* dev,ID3D11DeviceContext* ctx){
    using namespace fc4;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=64;bd.Usage=D3D11_USAGE_DEFAULT;
    bd.BindFlags=D3D11_BIND_UNORDERED_ACCESS;bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bd.StructureByteStride=sizeof(UINT);
    D3D11_UNORDERED_ACCESS_VIEW_DESC vd{};vd.Format=DXGI_FORMAT_UNKNOWN;
    vd.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;vd.Buffer.NumElements=16;
    vd.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_APPEND;
    ComPtr<ID3D11Buffer> gameBuffer,scratchBuffer;
    ComPtr<ID3D11UnorderedAccessView> game,scratch;
    assert(SUCCEEDED(dev->CreateBuffer(&bd,nullptr,gameBuffer.GetAddressOf())));
    assert(SUCCEEDED(dev->CreateBuffer(&bd,nullptr,scratchBuffer.GetAddressOf())));
    assert(SUCCEEDED(dev->CreateUnorderedAccessView(gameBuffer.Get(),&vd,game.GetAddressOf())));
    assert(SUCCEEDED(dev->CreateUnorderedAccessView(scratchBuffer.Get(),&vd,scratch.GetAddressOf())));
    constexpr char source[]="AppendStructuredBuffer<uint> items:register(u0);"
        "[numthreads(1,1,1)] void main(){items.Append(123u);}";
    ComPtr<ID3DBlob> code;
    assert(SUCCEEDED(D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,code.GetAddressOf(),nullptr)));
    ComPtr<ID3D11ComputeShader> shader;
    assert(SUCCEEDED(dev->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf())));
    D3D11_QUERY_DESC qd{D3D11_QUERY_PIPELINE_STATISTICS,0};
    ComPtr<ID3D11Query> query;assert(SUCCEEDED(dev->CreateQuery(&qd,query.GetAddressOf())));
    UINT initial=7;auto* view=game.Get();ctx->CSSetUnorderedAccessViews(0,1,&view,&initial);
    ctx->Begin(query.Get());
    StateScope scope;assert(scope.enter(ctx)==S_OK);
    initial=11;view=scratch.Get();ctx->CSSetUnorderedAccessViews(0,1,&view,&initial);
    ctx->CSSetShader(shader.Get(),nullptr,0);ctx->Dispatch(1,1,1);
    ctx->ClearState();scope.restore();
    ctx->End(query.Get()); // query was active across the isolated dispatch
    ComPtr<ID3D11UnorderedAccessView> restored;
    ctx->CSGetUnorderedAccessViews(0,1,restored.GetAddressOf());assert(restored.Get()==game.Get());
    ctx->ClearState();
    D3D11_BUFFER_DESC countsDesc{};countsDesc.ByteWidth=2*sizeof(UINT);countsDesc.Usage=D3D11_USAGE_DEFAULT;
    ComPtr<ID3D11Buffer> counts,read;
    assert(SUCCEEDED(dev->CreateBuffer(&countsDesc,nullptr,counts.GetAddressOf())));
    countsDesc.Usage=D3D11_USAGE_STAGING;countsDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(dev->CreateBuffer(&countsDesc,nullptr,read.GetAddressOf())));
    ctx->CopyStructureCount(counts.Get(),0,game.Get());
    ctx->CopyStructureCount(counts.Get(),sizeof(UINT),scratch.Get());
    ctx->CopyResource(read.Get(),counts.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};assert(SUCCEEDED(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
    const auto* values=static_cast<const UINT*>(mapped.pData);
    const bool correct=values[0]==7&&values[1]==12;
    ctx->Unmap(read.Get(),0);assert(correct);
    // A nonzero statistic is intentionally expected: switching context state
    // does not suspend a query already begun by the caller.
    D3D11_QUERY_DATA_PIPELINE_STATISTICS stats{};
    HRESULT status=S_FALSE;const ULONGLONG deadline=GetTickCount64()+5000;
    do {
        status=ctx->GetData(query.Get(),&stats,sizeof(stats),0);
        if(status==S_FALSE)Sleep(1);
    } while(status==S_FALSE&&GetTickCount64()<deadline);
    assert(status==S_OK&&stats.CSInvocations>0);
}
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
    testScratchSideEffects(dev.Get(),ctx.Get());
    TemporalShaderProbe probe;TemporalObservation o;assert(!probe.identify(nullptr,nullptr,0));assert(probe.observe(ctx.Get(),o)==ObservationStatus::UnknownShader);
}
#endif
