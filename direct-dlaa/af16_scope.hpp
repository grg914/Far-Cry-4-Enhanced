#pragma once
// From ChatGPT's branch chatgpt/enhanced-features (E01, d1be8aa), kept
// byte-for-byte below this note so both branches merge cleanly. main uses only
// af16Descriptor, at sampler creation (hkCreateSamplerState, Pass 250): no
// per-draw cost. Af16Cache/Af16Scope are the branch's per-draw variant.
// Experimental AF16: scoped replacement of existing ordinary anisotropic
// material-like samplers. Never convert point/linear/comparison filters or
// change addressing, LOD/bias, border, or comparison fields.
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cmath>

namespace fc4direct {
inline bool af16Descriptor(const D3D11_SAMPLER_DESC& original, D3D11_SAMPLER_DESC& out) noexcept {
    const auto tiled = [](D3D11_TEXTURE_ADDRESS_MODE m) {
        return m == D3D11_TEXTURE_ADDRESS_WRAP || m == D3D11_TEXTURE_ADDRESS_MIRROR;
    };
    if (original.Filter != D3D11_FILTER_ANISOTROPIC ||
        original.MaxAnisotropy < 1 || original.MaxAnisotropy >= 16 ||
        !tiled(original.AddressU) || !tiled(original.AddressV) ||
        !std::isfinite(original.MinLOD) || !std::isfinite(original.MaxLOD) ||
        !std::isfinite(original.MipLODBias) || original.MinLOD >= original.MaxLOD)
        return false;
    out = original;
    out.MaxAnisotropy = 16;
    return true;
}

// One render-owner cache; retaining both COM objects prevents address reuse.
// Fixed bound, no eviction/reallocation during drawing, native on saturation.
class Af16Cache {
    using Sampler = Microsoft::WRL::ComPtr<ID3D11SamplerState>;
    struct Entry { Sampler original, variant; };
    std::array<Entry, 32> entries_{};
    unsigned used_{};
public:
    ID3D11SamplerState* variant(ID3D11Device* device, ID3D11SamplerState* original) noexcept {
        if (!device || !original) return nullptr;
        for (unsigned i = 0; i < used_; ++i)
            if (entries_[i].original.Get() == original) return entries_[i].variant.Get();
        if (used_ == entries_.size()) return nullptr;
        D3D11_SAMPLER_DESC src{}, dst{};
        original->GetDesc(&src);
        if (!af16Descriptor(src, dst)) return nullptr;
        auto& entry = entries_[used_++];
        entry.original = original;
        if (FAILED(device->CreateSamplerState(&dst, entry.variant.GetAddressOf()))) entry.variant.Reset();
        return entry.variant.Get();
    }
};

// The caller selects scene draws. Save exactly the modified PS slots; never
// retain a context reference or change state when disabled.
class Af16Scope {
    ID3D11DeviceContext* context_{};
    std::array<ID3D11SamplerState*, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> saved_{};
    unsigned changed_{};
public:
    Af16Scope(ID3D11DeviceContext* context, ID3D11Device* device, Af16Cache& cache, bool enabled) noexcept {
        if (!enabled || !context || !device) return;
        context_ = context;
        context_->PSGetSamplers(0, static_cast<UINT>(saved_.size()), saved_.data());
        for (UINT slot = 0; slot < saved_.size(); ++slot) {
            auto* original = saved_[slot];
            if (!original) continue;
            auto* replacement = cache.variant(device, original);
            if (replacement && replacement != original) {
                context_->PSSetSamplers(slot, 1, &replacement);
                ++changed_;
            } else {
                original->Release();
                saved_[slot] = nullptr;
            }
        }
    }
    ~Af16Scope() {
        for (UINT slot = 0; slot < saved_.size(); ++slot) {
            if (!saved_[slot]) continue;
            context_->PSSetSamplers(slot, 1, &saved_[slot]);
            saved_[slot]->Release();
        }
    }
    unsigned changed() const noexcept { return changed_; }
    Af16Scope(const Af16Scope&) = delete;
    Af16Scope& operator=(const Af16Scope&) = delete;
};
} // namespace fc4direct
