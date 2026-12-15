#pragma once
// Pass 289: live Reflex 2 Frame Warp, pure math (no D3D, tested on every platform).
//
// 1. decodeCamera: the game's camera constant buffer (928/960 bytes, the one
//    the existing Latewarp decoder reads) -> row-major, row-vector world->view
//    and view->clip matrices, as the qualified NGX recipe expects (same packing
//    as packDuniaLatewarp). Reverse-Z RH, centred projection.
// 2. Predictor: how far the camera turned AFTER the presented frame sampled
//    the mouse. FC4 renders frame N while the game thread already consumed
//    the mouse for N+1, so the counts the game read since the presented frame
//    sampled its input are known at Present, without reading the mouse
//    ourselves. The lag (in Present intervals) and the counts -> angle factor
//    are learned online by regression against the real camera of each frame
//    (mouse sensitivity, ADS, invert Y, Golden Path mouse fix: all measured).
// 3. rotateView: the late camera = rendered camera turned by that yaw / pitch
//    around its own position (rotation only: no translation guess).
#include <array>
#include <cmath>
#include <cstdint>
namespace fc4fw {
using Mat4 = std::array<float, 16>; // m[row * 4 + col], row vectors (p' = p * M)
struct Camera { Mat4 view{}, proj{}; unsigned width{}, height{}; };

inline bool cameraUploadBytes(unsigned bytes) noexcept { return bytes == 928 || bytes == 960; }

// words: the CPU copy of a whole camera upload (at least 232 floats).
inline bool decodeCamera(const float* w, unsigned words, Camera& out) noexcept {
    if (!w || words < 232) return false;
    const float vw = w[208], vh = w[209]; // _ViewportSize
    if (!(vw >= 64.f && vw <= 16384.f && vh >= 64.f && vh <= 16384.f) || vw != std::floor(vw) || vh != std::floor(vh)) return false;
    Camera c{};
    c.width = unsigned(vw); c.height = unsigned(vh);
    // Column-major storage (byte 480 projection, byte 560 _ViewMatrix): m[i][j] = w[base + 4j + i].
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 4; ++j) { c.proj[i * 4 + j] = w[120 + 4 * j + i]; c.view[i * 4 + j] = w[140 + 4 * j + i]; }
    for (float x : c.proj) if (!std::isfinite(x)) return false;
    for (float x : c.view) if (!std::isfinite(x)) return false;
    auto& p = c.proj;
    // Reverse-Z, right-handed: w_clip = -z_view, z_clip = A z + B with A, B > 0.
    if (!(p[0] > 0.f && p[5] > 0.f && p[10] > 0.f && p[14] > 0.f) || p[11] != -1.f) return false;
    for (unsigned i : {1u, 2u, 3u, 4u, 6u, 7u, 12u, 13u, 15u}) if (std::abs(p[i]) > 1e-6f) return false;
    // A sub-pixel shift would sit in p[8], p[9]; the warp wants the centred camera.
    if (std::abs(p[8]) > 0.01f || std::abs(p[9]) > 0.01f) return false;
    for (unsigned i : {1u, 2u, 3u, 4u, 6u, 7u, 8u, 9u, 12u, 13u, 15u}) p[i] = 0.f;
    if (std::abs(double(p[5]) / p[0] - double(vw) / vh) > 2e-3 * double(vw) / vh) return false;
    const auto& v = c.view;
    if (v[3] != 0.f || v[7] != 0.f || v[11] != 0.f || v[15] != 1.f) return false;
    for (unsigned a = 0; a < 3; ++a)
        for (unsigned b = a; b < 3; ++b) {
            double dot = 0;
            for (unsigned k = 0; k < 3; ++k) dot += double(v[4 * a + k]) * v[4 * b + k];
            if (std::abs(dot - (a == b ? 1. : 0.)) > 2e-3) return false;
        }
    out = c;
    return true;
}

