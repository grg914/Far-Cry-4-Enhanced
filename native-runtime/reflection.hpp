#pragma once
#include "temporal_registry.hpp"
#include <cstddef>
// Diagnostic candidates only. Names are not proof of rendering semantics.
bool reflectTemporalCandidate(const void* bytecode, std::size_t size, fc4::TemporalSlots& out) noexcept;
