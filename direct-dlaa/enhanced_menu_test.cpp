// Payload filter of the Far Cry Enhanced rows (SetOptions "index;value,..."):
// our entries leave the game's payload, the game's entries keep their order.
#include "enhanced_menu.hpp"
#include <cstdio>
#include <cwchar>

namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } }
}

int main() {
    using namespace fc4menu::detail;
    wchar_t kept[256]; int v[kRows];
    check(filterPayload(L"34;1,35;0,72;2", kept, 256, v) == 0 && !std::wcscmp(kept, L"34;1,35;0,72;2") && v[0] == -1, "game only");
    check(filterPayload(L"34;1,32257;3,35;0,32258;2,32259;1,32260;3", kept, 256, v) == 4 && !std::wcscmp(kept, L"34;1,35;0") &&
        v[0] == 3 && v[1] == 2 && v[2] == 1 && v[3] == 3, "mixed");
    check(filterPayload(L"32257;4", kept, 256, v) == 1 && kept[0] == 0 && v[0] == 4, "ours only");
    check(filterPayload(L"32261;1,32256;1", kept, 256, v) == 0 && !std::wcscmp(kept, L"32261;1,32256;1"), "neighbours are the game's");
    check(filterPayload(L"", kept, 256, v) == 0 && kept[0] == 0, "empty");
    check(filterPayload(L"34;1,35;0", kept, 4, v) == -1, "too long");
    int row = -1;
    check(ourIndex(L"32259", &row) && row == 2, "index");
    check(!ourIndex(L"abc", &row) && !ourIndex(nullptr, &row) && !ourIndex(L"72", &row), "not ours");
    std::printf(failures ? "enhanced_menu_test failed\n" : "enhanced_menu_test passed\n");
    return failures ? 1 : 0;
}
