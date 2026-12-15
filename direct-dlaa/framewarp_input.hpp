#pragma once
// Pass 289: mouse counts the game consumes, observed (never read, delayed or
// changed): DirectInput 8 mouse GetDeviceState / GetDeviceData and Raw Input
// GetRawInputData / GetRawInputBuffer. Installed once, on the first Present
// with Frame Warp on. The Frame Warp predictor learns which of the two the
// game's camera follows.
#include "framewarp_live.hpp"
namespace fc4fw {
// Returns a short reason when a part could not be hooked ("ok" otherwise).
const char* installInputObservers() noexcept;
InputTotals inputTotals() noexcept;
// Calls seen per API since start (log only).
void inputCalls(unsigned long long& directInput, unsigned long long& rawInput) noexcept;
}