// Camera axes in world space: column j of the 3x3 part (0 right, 1 up, 2 back).
inline void cameraAxes(const Mat4& v, double c[3][3]) noexcept {
    for (unsigned j = 0; j < 3; ++j) for (unsigned i = 0; i < 3; ++i) c[j][i] = v[i * 4 + j];
}
struct Angles { double yaw{}, pitch{}; };
// Yaw around world axis `up` (0..2), pitch toward it. The same definitions
// measure the game's turns and build the late camera, so the world's
// handedness and the sign conventions cancel out.
inline Angles anglesOf(const Mat4& v, int up) noexcept {
    double c[3][3]; cameraAxes(v, c);
    const double f[3]{-c[2][0], -c[2][1], -c[2][2]};
    const int a = (up + 1) % 3, b = (up + 2) % 3; // e_b = e_up x e_a
    const double s = f[up] < -1. ? -1. : f[up] > 1. ? 1. : f[up];
    return {std::atan2(f[b], f[a]), std::asin(s)};
}
inline double wrapAngle(double x) noexcept {
    const double pi = 3.14159265358979323846;
    while (x > pi) x -= 2 * pi;
    while (x < -pi) x += 2 * pi;
    return x;
}
inline void rotateAxis(double v[3], const double k[3], double angle) noexcept { // Rodrigues
    const double cs = std::cos(angle), sn = std::sin(angle);
    const double kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    const double x[3]{k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
    for (unsigned i = 0; i < 3; ++i) v[i] = v[i] * cs + x[i] * sn + k[i] * kv * (1 - cs);
}
// The rendered camera turned by dyaw / dpitch (the anglesOf definitions)
// around its own position.
inline Mat4 rotateView(const Mat4& v, int up, double dyaw, double dpitch) noexcept {
    double c[3][3]; cameraAxes(v, c);
    double pos[3]{};
    for (unsigned j = 0; j < 3; ++j) for (unsigned i = 0; i < 3; ++i) pos[i] -= double(v[12 + j]) * c[j][i];
    double u[3]{}; u[up] = 1;
    for (auto& axis : c) rotateAxis(axis, u, dyaw);
    const double f[3]{-c[2][0], -c[2][1], -c[2][2]};
    double r[3]{f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0]};
    const double n = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (n > 1e-3) { for (double& x : r) x /= n; for (auto& axis : c) rotateAxis(axis, r, dpitch); }
    Mat4 out{};
    for (unsigned i = 0; i < 3; ++i) for (unsigned j = 0; j < 3; ++j) out[i * 4 + j] = float(c[j][i]);
    for (unsigned j = 0; j < 3; ++j) out[12 + j] = float(-(pos[0] * c[j][0] + pos[1] * c[j][1] + pos[2] * c[j][2]));
    out[15] = 1.f;
    return out;
}

// Mouse counts the game consumed, per input API (0 DirectInput, 1 Raw Input),
// cumulative since the start.
struct InputTotals { long long x[2]{}, y[2]{}; };

