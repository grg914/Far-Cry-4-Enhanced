// Exact production SubResolution color shaders. SDK-free WARP round-trip;
// odd extents exercise the final thread group, every pixel and native alpha.
#include "subres_color.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT W=29,H=19;
bool compile(ID3D11Device* d,const char* source,size_t size,ComPtr<ID3D11ComputeShader>& out) {
    ComPtr<ID3DBlob> code,errors;
    const HRESULT hr=D3DCompile(source,size,"subres_color",nullptr,nullptr,"main","cs_5_0",0,0,code.GetAddressOf(),errors.GetAddressOf());
    if(FAILED(hr)) { if(errors)std::printf("%s\n",static_cast<const char*>(errors->GetBufferPointer()));return false; }
    return SUCCEEDED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,out.GetAddressOf()));
}
struct Surface {
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11UnorderedAccessView> uav;
};
bool surface(ID3D11Device* d,DXGI_FORMAT f,UINT bind,const D3D11_SUBRESOURCE_DATA* init,Surface& s) {
    D3D11_TEXTURE2D_DESC td{};td.Width=W;td.Height=H;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=f;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=bind;
    return SUCCEEDED(d->CreateTexture2D(&td,init,s.tex.GetAddressOf()))&&
        (!(bind&D3D11_BIND_SHADER_RESOURCE)||SUCCEEDED(d->CreateShaderResourceView(s.tex.Get(),nullptr,s.srv.GetAddressOf())))&&
        (!(bind&D3D11_BIND_UNORDERED_ACCESS)||SUCCEEDED(d->CreateUnorderedAccessView(s.tex.Get(),nullptr,s.uav.GetAddressOf())));
}
void dispatch(ID3D11DeviceContext* c,ID3D11ComputeShader* cs,ID3D11Buffer* cb,ID3D11ShaderResourceView* a,ID3D11ShaderResourceView* b,ID3D11UnorderedAccessView* out) {
    ID3D11ShaderResourceView* input[]{a,b};c->CSSetShader(cs,nullptr,0);
    c->CSSetShaderResources(0,2,input);c->CSSetConstantBuffers(0,1,&cb);c->CSSetUnorderedAccessViews(0,1,&out,nullptr);
    c->Dispatch((W+7)/8,(H+7)/8,1);
    c->ClearState();
}
}
int main() {
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    ComPtr<ID3D11ComputeShader> load,store;
    if(!compile(d.Get(),fc4direct::kSubresInShader,sizeof(fc4direct::kSubresInShader)-1,load)||
       !compile(d.Get(),fc4direct::kSubresOutShader,sizeof(fc4direct::kSubresOutShader)-1,store))return 2;
    std::array<uint32_t,W*H> pixels{};
    for(UINT y=0;y<H;++y)for(UINT x=0;x<W;++x)
        pixels[y*W+x]=((x*17u+y*7u)&255u)|(((x*3u+y*23u)&255u)<<8)|(((255u-x*5u+y*11u)&255u)<<16)|(((x+y*31u)&255u)<<24);
    const D3D11_SUBRESOURCE_DATA init{pixels.data(),W*4,0};
    Surface input,fp16,output;
    if(!surface(d.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_SHADER_RESOURCE,&init,input)||
       !surface(d.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS,nullptr,fp16)||
       !surface(d.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_UNORDERED_ACCESS,nullptr,output))return 3;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=16;bd.Usage=D3D11_USAGE_DEFAULT;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf())))return 4;
    const UINT params[]{W,H,1,0};
    c->UpdateSubresource(cb.Get(),0,nullptr,params,0,0);
    dispatch(c.Get(),load.Get(),cb.Get(),input.srv.Get(),nullptr,fp16.uav.Get());
    dispatch(c.Get(),store.Get(),cb.Get(),fp16.srv.Get(),input.srv.Get(),output.uav.Get());
    D3D11_TEXTURE2D_DESC td{};output.tex->GetDesc(&td);td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;
    if(FAILED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())))return 5;
    c->CopyResource(read.Get(),output.tex.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)))return 6;
    bool good=m.pData&&m.RowPitch>=W*4;
    if(good)for(UINT y=0;y<H;++y)for(UINT x=0;x<W;++x) {
        const auto* actual=static_cast<const uint8_t*>(m.pData)+y*m.RowPitch+x*4;
        const uint32_t expected=pixels[y*W+x];
        for(unsigned k=0;k<4;++k)if(std::abs(int(actual[k])-int((expected>>(8*k))&255u))>(k==3?0:1))good=false;
    }
    c->Unmap(read.Get(),0);
    std::printf("subres LDR exact shader roundtrip %ux%u all pixels and alpha: %s\n",W,H,good?"passed":"failed");
    return good?0:7;
}
