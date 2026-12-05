#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>

namespace FC5
{
   // Bounded asynchronous GPU timing. Never flushes or waits for query results.
   // Instance belongs to one device/immediate context. Disabled unless requested.
   struct GPUProbe
   {
      struct Slot
      {
         Microsoft::WRL::ComPtr<ID3D11Query> disjoint;
         std::array<Microsoft::WRL::ComPtr<ID3D11Query>, 4> timestamps;
         bool pending = false, active = false;
         unsigned mask = 0;
      };
      std::array<Slot, 8> slots;
      uint64_t samples = 0, dropped = 0, invalid = 0;
      std::array<double, 3> milliseconds{};
      bool failed = false;
      Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_context;
      DWORD owner_thread = 0;
      bool scope_active = false;
      GPUProbe() = default;
      GPUProbe(const GPUProbe&) = delete;
      GPUProbe& operator=(const GPUProbe&) = delete;
      // Owner outlives stack scopes; destruction is quiescent on owner thread.

      void Poll(ID3D11DeviceContext* ctx)
      {
         if (!ctx || ctx != owner_context.Get() || GetCurrentThreadId() != owner_thread || failed) return;
         for (auto& slot : slots)
         {
            if (!slot.pending || slot.active) continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data{};
            const HRESULT hr = ctx->GetData(slot.disjoint.Get(), &data, sizeof(data), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (hr == S_FALSE) continue;
            if (FAILED(hr)) { failed = true; ++invalid; return; }
            if (hr != S_OK) continue;
            if (data.Disjoint || !data.Frequency || slot.mask != 15)
            { slot.pending = false; ++invalid; continue; }
            std::array<UINT64, 4> ticks{};
            bool ready = true, error = false;
            for (unsigned i = 0; i < 4; ++i)
            {
               const HRESULT result = ctx->GetData(slot.timestamps[i].Get(), &ticks[i], sizeof(ticks[i]), D3D11_ASYNC_GETDATA_DONOTFLUSH);
               ready &= result == S_OK; error |= FAILED(result);
            }
            if (error) { failed = true; ++invalid; return; }
            if (!ready) continue;
            slot.pending = false;
            if (ticks[1] < ticks[0] || ticks[2] < ticks[1] || ticks[3] < ticks[2]) { ++invalid; continue; }
            for (unsigned i = 0; i < 3; ++i)
               milliseconds[i] += double(ticks[i + 1] - ticks[i]) * 1000.0 / double(data.Frequency);
            ++samples;
         }
      }
      Slot* Begin(ID3D11Device* device, ID3D11DeviceContext* ctx)
      {
         if (failed || !device || !ctx || scope_active || ctx->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return nullptr;
         if (owner_context && (ctx != owner_context.Get() || GetCurrentThreadId() != owner_thread)) return nullptr;
         Microsoft::WRL::ComPtr<ID3D11Device> actual;
         ctx->GetDevice(actual.GetAddressOf());
         if (actual.Get() != device) return nullptr;
         if (!owner_context) { owner_context = ctx; owner_thread = GetCurrentThreadId(); }
         for (auto& slot : slots)
         {
            if (slot.pending) continue;
            if (!slot.disjoint)
            {
               D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
               if (FAILED(device->CreateQuery(&desc, &slot.disjoint))) { failed = true; return nullptr; }
               desc.Query = D3D11_QUERY_TIMESTAMP;
               for (auto& stamp : slot.timestamps)
                  if (FAILED(device->CreateQuery(&desc, &stamp))) { failed = true; return nullptr; }
            }
            slot.pending = slot.active = scope_active = true; slot.mask = 1;
            ctx->Begin(slot.disjoint.Get());
            ctx->End(slot.timestamps[0].Get());
            return &slot;
         }
         ++dropped;
         return nullptr;
      }
      struct Scope
      {
         GPUProbe& probe;
         ID3D11DeviceContext* ctx;
         Slot* slot;
         Scope(GPUProbe& owner, ID3D11Device* device, ID3D11DeviceContext* context, bool enabled)
            : probe(owner), ctx(context), slot(enabled ? owner.Begin(device, context) : nullptr) {}
         Scope(const Scope&) = delete;
         Scope& operator=(const Scope&) = delete;
         void Mark(unsigned index)
         {
            if (!slot || GetCurrentThreadId() != probe.owner_thread || index < 1 || index > 2 || slot->mask != ((1u << index)-1)) return;
            ctx->End(slot->timestamps[index].Get()); slot->mask |= 1u << index;
         }
         void Cancel() { if (slot && GetCurrentThreadId() == probe.owner_thread) slot->mask = 0; }
         ~Scope()
         {
            if (!slot) return;
            ctx->End(slot->timestamps[3].Get()); slot->mask |= 8;
            ctx->End(slot->disjoint.Get());
            slot->active = false; probe.scope_active = false;
         }
      };
   };
}
