// Portable tests for the direct DLAA decision logic.
#include "direct_dlaa_core.hpp"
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

int main() {
    halton_sequence();
    viewport_policy();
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
