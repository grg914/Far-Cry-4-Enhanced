#pragma once
// SDK-free D3D11 resource preflight, controlled host only.
// Not a vendor input-format contract; this is the current FC4 FP16 output
// contract. In the live runtime GetDesc is virtualized: pass descriptors
// obtained through the verified realDesc path instead of calling GetDesc here.
// No GPU submission, allocation, state mutation or NVIDIA call.
#include "nr_policy.hpp"
#include <d3d11.h>
#include <wrl/client.h>
namespace fc4nr {
using Microsoft::WRL::ComPtr;
enum class D3D11Refusal {
    none, missing, deferred_context, foreign_context, foreign_resource,
    identity_unknown, alias, descriptor
};
inline ComPtr<IUnknown> identity(IUnknown* p) noexcept {
    ComPtr<IUnknown> q;
    if (p) p->QueryInterface(IID_PPV_ARGS(q.GetAddressOf()));
    return q;
}
inline bool sameObject(IUnknown* a, IUnknown* b) noexcept {
    const auto x = identity(a), y = identity(b);
    return x && y && x.Get() == y.Get();
}
inline bool outputDesc(const D3D11_TEXTURE2D_DESC& d, Extent e, bool candidate) noexcept {
    const UINT required = D3D11_BIND_SHADER_RESOURCE |
        (candidate ? D3D11_BIND_UNORDERED_ACCESS : 0u);
    return e.valid() && d.Width == e.width && d.Height == e.height &&
        d.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && d.MipLevels == 1 &&
        d.ArraySize == 1 && d.SampleDesc.Count == 1 && d.SampleDesc.Quality == 0 &&
        d.Usage == D3D11_USAGE_DEFAULT && d.CPUAccessFlags == 0 &&
        d.MiscFlags == 0 && (d.BindFlags & required) == required;
}
inline D3D11Refusal validateOutputPair(ID3D11Device* expected,
    ID3D11DeviceContext* context, ID3D11Texture2D* reference,
    const D3D11_TEXTURE2D_DESC& referencePhysical, ID3D11Texture2D* candidate,
    const D3D11_TEXTURE2D_DESC& candidatePhysical, Extent output) noexcept {
    if (!expected || !context || !reference || !candidate) return D3D11Refusal::missing;
    if (context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
        return D3D11Refusal::deferred_context;
    ComPtr<ID3D11Device> cd, rd, nd;
    context->GetDevice(cd.GetAddressOf());
    reference->GetDevice(rd.GetAddressOf());
    candidate->GetDevice(nd.GetAddressOf());
    if (!sameObject(expected,cd.Get())) return D3D11Refusal::foreign_context;
    if (!sameObject(expected,rd.Get()) || !sameObject(expected,nd.Get()))
        return D3D11Refusal::foreign_resource;
    const auto r = identity(reference), n = identity(candidate);
    if (!r || !n) return D3D11Refusal::identity_unknown;
    if (r.Get() == n.Get()) return D3D11Refusal::alias;
    // Reject shared resources (distinct COM identity can otherwise alias).
    if (!outputDesc(referencePhysical,output,false) ||
        !outputDesc(candidatePhysical,output,true)) return D3D11Refusal::descriptor;
    return D3D11Refusal::none;
}
}
