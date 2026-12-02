#ifdef _WIN32
#include "d3d11_temporal_probe.hpp"
#include "d3d11_bridge.hpp"
#include <cassert>
int main(){
    using namespace fc4;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    D3D_FEATURE_LEVEL level{};
    HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),&level,ctx.GetAddressOf());assert(SUCCEEDED(hr));
    D3D11_TEXTURE2D_DESC d{};d.Width=64;d.Height=32;d.MipLevels=1;d.ArraySize=1;d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;d.SampleDesc={1,0};d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;assert(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,tex.GetAddressOf())));
    ComPtr<ID3D11ShaderResourceView> srv;assert(SUCCEEDED(dev->CreateShaderResourceView(tex.Get(),nullptr,srv.GetAddressOf())));
    TextureInfo info;assert(describeSRV(srv.Get(),info));assert(info.desc.Width==64&&info.desc.Height==32);
    TemporalShaderProbe probe;TemporalObservation o;assert(!probe.identify(nullptr,nullptr,0));assert(probe.observe(ctx.Get(),o)==ObservationStatus::UnknownShader);
}
#endif
