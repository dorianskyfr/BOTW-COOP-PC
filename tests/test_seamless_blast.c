// Barrels gone in a chain of blasts are breaks, a camp unloaded is not (runtime/coop/seamless_blast.h).
#include <stdio.h>
#include "coop/seamless_blast.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    static SbList l;
    uint64_t s = 1000000000ull;
    float a[3] = {-678.2f, 171.1f, 1794.3f}, b[3] = {-680, 171, 1797}, pot[3] = {-676, 171, 1795}, far_[3] = {-640, 171, 1794};
    CHECK(!sb_blown(&l, "BarrelBomb", b, 0, 100 * s));  // (a camp left behind)
    CHECK(!sb_blown(&l, "Pot", pot, 0, 100 * s));
    CHECK(sb_blown(&l, "BarrelBomb", b, 99 * s, 100 * s));  // (thrown up a second ago)
    CHECK(!sb_blown(&l, "Barrel", b, 99 * s, 100 * s));     // (rolled, then left behind)
    CHECK(!sb_blown(&l, "BarrelBomb", b, 50 * s, 100 * s));
    sb_note(&l, a, 100 * s);
    CHECK(sb_blown(&l, "BarrelBomb", b, 0, 101 * s) && sb_blown(&l, "Pot", pot, 0, 101 * s));
    CHECK(!sb_blown(&l, "BarrelBomb", far_, 0, 101 * s) && !sb_blown(&l, "Pot", pot, 0, 104 * s));
    for (int i = 0; i < 40; i++) sb_note(&l, far_, 101 * s);
    CHECK(sb_blown(&l, "Pot", far_, 0, 102 * s));
    printf("test_seamless_blast: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
