#define NOMINMAX
#include "hybrid_guide_policy.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <vector>
#include <cstring>
#include <cstdio>
using Microsoft::WRL::ComPtr;
using namespace fc4direct;
namespace {
bool run(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11ComputeShader* shader,UINT w,UINT h,UINT ow,UINT oh) {
    std::vector<float> depth(size_t(w)*h);
    std::vector<unsigned short> motion(size_t(w)*h*2);
    // Exactly representable values, nonuniform in both axes, signed motion.
    const float xValues[]{0.f,0.25f,-0.5f,1.f};
    const unsigned short xHalf[]{0,0x3400,0xb800,0x3c00};
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        const auto i=size_t(y)*w+x;
        depth[i]=float((x+3*y)%16)/16.f;
        motion[2*i]=xHalf[(x+y)%4];motion[2*i+1]=xHalf[(2*x+y+1)%4];
    }
    std::array<ComPtr<ID3D11Texture2D>,4> t;
    std::array<ComPtr<ID3D11ShaderResourceView>,2> srv;
    std::array<ComPtr<ID3D11UnorderedAccessView>,2> uav;
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32G32_FLOAT};
    D3D11_TEXTURE2D_DESC desc{};desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
    for(unsigned i=0;i<4;++i){
        desc.Width=i<2?w:ow;desc.Height=i<2?h:oh;desc.Format=formats[i];
        desc.BindFlags=i<2?D3D11_BIND_SHADER_RESOURCE:D3D11_BIND_UNORDERED_ACCESS;
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=i==0?static_cast<const void*>(depth.data()):static_cast<const void*>(motion.data());
        init.SysMemPitch=w*4;
        if(FAILED(d->CreateTexture2D(&desc,i<2?&init:nullptr,t[i].GetAddressOf())))return false;
        if(i<2){if(FAILED(d->CreateShaderResourceView(t[i].Get(),nullptr,srv[i].GetAddressOf())))return false;}
        else if(FAILED(d->CreateUnorderedAccessView(t[i].Get(),nullptr,uav[i-2].GetAddressOf())))return false;
    }
    const float poison[]{-65504,-65504,-65504,-65504};
    ID3D11ShaderResourceView* reads[]{srv[0].Get(),srv[1].Get()};
    ID3D11UnorderedAccessView* writes[]{uav[0].Get(),uav[1].Get()};
    for(auto& v:uav)c->ClearUnorderedAccessViewFloat(v.Get(),poison);
    c->CSSetShader(shader,nullptr,0);c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);
    c->Dispatch((ow+7)/8,(oh+7)/8,1);
    reads[0]=reads[1]=nullptr;writes[0]=writes[1]=nullptr;
    c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);c->CSSetShader(nullptr,nullptr,0);
    for(unsigned i=2;i<4;++i){
        desc.Format=formats[i];desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&desc,nullptr,stage.GetAddressOf())))return false;
        c->CopyResource(stage.Get(),t[i].Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=ow*(i==2?4u:8u);
        for(UINT y=0;good&&y<oh;++y)for(UINT x=0;x<ow;++x){
            const auto sx=guideSource(x,w,ow),sy=guideSource(y,h,oh);
            const auto* row=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
            float actual[2]{};std::memcpy(actual,row+size_t(x)*(i==2?4:8),i==2?4:8);
            if(i==2)good&=actual[0]==depth[size_t(sy)*w+sx];
            else good&=actual[0]==xValues[(sx+sy)%4]&&actual[1]==xValues[(2*sx+sy+1)%4];
        }
        c->Unmap(stage.Get(),0);if(!good)return false;
    }
    return true;
}
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<ID3DBlob> code;ComPtr<ID3D11ComputeShader> shader;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(FAILED(D3DCompile(postGuideShader,sizeof(postGuideShader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code||
       FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf())))return 1;
    // Keep the actual compiled shader explicit for every geometry case.
    constexpr UINT sizes[][4]={{17,11,29,19},{32,24,48,36},{1,1,9,7}};
    for(const auto& size:sizes)
        if(!run(d.Get(),c.Get(),shader.Get(),size[0],size[1],size[2],size[3]))return 1;
    std::puts("Post-SR guide HLSL: all depth and signed-motion pixels match CPU mapping (WARP D3D11).");return 0;
}
