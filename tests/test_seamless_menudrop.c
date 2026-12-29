// A spear held while the menu opens is not a dropped one (runtime/coop/seamless_menudrop.h).
#include <stdio.h>
#include "coop/seamless_menudrop.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    static const float seen[5] = {0.69f, 0.73f, 0.66f, 0.72f, 0.63f};  // (the five of the game of 2026-12-28)
    for (int i = 0; i < 5; i++) {
        CHECK(!ss_menu_dropped(true, true, seen[i], 0.6f));
        CHECK(ss_menu_dropped(true, false, seen[i], 0.6f));  // (what it was)
    }
    CHECK(ss_menu_dropped(true, true, 1.5f, 0.6f));    // (an equipped sword dropped from the menu)
    CHECK(ss_menu_dropped(false, true, 1.6f, 0.45f));  // (a new actor in front of Link)
    CHECK(!ss_menu_dropped(false, true, 0.4f, 0.45f));
    printf("test_seamless_menudrop: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
