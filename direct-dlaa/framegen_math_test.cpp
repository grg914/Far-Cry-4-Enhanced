// Pass 293: DLSS Frame Generation camera constants.
#include "framegen_math.hpp"
#include <cstdio>
namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } }
bool near(double a, double b, double e = 1e-4) { return std::abs(a - b) <= e * (1. + std::abs(b)); }
fc4fw::Mat4 identity() { fc4fw::Mat4 m{}; m[0] = m[5] = m[10] = m[15] = 1.f; return m; }
// Reverse-Z RH projection, centred: near n, far f.
fc4fw::Mat4 projection(double fovY, double aspect, double n, double f) {
    fc4fw::Mat4 p{};
    const double ys = 1. / std::tan(fovY / 2.);
    p[0] = float(ys / aspect); p[5] = float(ys);
    const double A = n / (f - n), B = f * n / (f - n);
    p[10] = float(A); p[11] = -1.f; p[14] = float(B);
    return p;
}
// Row-vector world->view of a camera at pos, turned by yaw around +y.
fc4fw::Mat4 view(double x, double y, double z, double yaw) {
    const double c = std::cos(yaw), s = std::sin(yaw);
    // camera axes in world: right (c,0,-s), up (0,1,0), back (s,0,c)
    const double ax[3][3]{{c, 0, -s}, {0, 1, 0}, {s, 0, c}};
    fc4fw::Mat4 v{};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) v[i * 4 + j] = float(ax[j][i]);
    const double pos[3]{x, y, z};
    for (int j = 0; j < 3; ++j) v[12 + j] = float(-(pos[0] * ax[j][0] + pos[1] * ax[j][1] + pos[2] * ax[j][2]));
    v[15] = 1.f;
    return v;
}
// Transform a row vector by M.
void apply(const fc4fw::Mat4& m, const double in[4], double out[4]) {
    for (int j = 0; j < 4; ++j) { out[j] = 0; for (int k = 0; k < 4; ++k) out[j] += in[k] * m[k * 4 + j]; }
}
}
int main() {
    using namespace fc4fg;
    fc4fw::Camera a{}, b{};
    a.proj = b.proj = projection(1.0, 16. / 9., 0.25, 4000.);
    a.view = view(1000, 50, -2000, 0.3);
    SlCamera s{};
    check(slCamera(a, a, s), "same camera");
    bool id = true;
    for (int i = 0; i < 16; ++i) id = id && near(s.clipToPrevClip[i], i % 5 == 0 ? 1. : 0., 1e-3) && near(s.prevClipToClip[i], i % 5 == 0 ? 1. : 0., 1e-3);
    check(id, "no motion: identity");
    check(near(s.nearZ, 0.25, 1e-3) && near(s.farZ, 4000., 1e-2), "near and far");
    check(near(s.fov, 1.0, 1e-4) && near(s.aspect, 16. / 9., 1e-4), "fov and aspect");
    check(near(s.pos[0], 1000, 1e-4) && near(s.pos[1], 50, 1e-4) && near(s.pos[2], -2000, 1e-4), "camera position");
    check(near(s.up[1], 1.) && near(s.fwd[0], -std::sin(0.3)) && near(s.fwd[2], -std::cos(0.3)), "camera axes");
    // A world point seen by the previous and the current camera: clipToPrevClip
    // takes its current clip position to its previous one.
    b.view = view(1000.5, 50, -2001, 0.32);
    check(slCamera(b, a, s), "moving camera");
    const double world[4]{1010, 52, -2030, 1};
    double vc[4], cc[4], vpv[4], pc[4], mapped[4];
    apply(b.view, world, vc); apply(b.proj, vc, cc);
    apply(a.view, world, vpv); apply(a.proj, vpv, pc);
    apply(s.clipToPrevClip, cc, mapped);
    bool same = true;
    for (int i = 0; i < 3; ++i) same = same && near(mapped[i] / mapped[3], pc[i] / pc[3], 1e-3);
    check(same, "clip to previous clip");
    double back[4]; apply(s.prevClipToClip, pc, back);
    same = true;
    for (int i = 0; i < 3; ++i) same = same && near(back[i] / back[3], cc[i] / cc[3], 1e-3);
    check(same, "previous clip to clip");
    fc4fw::Camera bad = a; bad.proj = identity(); bad.proj[10] = -1.f;
    check(!slCamera(bad, a, s), "refuses a projection that is not reverse-Z");
    check(generatedFrames(0, 3) == 0 && generatedFrames(1, 3) == 1 && generatedFrames(3, 1) == 1 && generatedFrames(2, 0) == 0, "generated frames");
    std::printf(failures ? "framegen_math_test failed\n" : "framegen_math_test passed\n");
    return failures ? 1 : 0;
}
