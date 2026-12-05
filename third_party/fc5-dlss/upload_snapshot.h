#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace FC5
{
   // Upload lifetime/freshness only; device ordering and GPU trust are separate.
   template<uint64_t SnapshotBytes = 896>
   struct UploadSnapshot
   {
      static constexpr uint64_t Bytes = SnapshotBytes;
      static_assert(Bytes > 0 && Bytes <= 65536 && Bytes % sizeof(float) == 0, "invalid constant-buffer range");
      std::array<float, Bytes / sizeof(float)> rows{};
      const unsigned char* pending = nullptr;
      uint64_t offset = 0, generation = 0, epoch = 0;
      uint32_t thread = 0;
      bool valid = false, discard = false, awaiting_unmap = false;

      void Invalidate() { valid = false; pending = nullptr; discard = false; awaiting_unmap = false; }
      bool Fresh(uint64_t current_epoch, uint32_t thread_id) const
      { return valid && discard && !pending && epoch == current_epoch && thread == thread_id; }

      void Begin(const void* data, uint64_t map_offset, uint64_t map_size,
         uint64_t buffer_size, bool writable, uint32_t thread_id, uint64_t current_epoch = 0, bool full_discard = false)
      {
         const bool overlapping = pending || awaiting_unmap;
         Invalidate();
         if (overlapping || !writable || !data || map_offset > buffer_size || offset < map_offset ||
            offset > buffer_size || Bytes > buffer_size - offset) return;
         const uint64_t available = map_size < buffer_size - map_offset ? map_size : buffer_size - map_offset;
         const uint64_t relative = offset - map_offset;
         if (relative > available || Bytes > available - relative) return;
         pending = static_cast<const unsigned char*>(data) + relative;
         thread = thread_id;
         epoch = current_epoch;
         discard = full_discard && map_offset == 0 && available == buffer_size;
      }
      bool End(uint32_t thread_id, uint64_t current_epoch = 0)
      {
         const bool copied = pending && thread == thread_id && epoch == current_epoch;
         valid = false;
         if (copied) { std::memcpy(rows.data(), pending, Bytes); ++generation; }
         pending = nullptr;
         awaiting_unmap = copied;
         return copied;
      }
      // Caller invokes only after the corresponding real Unmap has returned.
      bool Publish(uint32_t thread_id, uint64_t current_epoch)
      {
         valid = awaiting_unmap && thread == thread_id && epoch == current_epoch;
         awaiting_unmap = false;
         return valid;
      }
   };

   struct UploadTrust
   {
      uint64_t last_gpu_epoch = 0;
      uint32_t width = 0, height = 0, confirmed_frames = 0;
      void Invalidate() { *this = {}; }
      void Confirm(uint64_t epoch, uint32_t w, uint32_t h)
      {
         if (!epoch || !w || !h || (confirmed_frames && epoch < last_gpu_epoch)) { Invalidate(); return; }
         if (w != width || h != height) { Invalidate(); width = w; height = h; }
         if (epoch == last_gpu_epoch) return;
         if (confirmed_frames < 4) ++confirmed_frames;
         last_gpu_epoch = epoch;
      }
      bool Ready(uint64_t epoch, uint32_t w, uint32_t h) const
      {
         return confirmed_frames >= 4 && w == width && h == height &&
            epoch >= last_gpu_epoch && epoch - last_gpu_epoch < 120;
      }
   };
   struct UploadDeviceGate
   {
      bool device_seen = false, immediate_seen = false, deferred_seen = false, audit_failed = false;
      bool native_capture = false, native_failed = false, write_coverage_verified = false;
      // FC4 initially refuses all deferred-context use, even if hooks exist.
      bool Safe() const { return device_seen && immediate_seen && native_capture &&
         write_coverage_verified && !deferred_seen && !native_failed && !audit_failed; }
   };
}
