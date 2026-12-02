#pragma once
#ifdef _WIN32
#include <dxgi1_6.h>
namespace fc4::hdr {
// Query only, no format change or SetColorSpace1. Requires validated output and swapchain.
struct OutputSupport {bool displayHdr{},float16Flip{},scRgbPresent{};float maxLuminance{};};
HRESULT inspectOutput(IDXGISwapChain* chain,OutputSupport& result) noexcept;
}
#endif
