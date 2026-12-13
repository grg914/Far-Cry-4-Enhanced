#pragma once
// Pass 255: reads the reflection chunk (RDEF) that FC4 keeps in its shader
// bytecode, to find where a named constant lives: constant-buffer bind slot,
// byte offset in the buffer, and the buffer's declared size. Pure, no D3D.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fc4direct {

struct CbVariable {
    unsigned slot{};   // register bN
    unsigned offset{}; // bytes from the start of the buffer
    unsigned size{};   // bytes of the variable
    unsigned cbSize{}; // declared size of the buffer
};

namespace rdef_detail {
inline bool rd32(const unsigned char* p, size_t n, size_t at, uint32_t& v) noexcept {
    if (at > n || n - at < 4) return false;
    std::memcpy(&v, p + at, 4); return true;
}
// Name at `at` (offset inside the chunk), compared to `want` without reading past the chunk.
inline bool nameIs(const unsigned char* p, size_t n, uint32_t at, const char* want) noexcept {
    const size_t len = std::strlen(want);
    if (at > n || n - at < len + 1) return false;
    return !std::memcmp(p + at, want, len) && p[at + len] == 0;
}
inline bool nameEndsWith(const unsigned char* p, size_t n, uint32_t at, const char* want, size_t maxLen) noexcept {
    size_t end = at;
    while (end < n && end - at < maxLen && p[end]) ++end;
    if (end >= n || p[end]) return false;
    const size_t len = std::strlen(want);
    return end - at >= len && !std::memcmp(p + end - len, want, len);
}
} // namespace rdef_detail

// `name` matches a variable whose name is `name` or ends with it (FC4 prefixes
// some with '_'). Returns false when the bytecode has no RDEF or no such variable.
// `cbuffer`: only a buffer with exactly that name (Pass 262), any when null.
inline bool findCbVariable(const void* code, size_t size, const char* name, CbVariable* out, const char* cbuffer = nullptr) noexcept {
    using namespace rdef_detail;
    const auto* b = static_cast<const unsigned char*>(code);
    if (!b || size < 32 || std::memcmp(b, "DXBC", 4)) return false;
    uint32_t total = 0, chunks = 0;
    if (!rd32(b, size, 24, total) || !rd32(b, size, 28, chunks) || total > size || chunks > 64) return false;
    for (uint32_t c = 0; c < chunks; ++c) {
        uint32_t off = 0, csize = 0;
        if (!rd32(b, size, 32 + 4 * size_t(c), off) || off > size || size - off < 8) return false;
        if (std::memcmp(b + off, "RDEF", 4)) continue;
        if (!rd32(b, size, off + 4, csize) || size - off - 8 < csize) return false;
        const unsigned char* r = b + off + 8; const size_t n = csize;
        uint32_t cbCount = 0, cbOff = 0, bindCount = 0, bindOff = 0, target = 0;
        if (!rd32(r, n, 0, cbCount) || !rd32(r, n, 4, cbOff) || !rd32(r, n, 8, bindCount) || !rd32(r, n, 12, bindOff) || !rd32(r, n, 16, target)) return false;
        if (cbCount > 64 || bindCount > 256) return false;
        const size_t varStride = ((target & 0xffffu) >= 0x0500u) ? 40 : 24;
        for (uint32_t i = 0; i < cbCount; ++i) {
            const size_t cb = cbOff + 24 * size_t(i);
            uint32_t cbName = 0, varCount = 0, varOff = 0, cbBytes = 0, cbType = 0;
            if (!rd32(r, n, cb, cbName) || !rd32(r, n, cb + 4, varCount) || !rd32(r, n, cb + 8, varOff) || !rd32(r, n, cb + 12, cbBytes) || !rd32(r, n, cb + 20, cbType)) return false;
            if (cbType != 0 || varCount > 4096) continue; // D3D_CT_CBUFFER only
            if (cbuffer && !nameIs(r, n, cbName, cbuffer)) continue;
            for (uint32_t v = 0; v < varCount; ++v) {
                const size_t vd = varOff + varStride * size_t(v);
                uint32_t vName = 0, vStart = 0, vSize = 0;
                if (!rd32(r, n, vd, vName) || !rd32(r, n, vd + 4, vStart) || !rd32(r, n, vd + 8, vSize)) return false;
                if (!nameEndsWith(r, n, vName, name, 256)) continue;
                // The buffer's bind point: the cbuffer resource binding with the same name.
                for (uint32_t k = 0; k < bindCount; ++k) {
                    const size_t bd = bindOff + 32 * size_t(k);
                    uint32_t bName = 0, bType = 0, bPoint = 0;
                    if (!rd32(r, n, bd, bName) || !rd32(r, n, bd + 4, bType) || !rd32(r, n, bd + 20, bPoint)) return false;
                    if (bType != 0) continue; // D3D_SIT_CBUFFER
                    uint32_t cbNameEnd = cbName;
                    while (cbNameEnd < n && r[cbNameEnd] && cbNameEnd - cbName < 256) ++cbNameEnd;
                    if (cbNameEnd >= n || r[cbNameEnd]) return false;
                    if (bName > n || n - bName < cbNameEnd - cbName + 1 || std::memcmp(r + bName, r + cbName, cbNameEnd - cbName + 1)) continue;
                    if (bPoint >= 14 || vStart >= cbBytes) return false;
                    if (out) { out->slot = bPoint; out->offset = vStart; out->size = vSize; out->cbSize = cbBytes; }
                    return true;
                }
                return false;
            }
        }
        return false;
    }
    return false;
}

} // namespace fc4direct
