#include "d3d11_bridge.hpp"
#ifdef _WIN32
namespace fc4 {
Texture TextureInfo::view()const noexcept {return {resource.Get(),desc.Width,desc.Height,desc.SampleDesc.Count};}
bool describeTexture(ID3D11Resource* src,TextureInfo& out) noexcept {
    if(!src)return false; TextureInfo tmp;
    if(FAILED(src->QueryInterface(IID_PPV_ARGS(tmp.resource.GetAddressOf()))))return false;
    tmp.resource->GetDesc(&tmp.desc); if(!tmp.desc.Width||!tmp.desc.Height||!tmp.desc.SampleDesc.Count)return false;out=tmp;return true;
}
bool describeSRV(ID3D11ShaderResourceView* srv,TextureInfo& out) noexcept {
    if(!srv)return false;D3D11_SHADER_RESOURCE_VIEW_DESC v{};srv->GetDesc(&v);
    if(v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D&&v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2DMS)return false;
    if(v.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&v.Texture2D.MostDetailedMip!=0)return false;
    ComPtr<ID3D11Resource> r;srv->GetResource(r.GetAddressOf());return describeTexture(r.Get(),out);
}
HRESULT resolveColor(ID3D11DeviceContext* ctx,const TextureInfo& src,TextureInfo& out) noexcept {
    if(!ctx||!src.resource||ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC d{};src.resource->GetDesc(&d);
    if(d.ArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count<=1)return E_INVALIDARG;
    switch(d.Format){case DXGI_FORMAT_R16G16B16A16_FLOAT:case DXGI_FORMAT_R32G32B32A32_FLOAT:case DXGI_FORMAT_R11G11B10_FLOAT:case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R10G10B10A2_UNORM:break;default:return E_INVALIDARG;}
    ComPtr<ID3D11Device> dev,owner;ctx->GetDevice(dev.GetAddressOf());src.resource->GetDevice(owner.GetAddressOf());
    ComPtr<IUnknown> a,b;if(FAILED(dev.As(&a))||FAILED(owner.As(&b))||a.Get()!=b.Get())return E_INVALIDARG;
    UINT support=0;HRESULT hr=dev->CheckFormatSupport(d.Format,&support);if(FAILED(hr))return hr;
    if(!(support&D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE)||!(support&D3D11_FORMAT_SUPPORT_SHADER_SAMPLE))return E_NOTIMPL;
    // ResolveSubresource is subject to predication. A void GPU command can
    // be skipped without a device error; never publish an uninitialized
    // destination as a successful resolve. Leave the caller's state intact.
    ComPtr<ID3D11Predicate> predicate;BOOL predicateValue=FALSE;
    ctx->GetPredication(predicate.GetAddressOf(),&predicateValue);
    if(predicate)return E_INVALIDARG;
    d.SampleDesc={1,0};d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=0;d.MiscFlags=0;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    TextureInfo tmp;hr=dev->CreateTexture2D(&d,nullptr,tmp.resource.GetAddressOf());if(FAILED(hr))return hr;
    tmp.resource->GetDesc(&tmp.desc);ctx->ResolveSubresource(tmp.resource.Get(),0,src.resource.Get(),0,d.Format);hr=dev->GetDeviceRemovedReason();if(FAILED(hr))return hr;out=tmp;return S_OK;
}
HRESULT StateScope::enter(ID3D11DeviceContext* ctx) noexcept {
    if(active_||!ctx||ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    ComPtr<ID3D11DeviceContext1> c;HRESULT hr=ctx->QueryInterface(IID_PPV_ARGS(c.GetAddressOf()));if(FAILED(hr))return hr;
    ComPtr<ID3D11Device> dev;ctx->GetDevice(dev.GetAddressOf());ComPtr<ID3D11Device1> d;hr=dev.As(&d);if(FAILED(hr))return hr;
    auto level=dev->GetFeatureLevel();ComPtr<ID3DDeviceContextState> state;D3D_FEATURE_LEVEL chosen{};
    hr=d->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),&chosen,state.GetAddressOf());if(FAILED(hr))return hr;
    ctx_=c;scratch_=state;ctx_->SwapDeviceContextState(scratch_.Get(),previous_.GetAddressOf());active_=true;return S_OK;
}
void StateScope::restore() noexcept {if(!active_)return;ctx_->SwapDeviceContextState(previous_.Get(),nullptr);active_=false;previous_.Reset();scratch_.Reset();ctx_.Reset();}
}
#endif
