#pragma once
#include "temporal_registry.hpp"
#include <cstddef>
namespace fc4native {class ShaderReflectionScope;}
// Diagnostic candidates only. Names are not proof of rendering semantics.
bool reflectTemporalCandidate(const void* bytecode, std::size_t size, fc4::TemporalSlots& out,fc4native::ShaderReflectionScope* shared=nullptr) noexcept;

// A named depth SRV is only a candidate, not proof of encoding or provenance.
// -1 absent/unknown; -2 ambiguous or unsupported binding.
int reflectDepthCandidate(const void* bytecode,std::size_t size,fc4native::ShaderReflectionScope* shared=nullptr) noexcept;

// Compute reflection: named depth input and unique typed 2D UAV, diagnostic only.
void reflectComputeCandidate(const void*,std::size_t,int& depth,int& uav,unsigned* threads=nullptr,fc4native::ShaderReflectionScope* shared=nullptr) noexcept;

// Narrow single-sample depth/motion-only pixel prepass; role of output unknown.
bool reflectPixelPrepass(const void*,std::size_t,int& depth,int& motion,fc4native::ShaderReflectionScope* shared=nullptr) noexcept;
