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
    // Predictor: DirectInput counts drive the camera one Present later.
    {
        Predictor pr;
        InputTotals t{};
        const double kYaw = -0.0011, kPitch = 0.0009; // sign and scale unknown to the predictor
        double yaw = 0, pitch = 0, prevX = 0, prevY = 0;
        std::srand(7);
        bool trusted = false, lateOk = true;
        for (int frame = 0; frame < 600; ++frame) {
            const long long dx = std::rand() % 61 - 30, dy = std::rand() % 41 - 20;
            t.x[0] += dx; t.y[0] += dy;
            t.x[1] += std::rand() % 3 - 1; // unrelated raw input noise (an overlay)
            yaw += kYaw * prevX; pitch += kPitch * prevY;
            const Mat4 v = rotateView(v0, 2, yaw, pitch);
            pr.present(t, &v);
            prevX = double(dx); prevY = double(dy);
            double ly = 0, lp = 0;
            if (pr.late(ly, lp)) {
                trusted = true;
                if (frame > 200 && (!near(ly, kYaw * dx, 2e-4) || !near(lp, kPitch * dy, 2e-4))) lateOk = false;
            }
        }
        const auto& s = pr.state();
        check(trusted && s.trusted, "predictor trusted");
        check(s.source == 0 && s.lag == 1 && s.up == 2, "predictor picks DirectInput, lag 1, Z up");
        check(near(s.kYaw, kYaw, 1e-5) && near(s.kPitch, kPitch, 1e-5), "predictor factors");
        check(lateOk, "late turn = counts since the presented frame");
        // Menu: mouse moves, camera does not -> stop warping quickly.
        const Mat4 frozen = rotateView(v0, 2, yaw, pitch);
        for (int frame = 0; frame < 12; ++frame) { t.x[0] += 25; pr.present(t, &frozen); }
        double ly = 0, lp = 0;
        check(!pr.late(ly, lp) && ly == 0 && lp == 0, "no warp when the camera ignores the mouse");
        // No camera this frame -> no warp.
        pr.present(t, nullptr);
        check(!pr.late(ly, lp), "no warp without a camera");
    }
    // Lag 0 (single-threaded game): nothing late to show, never trusted.
    {
        Predictor pr; InputTotals t{}; double yaw = 0;
        std::srand(11);
        for (int frame = 0; frame < 400; ++frame) {
            const long long dx = std::rand() % 61 - 30;
            t.x[0] += dx; yaw += 0.001 * double(dx);
            const Mat4 v = rotateView(v0, 2, yaw, 0);
            pr.present(t, &v);
        }
        double ly = 0, lp = 0;
        check(pr.state().lag == 0 && !pr.late(ly, lp), "lag 0 is not warped");
    }
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("framewarp_live ok\n");
    return 0;
}
