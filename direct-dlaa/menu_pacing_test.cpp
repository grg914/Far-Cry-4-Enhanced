#include "menu_pacing.hpp"
#include <cstdio>
int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } };
    fc4pace::MenuCap cap;
    // Gameplay: 4K frames of 6..16 ms are never delayed.
    for (int i = 0; i < 1000; ++i) check(cap.wait(6.0 + (i % 10)) == 0.0, "gameplay untouched");
    check(!cap.capped(), "gameplay not capped");
    // Menu at 0.9 ms: 59 frames free, then capped to 240 fps.
    for (unsigned i = 1; i < fc4pace::MenuCap::kEnterFrames; ++i) check(cap.wait(0.9) == 0.0, "menu warm-up free");
    const double w = cap.wait(0.9);
    check(cap.capped() && w > 3.2 && w < 3.3, "menu capped to 240 fps");
    check(cap.entries() == 1, "one entry");
    // One real frame (back to play) leaves at once.
    check(cap.wait(7.0) == 0.0 && !cap.capped(), "leave at once");
    // A single fast frame in play does not cap.
    check(cap.wait(1.0) == 0.0 && cap.wait(8.0) == 0.0, "isolated fast frame");
    check(cap.wait(-1.0) == 0.0, "clock glitch ignored");
    if (failures) return 1;
    std::printf("menu_pacing ok\n");
    return 0;
}
