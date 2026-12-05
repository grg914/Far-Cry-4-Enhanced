#pragma once
#include <chrono>
#include <algorithm>
#include <cstdint>
namespace FC5
{
   // CPU wall time only: Map may wait for preceding GPU work. Not GPU timestamps.
   struct PerfCounter
   {
      using Clock = std::chrono::steady_clock;
      uint64_t count = 0;
      double total_ms = 0, peak_ms = 0;
      void Add(Clock::time_point start)
      {
         const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
         ++count; total_ms += ms; peak_ms = (std::max)(peak_ms, ms);
      }
      // FC4 exports aggregate stats through its owning executor, not ReShade.
      void Reset() noexcept { count = 0; total_ms = peak_ms = 0; }
   };
}