class Predictor {
public:
    static constexpr int kSources = 2, kLags = 4;
    struct State {
        int source{-1}, lag{-1}, up{-1};
        double r2{}, kYaw{}, kPitch{}, mismatch{1.};
        bool trusted{};
    };
    // Once per Present, after the frame's camera is known (nullptr: none).
    void present(const InputTotals& t, const Mat4* view) noexcept {
        for (int s = 0; s < kSources; ++s) {
            const long long dx = primed_ ? t.x[s] - last_.x[s] : 0, dy = primed_ ? t.y[s] - last_.y[s] : 0;
            for (int k = kLags; k > 0; --k) { cx_[s][k] = cx_[s][k - 1]; cy_[s][k] = cy_[s][k - 1]; }
            cx_[s][0] = double(dx); cy_[s][0] = double(dy);
        }
        last_ = t; primed_ = true;
        if (!view) { haveAngles_ = false; return; }
        if (!trackUp(*view)) { haveAngles_ = false; return; }
        const int up = up_;
        const Angles a = anglesOf(*view, up);
        if (haveAngles_ && up == lastUp_) {
            const double dyaw = wrapAngle(a.yaw - angles_.yaw), dpitch = a.pitch - angles_.pitch;
            // Ignore teleports / cuts: no mouse turns 0.5 rad in one frame here.
            if (std::abs(dyaw) < 0.5 && std::abs(dpitch) < 0.5) learn(dyaw, dpitch);
        }
        angles_ = a; lastUp_ = up; haveAngles_ = true;
    }
    // Late turn for the frame just rendered: counts consumed after its sample.
    bool late(double& dyaw, double& dpitch) const noexcept {
        dyaw = dpitch = 0;
        if (!state_.trusted || !haveAngles_) return false;
        double x = 0, y = 0;
        for (int k = 0; k < state_.lag; ++k) { x += cx_[state_.source][k]; y += cy_[state_.source][k]; }
        dyaw = clampAngle(state_.kYaw * x); dpitch = clampAngle(state_.kPitch * y);
        return true;
    }
    const State& state() const noexcept { return state_; }
    int up() const noexcept { return up_; }
private:
    static double clampAngle(double a) noexcept { return a > kMaxTurn ? kMaxTurn : a < -kMaxTurn ? -kMaxTurn : a; }
    static constexpr double kMaxTurn = 0.06;   // rad (~3.4 deg) per frame at most
    static constexpr double kDecay = 0.985;    // ~1 s of frames
    static constexpr double kFast = 0.8;       // recent mismatch (menus, vehicles)
    // World up: the axis the camera's right vector never leans on (no roll
    // in first person). Only measured turns around a clear up axis are used.
    bool trackUp(const Mat4& v) noexcept {
        double c[3][3]; cameraAxes(v, c);
        for (int a = 0; a < 3; ++a) upScore_[a] = upScore_[a] * 0.9 + std::abs(c[0][a]);
        int best = 0;
        for (int a = 1; a < 3; ++a) if (upScore_[a] < upScore_[best]) best = a;
        double second = 1e30;
        for (int a = 0; a < 3; ++a) if (a != best && upScore_[a] < second) second = upScore_[a];
        if (up_ < 0 || upScore_[best] < 0.5 * upScore_[up_]) up_ = best;
        return upScore_[up_] <= 0.1 * second;
    }
    void learn(double dyaw, double dpitch) noexcept {
        for (int s = 0; s < kSources; ++s)
            for (int l = 0; l < kLags; ++l) {
                auto& f = fit_[s][l];
                const double x = cx_[s][l], y = cy_[s][l];
                f.xy = f.xy * kDecay + dyaw * x; f.xx = f.xx * kDecay + x * x; f.yy = f.yy * kDecay + dyaw * dyaw;
                f.py = f.py * kDecay + dpitch * y; f.pp = f.pp * kDecay + y * y;
            }
        int bs = -1, bl = -1; double best = 0;
        for (int s = 0; s < kSources; ++s)
            for (int l = 0; l < kLags; ++l) {
                const auto& f = fit_[s][l];
                if (f.xx < kMinActivity || f.yy <= 0) continue;
                const double r2 = f.xy * f.xy / (f.xx * f.yy);
                if (r2 > best) { best = r2; bs = s; bl = l; }
            }
        if (bs >= 0 && (state_.source < 0 || bs != state_.source || bl != state_.lag)) {
            const auto& cur = state_.source >= 0 ? fit_[state_.source][state_.lag] : fit_[bs][bl];
            const double curR2 = cur.xx > 0 && cur.yy > 0 ? cur.xy * cur.xy / (cur.xx * cur.yy) : 0;
            if (state_.source < 0 || best > curR2 + 0.05) { state_.source = bs; state_.lag = bl; }
        }
        if (state_.source < 0) return;
        const auto& f = fit_[state_.source][state_.lag];
        state_.r2 = f.xx > 0 && f.yy > 0 ? f.xy * f.xy / (f.xx * f.yy) : 0;
        state_.kYaw = f.xx > 0 ? f.xy / f.xx : 0;
        state_.kPitch = f.pp >= kMinActivity ? f.py / f.pp : 0;
        state_.up = up_;
        // Recent agreement: predicted vs real turn of the last frames.
        const double pred = state_.kYaw * cx_[state_.source][state_.lag];
        const double scale = std::abs(pred) + std::abs(dyaw);
        if (scale > 1e-4) state_.mismatch = state_.mismatch * kFast + (1 - kFast) * std::abs(pred - dyaw) / scale;
        state_.trusted = state_.lag >= 1 && state_.r2 >= 0.6 && state_.mismatch < 0.35 && state_.kYaw != 0;
    }
    static constexpr double kMinActivity = 400.; // decayed sum of squared counts
    struct Fit { double xy{}, xx{}, yy{}, py{}, pp{}; };
    Fit fit_[kSources][kLags]{};
    double cx_[kSources][kLags + 1]{}, cy_[kSources][kLags + 1]{};
    double upScore_[3]{};
    InputTotals last_{};
    Angles angles_{};
    State state_{};
    int up_{-1}, lastUp_{-1};
    bool primed_{}, haveAngles_{};
};
}
