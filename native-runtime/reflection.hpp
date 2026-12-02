#pragma once
#include "temporal_registry.hpp"
#include <cstddef>
// Diagnostic candidates only. Names are not proof of rendering semantics.
bool reflectTemporalCandidate(const void* bytecode, std::size_t size, fc4::TemporalSlots& out) noexcept;

// A named depth SRV is only a candidate, not proof of encoding or provenance.
// -1 absent/unknown; -2 ambiguous or unsupported binding.
int reflectDepthCandidate(const void* bytecode,std::size_t size) noexcept;
