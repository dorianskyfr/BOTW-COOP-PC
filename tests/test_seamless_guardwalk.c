// Walking Guardians (runtime/coop/seamless_guardwalk.h).
#include <stdio.h>
#include "coop/seamless_guardwalk.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
#define S 1000000000ull
int main(void) {
    CHECK(gw_moves("Enemy_Guardian_A") && gw_moves("Enemy_Guardian_C") && gw_moves("Enemy_Guardian_A_Moving"));
    CHECK(!gw_moves("Enemy_Guardian_A_Fixed_Moss") && !gw_moves("Enemy_Guardian_B") && !gw_moves("Enemy_Guardian_Mini_Baby"));
    CHECK(!gw_moves("Enemy_Bokoblin_Dark") && !gw_moves("Enemy_Guardian_"));
    CHECK(gw_aims_at_all("Enemy_Guardian_A") && !gw_aims_at_all("Enemy_Guardian_C") && !gw_aims_at_all("Enemy_Guardian_A_Fixed_Moss"));
    CHECK(gw_radius("Enemy_Guardian_A", 120) == GW_RADIUS && gw_radius("Enemy_Guardian_A", 700) == 700);
    CHECK(gw_radius("Enemy_Lynel_Dark", 120) == 120);
    CHECK(!gw_keeps(0, 0, 0, 10, 100 * S));
    CHECK(gw_keeps(95 * S, 0, 0, 10, 100 * S) && gw_keeps(0, 95 * S, 0, 99, 100 * S));
    CHECK(!gw_keeps(95 * S, 0, 0, 101, 100 * S) && !gw_keeps(89 * S, 90 * S, 0, 10, 100 * S));
    CHECK(gw_keeps(101 * S, 0, 0, 10, 100 * S));  // (stamped later in the same frame)
    CHECK(gw_keeps(0, 0, 95 * S, 10, 100 * S) && !gw_keeps(0, 0, 90 * S, 10, 100 * S));
    CHECK(gw_margin("Enemy_Guardian_A", 150, 140, 6) == GW_FAR_MARGIN);
    CHECK(gw_margin("Enemy_Guardian_A", 150, 20, 6) == 6 && gw_margin("Enemy_Keese", 150, 140, 6) == 6);
    printf("test_seamless_guardwalk: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
