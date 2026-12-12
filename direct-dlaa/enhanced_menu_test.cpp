// Far Cry Enhanced rows: entry indexes and value clamping.
#include "enhanced_menu.hpp"
#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } }
}

int main() {
    using namespace fc4menu::detail;
    int row = -1;
    check(ourRow(0x7E01, &row) && row == 0, "first row");
    check(ourRow(0x7E04, &row) && row == 3, "counter row");
    check(ourRow(0x7E05, &row) && row == 4, "last row");
    check(!ourRow(0x7E00, &row) && !ourRow(0x7E06, &row) && !ourRow(0x48, &row), "game rows");
    fc4menu::Settings s{};
    s = withValue(s, 0, 3); check(s.mode == 3, "mode");
    s = withValue(s, 0, 6); check(s.mode == 3, "mode range");
    { const auto off = fc4menu::detail::withValue(s, 0, 5); check(off.mode == 5, "mode off"); }
    s = withValue(s, 1, 3); check(s.preset == 3, "preset");
    s = withValue(s, 2, 2); check(s.reflex == 2, "reflex");
    s = withValue(s, 2, 3); check(s.reflex == 2, "reflex range");
    s = withValue(s, 3, 2); check(s.counter == 2, "counter");
    s = withValue(s, 4, 1); check(s.af == 1 && s.mode == 3 && s.preset == 3 && s.reflex == 2 && s.counter == 2, "af16");
    s = withValue(s, 4, 2); check(s.af == 1, "af16 range");
    s = withValue(s, 5, 1); check(s.af == 1 && s.mode == 3 && s.preset == 3 && s.reflex == 2 && s.counter == 2, "unknown row");
    s = withValue(s, 1, -1); check(s.preset == 3, "negative");
    std::printf(failures ? "enhanced_menu_test failed\n" : "enhanced_menu_test passed\n");
    return failures ? 1 : 0;
}
