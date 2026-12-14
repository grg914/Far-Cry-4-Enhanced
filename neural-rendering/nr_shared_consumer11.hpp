#pragma once
// Project-owned controlled shader consumer, extracted from nr_interop_test.cpp.
// No game hooks or NGX dependencies. Caller owns context and fence ordering.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
namespace fc4nr {
inline bool createSharedConsumer11(ID3D11Device* device,
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>& consumer) {
    if(!device||consumer)return false;
    static constexpr char shader[]=R"hlsl(
Texture2D<float4> source : register(t0);
RWTexture2D<float4> destination : register(u0);
[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w,h;
    destination.GetDimensions(w,h);
    if(tid.x<w && tid.y<h)
        destination[tid.xy]=source.Load(int3(tid.xy,0));
}
)hlsl";
    Microsoft::WRL::ComPtr<ID3DBlob> binary;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,0,binary.GetAddressOf(),nullptr))||!binary)return false;
    return SUCCEEDED(device->CreateComputeShader(binary->GetBufferPointer(),binary->GetBufferSize(),
        nullptr,consumer.GetAddressOf()))&&consumer;
}
inline void dispatchSharedConsumer11(ID3D11DeviceContext* context,ID3D11ComputeShader* consumer,
    ID3D11ShaderResourceView* source,ID3D11UnorderedAccessView* dest,UINT width,UINT height) {
    context->CSSetShader(consumer,nullptr,0);
    context->CSSetShaderResources(0,1,&source);
    context->CSSetUnorderedAccessViews(0,1,&dest,nullptr);
    context->Dispatch((width+7)/8,(height+7)/8,1);
    // Explicit unbind before releasing ownership to another API.
    source=nullptr;dest=nullptr;
    context->CSSetShaderResources(0,1,&source);
    context->CSSetUnorderedAccessViews(0,1,&dest,nullptr);
    context->CSSetShader(nullptr,nullptr,0);
}
}
