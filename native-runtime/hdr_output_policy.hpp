#pragma once
namespace fc4native {
// Fail closed on an unsuccessful capability query or unknown/SDR output.
constexpr bool allowScRgbOutput(bool querySucceeded,bool fp16Flip,bool displayHdr,bool scRgbPresent) noexcept {
    return querySucceeded&&fp16Flip&&displayHdr&&scRgbPresent;
}
}
