// Portable tests for the direct DLAA decision logic.
#include "direct_dlaa_core.hpp"
#include "dxbc_rdef.hpp"
#include <cstring>
#include <vector>
#include <cstdio>
#include <cstdlib>

using namespace fc4direct;
static int failures = 0;
#define CHECK(c) do { if(!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while(0)

static FrameReport seen(bool published = false) { FrameReport r; r.motionSeen = r.anchorSeen = true; r.published = published; return r; }

static void halton_sequence() {
    // Known Halton(2,3) values, centered.
    const auto j1 = haltonJitter(0, 8), j2 = haltonJitter(1, 8), j9 = haltonJitter(8, 8);
    CHECK(std::fabs(j1.x - 0.f) < 1e-6f && std::fabs(j1.y - (1.f/3 - .5f)) < 1e-6f);
    CHECK(std::fabs(j2.x - (-.25f)) < 1e-6f && std::fabs(j2.y - (2.f/3 - .5f)) < 1e-6f);
    CHECK(j9.x == j1.x && j9.y == j1.y); // period = phases
    float sx = 0, sy = 0;
    for (uint64_t f = 0; f < 8; ++f) {
        const auto j = haltonJitter(f, 8);
        CHECK(j.x >= -.5f && j.x < .5f && j.y >= -.5f && j.y < .5f);
        sx += j.x; sy += j.y;
    }
    CHECK(std::fabs(sx / 8) < .07f && std::fabs(sy / 8) < .07f); // roughly centered
}

static void viewport_policy() {
    Viewport full{0, 0, 3840, 2160, 0, 1}, partial{0, 0, 2048, 2048, 0, 1}, offset{1, 0, 3840, 2160, 0, 1};
    CHECK(fullExtentViewport(full, 3840, 2160));
    CHECK(!fullExtentViewport(partial, 3840, 2160));
    CHECK(!fullExtentViewport(offset, 3840, 2160));
    CHECK(!fullExtentViewport(full, 0, 0));
    const auto s = shiftedViewport(full, {.25f, -.125f});
    CHECK(s.x == .25f && s.y == -.125f && s.w == full.w && s.h == full.h && s.minZ == 0 && s.maxZ == 1);
}

static void learning_requires_backend_and_streak() {
    Controller c;
    CHECK(c.mode() == Mode::learning && !c.decision().jitter);
    c.onPresent(seen()); c.onPresent(seen());
    CHECK(!c.decision().wantBackend);
    c.onPresent(seen());
    CHECK(c.mode() == Mode::learning && c.decision().wantBackend && !c.decision().jitter);
    c.setBackendReady(true);
    CHECK(c.mode() == Mode::learning); // arming happens on the next observed frame
    c.onPresent(seen());
    CHECK(c.mode() == Mode::armed && c.decision().jitter && c.decision().reset);
    // A missing anchor during learning restarts the streak.
    Controller d; d.setBackendReady(true);
    d.onPresent(seen()); d.onPresent(FrameReport{true, false}); d.onPresent(seen()); d.onPresent(seen());
    CHECK(d.mode() == Mode::learning);
    d.onPresent(seen());
    CHECK(d.mode() == Mode::armed);
}

static Controller armed() {
    Controller c; c.setBackendReady(true);
    for (int i = 0; i < 3; ++i) c.onPresent(seen());
    return c;
}

static void publication_clears_reset_and_counts() {
    auto c = armed();
    for (int i = 0; i < 600; ++i) { c.onPresent(seen(true)); CHECK(c.mode() == Mode::armed && !c.decision().reset && c.decision().jitter); }
    CHECK(c.stats().consecutive == 600 && c.stats().maxConsecutive == 600 && c.stats().published == 600);
}

