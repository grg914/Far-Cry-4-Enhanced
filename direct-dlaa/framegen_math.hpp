#pragma once
// Pass 293: DLSS Frame Generation (Streamline DLSS-G), pure math (no D3D,
// tested on every platform). The camera of a frame as Streamline wants it,
// from the game's decoded camera (framewarp_live.hpp: row-vector world->view
// and centred view->clip, reverse-Z) of this frame and of the previous one.
// Streamline: row-major matrices, row vectors (p' = p * M), no jitter in the
// matrices; clipToPrevClip = clipToView * viewToViewPrev * viewToClipPrev.
// Idea and conventions checked against FarCry4-DLSS (MIT,
// github.com/s1910238061/FarCry4-DLSS, frame_generation.cpp); own code.
#include "framewarp_live.hpp"
#include <cmath>
namespace fc4fg {
using fc4fw::Mat4;
struct SlCamera {
    Mat4 viewToClip{}, clipToView{}, clipToPrevClip{}, prevClipToClip{};
    float pos[3]{}, up[3]{}, right[3]{}, fwd[3]{};
    float nearZ{}, farZ{}, fov{}, aspect{};
};
struct M4d { double m[16]{}; };
inline M4d widen(const Mat4& a) noexcept { M4d r; for (int i = 0; i < 16; ++i) r.m[i] = a[i]; return r; }
inline Mat4 narrow(const M4d& a) noexcept { Mat4 r{}; for (int i = 0; i < 16; ++i) r[i] = float(a.m[i]); return r; }
inline M4d mul(const M4d& a, const M4d& b) noexcept {
    M4d r;
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {
        double s = 0; for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
        r.m[i * 4 + j] = s;
    }
    return r;
}
// Gauss-Jordan with partial pivoting. False: singular.
inline bool invert(const M4d& in, M4d& out) noexcept {
    double a[4][8];
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 8; ++j) a[i][j] = j < 4 ? in.m[i * 4 + j] : (j - 4 == i ? 1. : 0.);
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int r = c + 1; r < 4; ++r) if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
        if (!(std::abs(a[p][c]) > 1e-12)) return false;
        if (p != c) for (int j = 0; j < 8; ++j) { const double t = a[c][j]; a[c][j] = a[p][j]; a[p][j] = t; }
        const double d = a[c][c];
        for (int j = 0; j < 8; ++j) a[c][j] /= d;
        for (int r = 0; r < 4; ++r) if (r != c) {
            const double f = a[r][c];
            if (f != 0.) for (int j = 0; j < 8; ++j) a[r][j] -= f * a[c][j];
        }
    }
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) out.m[i * 4 + j] = a[i][j + 4];
    for (double x : out.m) if (!std::isfinite(x)) return false;
    return true;
}
// cur/prev: decoded cameras (decodeCamera). Same camera twice is valid
// (first frame, reset): clipToPrevClip is then the identity.
inline bool slCamera(const fc4fw::Camera& cur, const fc4fw::Camera& prev, SlCamera& out) noexcept {
    const M4d v = widen(cur.view), p = widen(cur.proj), pv = widen(prev.view), pp = widen(prev.proj);
    M4d ip, vp, ivp;
    vp = mul(v, p);
    if (!invert(p, ip) || !invert(vp, ivp)) return false;
    const M4d toPrev = mul(ivp, mul(pv, pp));
    M4d fromPrev;
    if (!invert(toPrev, fromPrev)) return false;
    SlCamera c;
    c.viewToClip = cur.proj; c.clipToView = narrow(ip);
    c.clipToPrevClip = narrow(toPrev); c.prevClipToClip = narrow(fromPrev);
    // Camera axes in world space (columns of the view's 3x3 part) and position.
    double ax[3][3]; fc4fw::cameraAxes(cur.view, ax);
    double pos[3]{};
    for (unsigned j = 0; j < 3; ++j) for (unsigned i = 0; i < 3; ++i) pos[i] -= double(cur.view[12 + j]) * ax[j][i];
    for (int i = 0; i < 3; ++i) {
        c.pos[i] = float(pos[i]); c.right[i] = float(ax[0][i]); c.up[i] = float(ax[1][i]); c.fwd[i] = float(-ax[2][i]); // RH: looks down -z
    }
    // Reverse-Z RH: z_clip = A z + B, w = -z: depth 1 at near, 0 at far.
    const double A = cur.proj[10], B = cur.proj[14];
    if (!(B > 0.) || !(A >= 0.)) return false;
    c.nearZ = float(B / (1. + A));
    c.farZ = A > 1e-7 ? float(B / A) : 100000.f; // infinite far plane: a large finite value
    c.fov = float(2. * std::atan(1. / double(cur.proj[5])));
    c.aspect = float(double(cur.proj[5]) / double(cur.proj[0]));
    for (float x : c.clipToPrevClip) if (!std::isfinite(x)) return false;
    out = c;
    return true;
}
// Generated frames per real one: menu 0 off, 1 x2, 2 x3, 3 x4; capped by
// what the GPU supports (DLSSGState::numFramesToGenerateMax).
inline int generatedFrames(int menu, int supported) noexcept {
    if (menu <= 0 || supported <= 0) return 0;
    return menu < supported ? menu : supported;
}
// Frames with a 3D scene in a row before generation starts (after a menu
// or a load, the history is new).
constexpr int kScenesBeforeStart = 4;
}
