#include <algorithm>
// Pass 289: Frame Warp live math (camera decode, late turn predictor, late view).
#include "framewarp_live.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace fc4fw;
namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } }
bool near(double a, double b, double eps) { return std::abs(a - b) <= eps; }
// Same numbers on every compiler (std::rand differs between MSVC and GCC).
unsigned gSeed = 1;
void seed(unsigned s) { gSeed = s ? s : 1; }
int rnd() { gSeed ^= gSeed << 13; gSeed ^= gSeed >> 17; gSeed ^= gSeed << 5; return int(gSeed & 0x7fffffff); }
// Camera at pos looking along +X, world Z up (FC4's Dunia convention is not assumed: up is learned).
Mat4 baseView(const double pos[3]) {
    const double c[3][3]{{0, -1, 0}, {0, 0, 1}, {-1, 0, 0}}; // right, up, back
    Mat4 v{};
    for (unsigned i = 0; i < 3; ++i) for (unsigned j = 0; j < 3; ++j) v[i * 4 + j] = float(c[j][i]);
    for (unsigned j = 0; j < 3; ++j) v[12 + j] = float(-(pos[0] * c[j][0] + pos[1] * c[j][1] + pos[2] * c[j][2]));
    v[15] = 1.f;
    return v;
}
void encode(const Mat4& view, float* w, unsigned width, unsigned height) {
    Mat4 p{};
    const float fy = 1.f / std::tan(0.5f * 1.0f), fx = fy * float(height) / float(width);
    const float n = 0.1f, f = 4000.f, a = n / (f - n), b = f * n / (f - n);
    p[0] = fx; p[5] = fy; p[10] = a; p[11] = -1.f; p[14] = b;
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 4; ++j) { w[120 + 4 * j + i] = p[i * 4 + j]; w[140 + 4 * j + i] = view[i * 4 + j]; }
    w[208] = float(width); w[209] = float(height);
}
}
int main() {
    const double pos[3]{120.5, -33.25, 18.0};
    const Mat4 v0 = baseView(pos);
    // Late view: angles move by exactly the requested turn; position kept; rigid.
    {
        const auto a0 = anglesOf(v0, 2);
        check(near(a0.yaw, 0, 1e-6) && near(a0.pitch, 0, 1e-6), "base angles");
        const Mat4 v1 = rotateView(v0, 2, 0.3, -0.2);
        const auto a1 = anglesOf(v1, 2);
        check(near(a1.yaw, 0.3, 1e-5) && near(a1.pitch, -0.2, 1e-5), "rotateView angles");
        const Mat4 v2 = rotateView(v1, 2, -0.05, 0.04);
        const auto a2 = anglesOf(v2, 2);
        check(near(a2.yaw, 0.25, 1e-5) && near(a2.pitch, -0.16, 1e-5), "rotateView composes");
        double c[3][3]; cameraAxes(v2, c);
        check(near(std::abs(c[0][2]), 0, 1e-5), "no roll after turn");
        double p[3]{};
        for (unsigned j = 0; j < 3; ++j) for (unsigned i = 0; i < 3; ++i) p[i] -= double(v2[12 + j]) * c[j][i];
        check(near(p[0], pos[0], 1e-3) && near(p[1], pos[1], 1e-3) && near(p[2], pos[2], 1e-3), "position kept");
        const Mat4 same = rotateView(v1, 2, 0, 0);
        bool identical = true; for (unsigned i = 0; i < 16; ++i) identical &= near(same[i], v1[i], 1e-5);
        check(identical, "zero turn is identity");
    }
    // Camera decode.
    {
        std::vector<float> w(240, 0.f);
        const Mat4 v = rotateView(v0, 2, 1.1, 0.3);
        encode(v, w.data(), 3840, 2160);
        Camera c{};
        check(decodeCamera(w.data(), 240, c), "decode camera");
        bool ok = c.width == 3840 && c.height == 2160;
        for (unsigned i = 0; i < 16; ++i) ok &= c.view[i] == v[i];
        ok &= c.proj[11] == -1.f && c.proj[14] > 0.f && c.proj[0] > 0.f;
        check(ok, "decoded matrices");
        // Pass 304: weapon threshold = the depth 1 m away (depth = n / d with n = 0.1 here, ~0.1).
        const auto depthOf = [&](double d) { return (c.proj[14] - c.proj[10] * d) / d; };
        const float near1m = depthAtDistance(c.proj, 1.0f);
        check(std::abs(near1m - depthOf(1.0)) < 1e-6 && depthOf(0.5) > near1m && depthOf(2.0) < near1m && std::abs(near1m - 0.1f) < 1e-3, "weapon depth threshold at 1 m");
        check(depthAtDistance(c.proj, 0.05f) == 0.f && depthAtDistance(Mat4{}, 1.0f) == 0.f, "no threshold inside the near plane or without a projection");
        auto bad = w; bad[134] = 1.f; // proj[11] (m[2][3] at 120 + 4*3 + 2)
        check(!decodeCamera(bad.data(), 240, c), "refuse non reverse-Z");
        bad = w; bad[208] = 3840.5f;
        check(!decodeCamera(bad.data(), 240, c), "refuse odd viewport");
        bad = w; bad[140] = 2.f;
        check(!decodeCamera(bad.data(), 240, c), "refuse non rigid view");
        check(!decodeCamera(w.data(), 200, c), "refuse short upload");
        std::vector<float> noise(240);
        for (unsigned i = 0; i < 240; ++i) noise[i] = float((i * 7919u) % 1000u) * 0.37f;
        check(!decodeCamera(noise.data(), 240, c), "refuse other buffers");
    }
    // Predictor (Pass 296): the game reads the mouse on its own thread, so a
    // frame's counts reach the presented camera now or one frame later, at
    // random. The late turn must be exactly the counts not in the camera yet.
    {
        Predictor pr;
        InputTotals t{};
        const double kYaw = -0.0011, kPitch = 0.0009; // sign and scale unknown to the predictor
        double yaw = 0, pitch = 0, carryX = 0, carryY = 0;
        seed(7);
        int warped = 0, moving = 0, wrong = 0;
        for (int frame = 0; frame < 1500; ++frame) {
            // Sweeps one way then the other, the hand stopping in between.
            const bool rest = frame % 40 >= 34;
            const long long sweep = (frame / 40) % 3 == 0 ? 1 : (frame / 40) % 3 == 1 ? -1 : 0;
            // (the pitch stays clear of the game's pitch stop)
            const long long pull = pitch > 0.4 ? -6 : pitch < -0.4 ? 6 : 0;
            const long long dx = rest ? 0 : sweep * 12 + rnd() % 41 - 20, dy = rest ? 0 : pull + ((frame / 80) % 2 ? 8 : -8) + rnd() % 41 - 20;
            t.x[0] += dx; t.y[0] += dy;
            t.x[1] += rnd() % 3 - 1; // unrelated raw input noise (an overlay)
            // Last frame's leftover counts always land now; this frame's land
            // now or next frame.
            const bool now = rnd() % 2 == 0;
            yaw += kYaw * carryX; pitch += kPitch * carryY; carryX = carryY = 0;
            if (now) { yaw += kYaw * double(dx); pitch += kPitch * double(dy); } else { carryX = double(dx); carryY = double(dy); }
            const Mat4 v = rotateView(v0, 2, yaw, pitch);
            pr.present(t, &v);
            double ly = 0, lp = 0;
            if (frame > 400 && dx) ++moving;
            if (pr.late(ly, lp)) {
                if (frame > 400 && dx) ++warped;
                if (frame > 400 && (!near(ly, kYaw * carryX, 1e-6) || !near(lp, kPitch * carryY, 1e-6))) { ++wrong; if (std::getenv("FWDBG")) std::printf("wrong f=%d ly=%.9f exp=%.9f lp=%.9f exp=%.9f pitch=%.4f yaw=%.4f dx=%lld dy=%lld kp=%.7f\n", frame, ly, kYaw * carryX, lp, kPitch * carryY, pitch, yaw, dx, dy, pr.state().kPitch); }
            }
        }
        const auto& s = pr.state();
        check(s.trusted && s.source == 0 && s.up == 2, "predictor trusted, DirectInput, Z up");
        check(near(s.kYaw, kYaw, 1e-6) && near(s.kPitch, kPitch, 1e-6), "exact factors from still moments");
        check(wrong == 0, "late turn = counts not in the camera yet, never counted twice");
        check(warped > moving * 9 / 10, "late turn available while moving");
        // Menu: mouse moves, camera does not -> stop warping within 3 frames.
        const Mat4 frozen = rotateView(v0, 2, yaw, pitch);
        for (int frame = 0; frame < 2; ++frame) { t.x[0] += 0; pr.present(t, &frozen); } // settle
        for (int frame = 0; frame < 4; ++frame) { t.x[0] += 25; pr.present(t, &frozen); }
        double ly = 0, lp = 0;
        check(!pr.late(ly, lp) && ly == 0 && lp == 0, "no warp when the camera ignores the mouse");
        // No camera this frame -> no warp.
        pr.present(t, nullptr);
        check(!pr.late(ly, lp), "no warp without a camera");
    }
    // Pass 297: the game's factor drifts a little (k 2 % higher) and turns go
    // on for hundreds of frames with no still moment: the warp must not stop
    // (it used to, once the error built up), the late turn stays within the
    // last two frames' counts, and what is shown never jumps by more.
    {
        Predictor pr; InputTotals t{};
        double kYaw = -0.0011, yaw = 0, carry = 0, prev = 0, c1 = 0;
        seed(13);
        int moving = 0, warped = 0, off = 0, jumps = 0;
        for (int frame = 0; frame < 2000; ++frame) {
            if (frame == 600) kYaw *= 1.02;
            const bool rest = frame < 600 && frame % 40 >= 34;
            const long long dir = (frame / 200) % 2 ? -1 : 1;
            const long long dx = rest ? 0 : dir * (15 + rnd() % 21 - 10);
            t.x[0] += dx;
            yaw += kYaw * carry; carry = 0;
            if (rnd() % 2 == 0) yaw += kYaw * double(dx); else carry = double(dx);
            const Mat4 v = rotateView(v0, 2, yaw, 0);
            pr.present(t, &v);
            double ly = 0, lp = 0;
            const bool ok = pr.late(ly, lp);
            const double span = std::abs(kYaw) * (std::abs(double(dx)) + std::abs(c1)) * 1.05 + 1e-6;
            if (frame > 600 && dx) {
                ++moving;
                if (ok) ++warped;
                if (std::abs(ly - kYaw * carry) > span) ++off;
                if (std::abs(ly - prev) > span) ++jumps;
            }
            prev = ly; c1 = double(dx);
        }
        check(warped > moving * 95 / 100, "warp keeps going when k drifts (no stills)");
        check(off == 0, "late turn within the last two frames' counts");
        check(jumps == 0, "shown late turn never jumps by more than two frames' counts");
        check(pr.state().corrections > 0 && pr.state().dropped == 0, "drift followed, not dropped");
    }
    // Pass 303: aiming narrows the zoom and halves the turn per count. Hip
    // fire keeps its exact k, the aimed zoom gets its own, no warp while the
    // zoom changes, and a zoom seen before warps again from the next still
    // moment (no new measure needed).
    {
        Predictor pr; InputTotals t{};
        const double kHip = -0.0011, kAim = -0.00045, fHip = 1.0, fAim = 1.9;
        double yaw = 0, carry = 0, k = kHip, f = fHip;
        seed(21);
        int wrong = 0, duringZoom = 0, aimMoving = 0, aimWarped = 0, hipBackFrame = -1;
        for (int frame = 0; frame < 3000; ++frame) {
            // 0..799 hip, 800..809 zoom in, 810..1599 aimed, 1600..1609 zoom out, then hip, then aim again from 2400.
            const int ph = frame < 800 ? 0 : frame < 810 ? 1 : frame < 1600 ? 2 : frame < 1610 ? 3 : frame < 2400 ? 0 : frame < 2410 ? 1 : 2;
            const bool zooming = ph == 1 || ph == 3;
            if (ph == 1) f += (fAim - fHip) / 10; else if (ph == 3) f -= (fAim - fHip) / 10;
            // The game takes the new turn speed when the zoom starts; the hand keeps moving.
            if (ph == 1 || ph == 2) k = kAim; else k = kHip;
            if (ph == 2) f = fAim; else if (ph == 0) f = fHip;
            const bool rest = frame % 40 >= 34;
            const long long dx = rest ? 0 : ((frame / 40) % 2 ? -1 : 1) * (15 + rnd() % 21 - 10);
            t.x[0] += dx;
            yaw += k * carry; carry = 0;
            if (rnd() % 2 == 0) yaw += k * double(dx); else carry = double(dx);
            const Mat4 v = rotateView(v0, 2, yaw, 0);
            pr.present(t, &v, f);
            double ly = 0, lp = 0;
            const bool ok = pr.late(ly, lp);
            if (zooming && ok) ++duringZoom;
            if (ok && frame > 400 && !zooming && !near(ly, k * carry, 1e-6)) ++wrong;
            if (frame >= 2410 && dx) { ++aimMoving; if (ok) ++aimWarped; }
            if (frame >= 1610 && frame < 2400 && hipBackFrame < 0 && ok && dx) hipBackFrame = frame;
            if (std::getenv("FWDBG") && ok && frame > 400 && !zooming && !near(ly, k * carry, 1e-6)) std::printf("zoom wrong f=%d ly=%.7f exp=%.7f\n", frame, ly, k * carry);
        }
        check(duringZoom == 0, "no warp while the zoom changes");
        check(wrong == 0, "aimed and hip-fire late turns use their own k");
        check(hipBackFrame >= 1610 && hipBackFrame <= 1640, "hip fire warps again from the first still moment after aiming");
        check(aimWarped > aimMoving * 9 / 10, "second aim warps at once with its own k");
        check(pr.state().zoomChanges == 3 && near(pr.state().focal, fAim, 1e-6), "zoom changes counted");
    }
    // Pass 303: the player doubles the sensitivity in the options. The warp
    // must not stay off (measures far from k used to be rejected forever):
    // two agreeing measures replace k, then late turns are exact again.
    {
        Predictor pr; InputTotals t{};
        double k = -0.0011, yaw = 0, carry = 0;
        seed(31);
        int wrongAfter = 0, moving = 0, warped = 0;
        for (int frame = 0; frame < 2400; ++frame) {
            if (frame == 800) k *= 2.0;
            const bool rest = frame % 40 >= 34;
            const long long dx = rest ? 0 : ((frame / 40) % 2 ? -1 : 1) * (15 + rnd() % 21 - 10);
            t.x[0] += dx;
            yaw += k * carry; carry = 0;
            if (rnd() % 2 == 0) yaw += k * double(dx); else carry = double(dx);
            const Mat4 v = rotateView(v0, 2, yaw, 0);
            pr.present(t, &v, 1.0);
            double ly = 0, lp = 0;
            const bool ok = pr.late(ly, lp);
            if (frame >= 1200 && dx) { ++moving; if (ok) ++warped; if (ok && !near(ly, k * carry, 1e-6)) ++wrongAfter; }
        }
        check(pr.state().sensitivityChanges == 1 && near(pr.state().kYaw, -0.0022, 1e-6), "new sensitivity measured");
        check(warped > moving * 9 / 10 && wrongAfter == 0, "warp exact again after a sensitivity change");
    }
    // Camera holds every count at Present (single-threaded game): nothing late.
    {
        Predictor pr; InputTotals t{}; double yaw = 0;
        seed(11);
        double worst = 0;
        for (int frame = 0; frame < 800; ++frame) {
            const long long dx = frame % 40 >= 34 ? 0 : rnd() % 61 - 30;
            t.x[0] += dx; yaw += 0.001 * double(dx);
            const Mat4 v = rotateView(v0, 2, yaw, 0);
            pr.present(t, &v);
            double ly = 0, lp = 0;
            if (pr.late(ly, lp) && frame > 300) worst = std::max(worst, std::abs(ly));
        }
        check(worst < 1e-6, "nothing pending when the camera holds every count");
    }
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("framewarp_live ok\n");
    return 0;
}