static void misses_reset_then_fall_back_then_relearn() {
    auto c = armed();
    c.onPresent(seen(true));
    c.onPresent(seen(false));
    CHECK(c.mode() == Mode::armed && c.decision().reset && c.stats().consecutive == 0);
    c.onPresent(seen(true));
    CHECK(!c.decision().reset);
    for (uint32_t i = 0; i + 1 < c.config().maxMisses; ++i) { c.onPresent(FrameReport{}); CHECK(c.mode() == Mode::armed && c.decision().jitter && c.decision().reset); }
    c.onPresent(FrameReport{});
    CHECK(c.mode() == Mode::fallback && !c.decision().jitter && c.stats().fallbacks == 1);
    for (uint32_t i = 0; i + 1 < c.config().cooldown; ++i) { c.onPresent(seen()); CHECK(c.mode() == Mode::fallback && !c.decision().jitter); }
    c.onPresent(seen());
    CHECK(c.mode() == Mode::learning && !c.decision().jitter);
    for (int i = 0; i < 3; ++i) c.onPresent(seen());
    CHECK(c.mode() == Mode::armed && c.decision().reset); // backend still ready
}

static void terminal_conditions() {
    auto c = armed();
    FrameReport lost = seen(true); lost.deviceLost = true;
    c.onPresent(lost);
    CHECK(c.mode() == Mode::dead && !c.decision().jitter);
    c.restart(); c.setBackendReady(true);
    for (int i = 0; i < 10; ++i) c.onPresent(seen(true));
    CHECK(c.mode() == Mode::dead && !c.decision().jitter); // never re-arms

    auto b = armed();
    FrameReport failed = seen(false); failed.backendFailed = true;
    b.onPresent(failed); b.onPresent(seen(true)); b.onPresent(failed);
    CHECK(b.mode() != Mode::dead);
    b.onPresent(failed);
    CHECK(b.mode() == Mode::dead && b.stats().backendFailures == 3);

    auto k = armed(); k.backendBroken();
    CHECK(k.mode() == Mode::dead && !k.decision().jitter);
}

static void resize_returns_to_learning() {
    auto c = armed();
    c.restart();
    CHECK(c.mode() == Mode::learning && !c.decision().jitter);
    for (int i = 0; i < 5; ++i) c.onPresent(seen());
    CHECK(c.mode() == Mode::learning && c.decision().wantBackend);
    c.setBackendReady(true); c.onPresent(seen());
    CHECK(c.mode() == Mode::armed);
    c.setBackendReady(false);
    CHECK(c.mode() == Mode::learning && !c.decision().jitter);
}

static void jitter_changes_every_armed_frame() {
    auto c = armed();
    auto a = c.decision().offset;
    c.onPresent(seen(true));
    auto b = c.decision().offset;
    CHECK(a.x != b.x || a.y != b.y);
}

// Only a Present consumes a Halton phase or counts a reset: re-evaluating the
// decision (backend readiness while armed) keeps the frame's offset.
static void non_present_decisions_keep_the_frame_offset() {
    auto c = armed();
    const auto a = c.decision().offset;
    const auto resets = c.stats().resets;
    c.setBackendReady(true); c.setBackendReady(true);
    CHECK(c.decision().jitter && c.decision().offset.x == a.x && c.decision().offset.y == a.y);
    CHECK(c.stats().resets == resets);
    c.onPresent(seen(true));
    const auto b = c.decision().offset;
    CHECK(b.x != a.x || b.y != a.y);
    const auto expected = haltonJitter(1, c.config().phases); // second armed frame
    CHECK(b.x == expected.x && b.y == expected.y);
}

