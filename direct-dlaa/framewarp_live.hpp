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

// Pass 304: reverse-Z depth of a point `meters` in front of the camera
// (z_clip = A z + B, w_clip = -z: depth = B / d - A). 0 when the projection
// gives nothing usable (the weapon layer is then off).
inline float depthAtDistance(const Mat4& proj, float meters) noexcept {
    const double a = proj[10], b = proj[14];
    if (!(meters > 0.f) || !(b > 0)) return 0.f;
    const double d = b / meters - a;
    return d > 0 && d < 1 ? float(d) : 0.f;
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

// Pass 296 (2026-12-16 trial: jerky turns): the late turn is no longer "the
// counts of the last lag frames", which counted some counts twice when the
// game's simulation thread and Present raced (the game reads the mouse on
// its own thread; a frame's camera holds the counts up to a moving point).
// Instead the camera angle is tied to the running total of counts: at
// moments when the mouse and the camera are both still, nothing is pending,
// so camera = k * total + offset exactly. Those moments give the offset
// (anchor) and, between two of them, an exact k (turn / counts, no timing
// involved). While moving, the pending turn is offset + k * total now minus
// the rendered camera angle: never counted twice, whatever the timing.
//
// Pass 297 (2026-12-16 trial 16:15, video: still jerky): about 4 moving frames
// in 10 were not warped and the warp switched on and off within turns
// (`untrusted=1359 warped=1770 dropped=24`). A k off by 1 % adds up over a
// long turn (thousands of counts) until the bound check dropped the warp,
// and the picture jumped back by the late turn at once. Now:
// - drift: the pending turn must lie between none and all of the last two
//   frames' counts; outside, the pending reference follows (to that edge;
//   the still-to-still measure of k keeps the true anchor),
//   so a small k error never builds up. Only when the camera follows less
//   than half of the frame's counts twice in a row (menu, vehicle, aiming
//   with another sensitivity) is the warp dropped (`corrections=`);
// - once two measures of k agreed, a later measure that differs refines k
//   without stopping the warp (only a measure the camera did not follow does);
// - the shown late turn eases in over 4 frames when the warp starts and
//   eases out (halving) when trust is lost, never a jump of a whole late turn.
//
// Pass 303 (2026-12-16 trial 18:09: "better, still jerks at times, constant
// jerks when aiming with a weapon"): aiming narrows the field of view and the
// game turns less per count there. One k for both overshot every aimed frame
// (the warp showed the hip-fire turn, the next frame came back:
// `corrections=891` of 2570 warped) and the aimed measures dragged the
// hip-fire k down (-0.000592 -> -0.00054), so hip-fire turns jerked after
// aiming. Now each zoom (projection focal length) keeps its own k: no warp
// while the zoom changes, a zoom seen before warps at once with its own k, a
// new one warps once a still-to-still measure agrees with the k it came from
// (same turn speed, e.g. sprint) or once two of its own measures agree.
class Predictor {
public:
    static constexpr int kSources = 2, kLags = 4;
    struct State {
        int source{-1}, lag{-1}, up{-1};
        double r2{}, kYaw{}, kPitch{}, mismatch{1.};
        bool trusted{};
        bool anchored{};
        unsigned calibrations{}, rejected{}, dropped{};
        unsigned long long corrections{}; // Pass 297: re-anchored frames (drift)
        unsigned zoomChanges{}; double focal{}; // Pass 303: zoom changes settled, focal length in use
        unsigned sensitivityChanges{};          // Pass 303: k replaced after two agreeing far measures
    };
    // Pass 298: the last Present, for the framewarp_trace log lines.
    // flag: N no camera, S still (anchor), D dropped, C corrected, W pending, U not anchored.
    struct Trace {
        double c0{}, c1{}, dyaw{}, yaw{}, pitch{}, pend{}, out{};
        char flag{'N'};
        double calK{}; char cal{}; // calibration this Present: a accepted, g agreed, r rejected, 0 none
    };
    const Trace& trace() const noexcept { return tr_; }
    // Once per Present, after the frame's camera is known (nullptr: none).
    // focal: the projection's horizontal focal length (proj[0]); 0 = unknown.
    void present(const InputTotals& t, const Mat4* view, double focal = 0) noexcept {
        for (int s = 0; s < kSources; ++s) {
            const long long dx = primed_ ? t.x[s] - last_.x[s] : 0, dy = primed_ ? t.y[s] - last_.y[s] : 0;
            for (int k = kLags; k > 0; --k) { cx_[s][k] = cx_[s][k - 1]; cy_[s][k] = cy_[s][k - 1]; }
            cx_[s][0] = double(dx); cy_[s][0] = double(dy);
        }
        last_ = t; primed_ = true;
        pendYaw_ = pendPitch_ = 0; pendOk_ = false;
        tr_ = Trace{};
        if (!view || !trackUp(*view)) { haveAngles_ = false; anchored_ = refValid_ = false; stillRun_ = 0; stop(); finish(); return; }
        const int zoom = focal > 0 ? zoomState(focal) : 0;
        const int up = up_;
        const Angles a = anglesOf(*view, up);
        double dyaw = 0, dpitch = 0;
        if (haveAngles_ && up == lastUp_) {
            dyaw = wrapAngle(a.yaw - angles_.yaw); dpitch = a.pitch - angles_.pitch;
            // Teleports / cuts: no mouse turns 0.5 rad in one frame here.
            if (std::abs(dyaw) < 0.5 && std::abs(dpitch) < 0.5) { learn(dyaw, dpitch); yawAbs_ += dyaw; }
            else { anchored_ = refValid_ = false; yawAbs_ = a.yaw; }
        } else { anchored_ = refValid_ = false; yawAbs_ = a.yaw; stillRun_ = 0; }
        angles_ = a; lastUp_ = up; haveAngles_ = true;
        // Still: no counts for two Presents and no turn (walking bob and
        // recoil move the pitch a little; the pitch bound below handles it).
        const bool cameraStill = std::abs(dyaw) < 1e-4;
        const int s = state_.source >= 0 ? state_.source : 0;
        const bool moved = cx_[s][0] != 0 || cy_[s][0] != 0; // the input API that drives the camera
        stillRun_ = (!moved && cameraStill) ? stillRun_ + 1 : 0;
        tr_.c0 = cx_[s][0]; tr_.c1 = cx_[s][1]; tr_.dyaw = dyaw; tr_.yaw = yawAbs_; tr_.pitch = angles_.pitch;
        tr_.flag = 'U';
        // Pass 303: k changes with the zoom, so the anchor relation ends; a
        // still moment (also during the zoom change) anchors again, but never
        // measures k across a zoom change.
        if (zoom) anchored_ = false;
        if (stillRun_ >= 2) { anchor(s, t); tr_.flag = 'S'; if (zoom) refValid_ = false; }
        else if (anchored_) pending(s, t);
        finish();
        if (zoom == 1) { state_.trusted = false; stop(); } // nothing shown while the zoom changes
        tr_.pend = pendYaw_; tr_.out = outOk_ ? outYaw_ : 0;
    }
    // Late turn for the frame just rendered: the counts the game consumed
    // that its camera does not hold yet.
    bool late(double& dyaw, double& dpitch) const noexcept {
        dyaw = dpitch = 0;
        if (!outOk_ || !haveAngles_) return false;
        dyaw = clampAngle(outYaw_); dpitch = clampAngle(outPitch_);
        return true;
    }
    const State& state() const noexcept { return state_; }
    int up() const noexcept { return up_; }
private:
    static double clampAngle(double a) noexcept { return a > kMaxTurn ? kMaxTurn : a < -kMaxTurn ? -kMaxTurn : a; }
    static constexpr double kMaxTurn = 0.06;   // rad (~3.4 deg) per frame at most
    static constexpr double kDecay = 0.985;    // ~1 s of frames
    static constexpr double kFast = 0.8;       // recent mismatch (logs only)
    static constexpr double kMinCounts = 100.; // counts between two still moments to measure k
    static constexpr double kPitchLimit = 1.25; // rad: near the game's pitch stop, no pitch warp
    double kYaw() const noexcept { return yawCal_ ? kYaw_ : state_.kYaw; }
    double kPitch() const noexcept { return pitchCal_ ? kPitch_ : state_.kPitch; }
    // Mouse and camera still: nothing pending. Between two such moments the
    // camera turned exactly k * counts.
    void anchor(int s, const InputTotals& t) noexcept {
        const double x = double(t.x[s]), y = double(t.y[s]);
        // The reference survives a dropped warp (a wrong first k): only cuts,
        // missing cameras and a change of input API end it.
        if (refValid_ && anchorSource_ == s && state_.kYaw != 0) {
            const double dx = x - aX_, dy = y - aY_;
            if (std::abs(dx) >= kMinCounts) {
                const double k = (yawAbs_ - aYaw_) / dx;
                // Same sign and within 2x of the frame-by-frame fit, else the
                // camera did not follow the mouse (menu, vehicle, cutscene).
                // (The frame-by-frame fit is biased low when the timing races.)
                const double ratio = k / state_.kYaw;
                if (ratio > 0.3 && ratio < 3.0 && (!yawCal_ || std::abs(k - kYaw_) <= 0.5 * std::abs(kYaw_))) {
                    // Pass 297: once agreed, a differing measure refines k only.
                    // Pass 303: a new zoom's first measure may agree with the
                    // k of the zoom it came from.
                    const double ref = yawCal_ ? kYaw_ : guessYaw_;
                    const bool close = ref != 0 && std::abs(k - ref) <= 0.15 * std::abs(ref);
                    agree_ = agree_ || close;
                    tr_.cal = close ? 'g' : 'a'; tr_.calK = k;
                    kYaw_ = yawCal_ ? 0.6 * kYaw_ + 0.4 * k : k; yawCal_ = true; ++state_.calibrations; retryK_ = 0;
                } else if (ratio > 0.3 && ratio < 3.0 && retryK_ != 0 && std::abs(k - retryK_) <= 0.15 * std::abs(retryK_)) {
                    // Pass 303: the sensitivity changed in the options: two
                    // measures in a row agree on a new k the camera follows.
                    const double now = 0.5 * (k + retryK_);
                    if (pitchCal_ && kYaw_ != 0) kPitch_ *= now / kYaw_; // the same setting scales both axes
                    kYaw_ = now; agree_ = true; retryK_ = 0; ++state_.calibrations; ++state_.sensitivityChanges;
                    tr_.cal = 'g'; tr_.calK = k;
                } else {
                    ++state_.rejected; agree_ = false; tr_.cal = 'r'; tr_.calK = k;
                    retryK_ = ratio > 0.3 && ratio < 3.0 ? k : 0;
                }
            }
            if (std::abs(dy) >= kMinCounts && std::abs(aPitch_) < kPitchLimit && std::abs(angles_.pitch) < kPitchLimit && state_.kPitch != 0) {
                const double k = (angles_.pitch - aPitch_) / dy, ratio = k / state_.kPitch;
                if (ratio > 0.3 && ratio < 3.0) { kPitch_ = pitchCal_ ? 0.6 * kPitch_ + 0.4 * k : k; pitchCal_ = true; }
            }
        }
        anchored_ = refValid_ = true; anchorSource_ = s; misses_ = 0;
        aX_ = x; aY_ = y; aYaw_ = yawAbs_; aPitch_ = angles_.pitch; fixYaw_ = fixPitch_ = 0;
        pendOk_ = true; // nothing pending
    }
    // Pass 297: the counts of the last two frames bound what can be pending
    // (the camera holds every count read before them). Returns the amount
    // outside [lo, hi] (0 inside).
    static double outside(double v, double k, double c0, double c1) noexcept {
        const double a = k * c0, b = k * (c0 + c1);
        const double lo = (std::min)(0.0, (std::min)(a, b)), hi = (std::max)(0.0, (std::max)(a, b));
        return v < lo ? v - lo : v > hi ? v - hi : 0.0;
    }
    void pending(int s, const InputTotals& t) noexcept {
        if (s != anchorSource_) { anchored_ = false; return; }
        double py = aYaw_ + fixYaw_ + kYaw() * (double(t.x[s]) - aX_) - yawAbs_;
        double pp = aPitch_ + fixPitch_ + kPitch() * (double(t.y[s]) - aY_) - angles_.pitch;
        // Pass 297: outside what the last two frames' counts allow, the
        // anchor follows (drift of a slightly wrong k). Following less than
        // half of this frame's counts twice in a row: the camera does not
        // follow the mouse; stop until the next still moment.
        const double offYaw = outside(py, kYaw(), cx_[s][0], cx_[s][1]);
        if (offYaw != 0) {
            const bool ignored = std::abs(offYaw) > 0.5 * std::abs(kYaw() * cx_[s][0]) + 1e-3;
            if (ignored && ++misses_ >= 2) { anchored_ = false; ++state_.dropped; stop(); tr_.flag = 'D'; return; }
            if (!ignored) misses_ = 0;
            fixYaw_ -= offYaw; py -= offYaw; ++state_.corrections; tr_.flag = 'C';
        } else { misses_ = 0; tr_.flag = 'W'; }
        // No pitch warp before an exact pitch factor (the frame-by-frame fit
        // is biased) or near the pitch stop; the pitch anchor follows too.
        const double offPitch = outside(pp, kPitch(), cy_[s][0], cy_[s][1]);
        fixPitch_ -= offPitch; pp -= offPitch;
        if (!pitchCal_ || std::abs(angles_.pitch) >= kPitchLimit) pp = 0;
        pendYaw_ = py; pendPitch_ = pp; pendOk_ = true;
    }
    void finish() noexcept {
        state_.anchored = anchored_;
        if (yawCal_) state_.kYaw = kYaw_;
        if (pitchCal_) state_.kPitch = kPitch_;
        // Two still-to-still measures of k that agree: the camera follows
        // the mouse (the frame-by-frame r2 is low when the timing races).
        state_.trusted = anchored_ && yawCal_ && agree_ && state_.kYaw != 0;
        // Pass 297: what is shown eases in and out (no jump of a whole turn).
        if (state_.trusted && pendOk_) {
            if (ramp_ < kRamp) ++ramp_;
            const double w = double(ramp_) / kRamp;
            outYaw_ = pendYaw_ * w; outPitch_ = pendPitch_ * w; outOk_ = true;
        } else if (outOk_ && haveAngles_ && (std::abs(outYaw_) > 5e-4 || std::abs(outPitch_) > 5e-4)) {
            ramp_ = 0; outYaw_ *= 0.5; outPitch_ *= 0.5;
        } else stop();
    }
    void stop() noexcept { ramp_ = 0; outYaw_ = outPitch_ = 0; outOk_ = false; }
    static constexpr int kRamp = 4;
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
    // Frame-by-frame fit: which input API drives the camera, the sign and a
    // first k (biased when the timing races; the still moments refine it).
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
            if (state_.source < 0 || best > curR2 + 0.05) {
                if (state_.source >= 0 && bs != state_.source) {
                    yawCal_ = pitchCal_ = agree_ = false; anchored_ = refValid_ = false; guessYaw_ = 0;
                    for (auto& z : zooms_) z.yawCal = z.pitchCal = z.agree = false;
                }
                state_.source = bs; state_.lag = bl;
            }
        }
        if (state_.source < 0) return;
        // The fit's r2 over lags 0..lag (counts split across neighbouring
        // frames when the timing races): the best single lag is a lower bound.
        const auto& f = fit_[state_.source][state_.lag];
        state_.r2 = f.xx > 0 && f.yy > 0 ? f.xy * f.xy / (f.xx * f.yy) : 0;
        state_.kYaw = f.xx > 0 ? f.xy / f.xx : 0;
        state_.kPitch = f.pp >= kMinActivity ? f.py / f.pp : 0;
        state_.up = up_;
        const double pred = state_.kYaw * cx_[state_.source][state_.lag];
        const double scale = std::abs(pred) + std::abs(dyaw);
        if (scale > 1e-4) state_.mismatch = state_.mismatch * kFast + (1 - kFast) * std::abs(pred - dyaw) / scale;
    }
    // Pass 303: one calibration per zoom. Returns 1 while the zoom changes,
    // 2 on the frame another zoom settles (its calibration loaded), else 0.
    struct Zoom { double focal{}, kYaw{}, kPitch{}; bool yawCal{}, pitchCal{}, agree{}; unsigned long long used{}; };
    static constexpr int kZooms = 6;
    static bool sameFocal(double a, double b) noexcept { return std::abs(a - b) <= 1e-3 * (std::max)(a, b); }
    int zoomState(double f) noexcept {
        const bool changing = focal_ > 0 && !sameFocal(f, focal_);
        focal_ = f; ++zoomTick_;
        if (changing) return 1;
        if (zoom_ >= 0 && sameFocal(zooms_[zoom_].focal, f)) { zooms_[zoom_].used = zoomTick_; return 0; }
        // Settled on another zoom: keep this one's calibration, load that one's.
        const double from = yawCal_ ? kYaw_ : 0;
        if (zoom_ >= 0) zooms_[zoom_] = Zoom{zooms_[zoom_].focal, kYaw_, kPitch_, yawCal_, pitchCal_, agree_, zoomTick_};
        int slot = -1, oldest = 0;
        for (int i = 0; i < kZooms; ++i) {
            if (zooms_[i].focal > 0 && sameFocal(zooms_[i].focal, f)) { slot = i; break; }
            if (zooms_[i].used < zooms_[oldest].used) oldest = i;
        }
        if (slot < 0) { slot = oldest; zooms_[slot] = Zoom{f}; }
        const Zoom& z = zooms_[slot];
        zooms_[slot].used = zoomTick_;
        const bool first = zoom_ < 0;
        if (!first) ++state_.zoomChanges;
        zoom_ = slot; state_.focal = f;
        if (first) return 0; // the calibration so far belongs to this zoom
        kYaw_ = z.kYaw; kPitch_ = z.kPitch; yawCal_ = z.yawCal; pitchCal_ = z.pitchCal; agree_ = z.agree; retryK_ = 0;
        if (from != 0) guessYaw_ = from;
        return 2;
    }
    Zoom zooms_[kZooms]{};
    int zoom_{-1};
    unsigned long long zoomTick_{};
    double focal_{}, guessYaw_{}, retryK_{};
    static constexpr double kMinActivity = 400.; // decayed sum of squared counts
    struct Fit { double xy{}, xx{}, yy{}, py{}, pp{}; };
    Fit fit_[kSources][kLags]{};
    double cx_[kSources][kLags + 1]{}, cy_[kSources][kLags + 1]{};
    double upScore_[3]{};
    InputTotals last_{};
    Angles angles_{};
    State state_{};
    Trace tr_{};
    double yawAbs_{}, aYaw_{}, aPitch_{}, aX_{}, aY_{}, kYaw_{}, kPitch_{}, pendYaw_{}, pendPitch_{};
    int up_{-1}, lastUp_{-1}, anchorSource_{-1};
    unsigned stillRun_{}, misses_{};
    int ramp_{};
    double outYaw_{}, outPitch_{}, fixYaw_{}, fixPitch_{}; // Pass 297: shown turn, anchor follow (pending only, not k)
    bool primed_{}, haveAngles_{}, anchored_{}, refValid_{}, agree_{}, yawCal_{}, pitchCal_{}, pendOk_{}, outOk_{};
};
}
