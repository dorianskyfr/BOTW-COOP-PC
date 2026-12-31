// A platform hanging from balloons: which things on it are left to each game, and until when.
#include "../runtime/coop_balloon.h"
#include <stdio.h>
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    // the platform of chest 3222760022, as the map and the game have it
    const float board[3] = {-1112.2f, 143.1f, 983.3f}, chest[3] = {-1109.7f, 143.4f, 984.8f};
    const float oct[3][3] = {{-1106.3f, 144.7f, 986.0f}, {-1114.1f, 144.7f, 976.6f}, {-1113.4f, 144.8f, 990.8f}};
    for (int i = 0; i < 3; i++) CHECK(bal_holds(oct[i], board));
    const float next[3] = {-1144.8f, 143.9f, 1044.2f}, low[3] = {-1112.0f, 114.9f, 990.3f};
    CHECK(!bal_holds(oct[0], next) && !bal_holds(oct[0], low));  // the next platform; one that lies in the water
    const float lake[3] = {-1112.0f, 114.4f, 983.0f};
    CHECK(bal_on(board, chest) && !bal_on(board, lake) && !bal_on(next, chest));
    CHECK(bal_board_name("Obj_BoardWood_Triangle_01") && bal_board_name("Obj_BoardWood_Square_01") && !bal_board_name("TBox_Field_Wood"));
    const uint64_t t = 1000000000000ull, s = 1000000000ull;
    // the platform while it hangs: ours whatever they say; its chest too, unless they have taken it away
    CHECK(bal_own(true, true, 0, -1, t) && bal_own(true, true, t, 120, t));
    CHECK(bal_own(false, true, 0, -1, t) && bal_own(false, true, t, 0.5f, t) && !bal_own(false, true, t, 12, t));
    // the last balloon burst: both fall by themselves, then they are shared again
    CHECK(bal_own(true, false, t, -1, t + 3 * s) && bal_own(false, false, t, -1, t + 3 * s) && !bal_own(true, false, t, -1, t + 7 * s));
    CHECK(!bal_own(true, false, 0, -1, t) && !bal_own(false, false, 0, -1, t));  // a board that never hung
    if (!bad) puts("PASS test_seamless_balloon");
    return bad;
}