// Pass 255: a minimal DXBC with an RDEF chunk (SM 5.0 layout): a texture at t0
// and cbuffer "Terrain" at b3 holding Dither (offset 0) and _VTextureMipBias (offset 20).
static void put32(std::vector<unsigned char>& v, size_t at, uint32_t x) { if (v.size() < at + 4) v.resize(at + 4); std::memcpy(v.data() + at, &x, 4); }
static std::vector<unsigned char> fakeShader(uint32_t target, uint32_t cbSlot) {
    std::vector<unsigned char> r(400, 0);
    const size_t varStride = (target & 0xffff) >= 0x500 ? 40 : 24;
    const uint32_t cbOff = 28, bindOff = 52, varOff = 116, str = uint32_t(varOff + 2 * varStride);
    const char* names[] = {"Tex", "Terrain", "Dither", "_VTextureMipBias"};
    uint32_t at[4]; uint32_t p = str;
    for (int i = 0; i < 4; ++i) { at[i] = p; std::memcpy(r.data() + p, names[i], std::strlen(names[i]) + 1); p += uint32_t(std::strlen(names[i]) + 1); }
    put32(r, 0, 1); put32(r, 4, cbOff); put32(r, 8, 2); put32(r, 12, bindOff); put32(r, 16, target);
    put32(r, cbOff, at[1]); put32(r, cbOff + 4, 2); put32(r, cbOff + 8, varOff); put32(r, cbOff + 12, 32); put32(r, cbOff + 20, 0);
    put32(r, bindOff, at[0]); put32(r, bindOff + 4, 2); put32(r, bindOff + 20, 0);           // texture t0
    put32(r, bindOff + 32, at[1]); put32(r, bindOff + 36, 0); put32(r, bindOff + 52, cbSlot); // cbuffer
    put32(r, varOff, at[2]); put32(r, varOff + 4, 0); put32(r, varOff + 8, 16);
    put32(r, varOff + varStride, at[3]); put32(r, varOff + varStride + 4, 20); put32(r, varOff + varStride + 8, 4);
    std::vector<unsigned char> d(36, 0);
    std::memcpy(d.data(), "DXBC", 4); put32(d, 28, 1); put32(d, 32, 36);
    d.insert(d.end(), {'R', 'D', 'E', 'F'}); put32(d, 40, uint32_t(r.size())); d.insert(d.end(), r.begin(), r.end());
    put32(d, 24, uint32_t(d.size()));
    return d;
}
static void rdef_variable() {
    CbVariable v{};
    auto sm5 = fakeShader(0xffff0500u, 3);
    CHECK(findCbVariable(sm5.data(), sm5.size(), "VTextureMipBias", &v));
    CHECK(v.slot == 3 && v.offset == 20 && v.size == 4 && v.cbSize == 32);
    auto sm4 = fakeShader(0xffff0400u, 5);
    CHECK(findCbVariable(sm4.data(), sm4.size(), "VTextureMipBias", &v) && v.slot == 5 && v.offset == 20);
    CHECK(!findCbVariable(sm5.data(), sm5.size(), "Missing", &v));
    CHECK(!findCbVariable(sm5.data(), sm5.size(), "TextureMipBiasX", &v));
    auto cut = sm5; cut.resize(cut.size() - 40); // truncated chunk: refused, no read past the end
    CHECK(!findCbVariable(cut.data(), cut.size(), "VTextureMipBias", &v));
    auto bad = fakeShader(0xffff0500u, 20); // bind point out of range
    CHECK(!findCbVariable(bad.data(), bad.size(), "VTextureMipBias", &v));
    CHECK(!findCbVariable(nullptr, 0, "VTextureMipBias", &v));
}

int main() {
    for(int desired=0;desired<=2;++desired)for(int applied=-1;applied<=2;++applied)
        for(int mode=0;mode<4;++mode)
            CHECK(needNativeMarkers(desired,applied,mode)==(desired!=0||applied>=1||mode>=2));
    PresentWindow window;PresentSummary summary{};
    CHECK(!window.add(100,1000,1,summary)&&!window.add(110,1000,1,summary));
    CHECK(!window.add(250,1000,2,summary)&&!window.count);
    std::int64_t time=250;
    for(int interval=120;interval>=1;--interval){
        time+=interval;
        CHECK(window.add(time,1000,2,summary)==(interval==1));
    }
    CHECK(summary.avgMs==60.5&&summary.p50==60.5&&summary.p95==114&&summary.p99==119&&summary.maxMs==120);
    CHECK(!window.add(time+900,1000,2,summary)&&window.count==1&&window.ms[0]==900.);
    CHECK(!window.add(time,1000,2,summary)&&!window.count);
    CHECK(!window.add(time+1,0,2,summary)&&!window.last);
    ReflexApplication level;
    level.result(2,1,false);
    CHECK(!level.current(1,2)&&!level.needed(2,120)&&level.needed(1,2));
    level.result(1,1,true);level.result(2,4,false);
    CHECK(level.applied==1 && !level.needed(2,123) && level.needed(2,124) && level.needed(0,5));
    level.result(2,124,true);
    CHECK(level.applied==2 && !level.current(123,125) && level.current(124,125) &&
          !level.current(124,189) && !level.current(125,125));
    static_assert(fc4direct::historyGap(0.f)&&fc4direct::historyGap(250.f)&&
                  fc4direct::historyGap(1500.f)&&!fc4direct::historyGap(16.f));
    rdef_variable();
    halton_sequence();
    viewport_policy();
    CHECK(engineRenderSize(3840, 2.f/3.f) == 2560 && engineRenderSize(2160, 2.f/3.f) == 1440);
    CHECK(engineRenderSize(1920, .58f) == 1112 && engineRenderSize(1080, .58f) == 628);
    CHECK(engineRenderSize(0, .5f) == 0 && engineRenderSize(1920, -1.f) == 0);
    CHECK(sameSizedResources(1280,720,1920,1080,1280,720,1920,1080));
    CHECK(!sameSizedResources(1280,720,1924,1080,1280,720,1920,1080));
    CHECK(subresPicture(1280,720,1280,720,1920,1080,2,false)==SubresPicture::renderPicture);
    CHECK(subresPicture(1920,1080,1280,720,1920,1080,1,true)==SubresPicture::outputPicture);
    CHECK(subresPicture(1920,1080,1280,720,1920,1080,1,false)==SubresPicture::unrelated);
    CHECK(subresPicture(1920,1080,1280,720,1920,1080,2,true)==SubresPicture::unrelated);
    CHECK(subresPicture(640,360,1280,720,1920,1080,1,true)==SubresPicture::unrelated);
    CHECK(subresPicture(1280,719,1280,720,1920,1080,1,true)==SubresPicture::unrelated);
    CHECK(subresPicture(1920,1080,1920,1080,1920,1080,1,true)==SubresPicture::unrelated);
    CHECK(subresPicture(1280,720,1280,720,1920,1080,0,false)==SubresPicture::unrelated);
    // Exact baseline preservation across mode changes and external edits.
    {
        SubresLease lease{};
        const SubresValues initial{0,1920,1080}, quality{1,1280,720}, perf{1,960,540};
        SubresValues restored{9,9,9};
        CHECK(!lease.apply(1,quality,quality)); // pre-existing value is not owned
        CHECK(!lease.restore(1,quality,restored));
        CHECK(lease.apply(1,initial,quality));
        CHECK(!lease.apply(1,quality,quality));
        CHECK(lease.apply(1,quality,perf));
        CHECK(lease.restore(1,perf,restored) && restored==initial);
        CHECK(!lease.restore(1,perf,restored)); // one-shot
        CHECK(lease.apply(1,initial,quality));
        CHECK(!lease.restore(2,quality,restored)); // different engine object
        CHECK(lease.apply(1,initial,quality));
        CHECK(!lease.restore(1,perf,restored)); // external edit
        CHECK(lease.apply(1,initial,quality));
        CHECK(lease.apply(1,perf,quality)); // new baseline after engine edit
        CHECK(lease.restore(1,quality,restored) && restored==perf);
        CHECK(lease.apply(1,initial,quality));
        CHECK(lease.apply(2,initial,perf));
        CHECK(lease.restore(2,perf,restored) && restored==initial);
        CHECK(!lease.apply(0,initial,quality));
    }
    const Viewport out{0,0,1920,1080,0,1};
    CHECK(fullOutputRaster(out,1920,1080,false,{}));
    CHECK(fullOutputRaster(out,1920,1080,true,{0,0,1920,1080}));
    CHECK(!fullOutputRaster(out,1920,1080,true,{0,0,1919,1080}));
    CHECK(!fullOutputRaster(out,1920,1080,true,{0,0,1920,1079}));
    CHECK(!fullOutputRaster({0.25f,0,1920,1080,0,1},1920,1080,false,{}));
    learning_requires_backend_and_streak();
    publication_clears_reset_and_counts();
    misses_reset_then_fall_back_then_relearn();
    terminal_conditions();
    resize_returns_to_learning();
    jitter_changes_every_armed_frame();
    non_present_decisions_keep_the_frame_offset();
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("direct_dlaa_core: all tests passed");
    return 0;
}
