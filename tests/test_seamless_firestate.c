// The session's fires (runtime/coop/seamless_firestate.h).
#include <stdio.h>
#include "coop/seamless_firestate.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    static FkList l;
    float p[3] = {1, 2, 3};
    uint64_t s = 1000000000ull;
    CHECK(!fk_find(&l, 5, 1, s));
    fk_note(&l, 5, 1, p, true, false, s);
    CHECK(fk_find(&l, 5, 1, 2 * s) && fk_find(&l, 5, 1, 2 * s)->on);
    CHECK(!fk_find(&l, 5, 2, 2 * s));  // (another map)
    fk_note(&l, 5, 1, p, false, true, 3 * s);
    CHECK(l.n == 1 && !fk_find(&l, 5, 1, 3 * s)->on && !fk_find(&l, 5, 1, 3 * s)->blue);
    CHECK(!fk_find(&l, 5, 1, 3 * s + FK_KEEP_NS));
    fk_note(&l, 0, 1, p, true, false, s);
    CHECK(l.n == 1);
    for (uint32_t i = 10; i < 200; i++) fk_note(&l, i, 1, p, true, false, (10 + i) * s);
    CHECK(l.n == FK_MAX && !fk_find(&l, 5, 1, 210 * s) && fk_find(&l, 199, 1, 210 * s) && !fk_find(&l, 20, 1, 210 * s));
    // two players meet again with two stories: the newer one holds, for both
    uint64_t now = 1000 * s, lit = 700 * s, out = 990 * s;
    CHECK(fk_newer(lit, fk_age(out, now), now) && !fk_newer(out, fk_age(lit, now), now));
    CHECK(fk_newer(out, 0, now) && fk_age(now, now) == 1 && fk_age(0, 90000 * s) == 65535 && !fk_newer(out, fk_age(out, now), now));
    float me[3] = {3, 2, 5}, far[3] = {9, 2, 3};
    CHECK(fk_ours_early(p, me, 6 * s) && !fk_ours_early(p, me, 3 * s) && !fk_ours_early(p, far, 6 * s));
    // out for one look only: the game making it anew; out twice: put out; a lantern lit in the save: never out
    CHECK(fk_out(false, false, 0) == FK_LOOK_AGAIN && fk_out(true, false, 0) == FK_OUT);
    CHECK(fk_out(false, true, 0) == FK_RELIGHT && fk_out(true, true, 3) == FK_RELIGHT && fk_out(true, true, FK_RELIGHTS) != FK_OUT);
    // a lantern dark in the save that burns blue: a player here lit it; its flag lit: the game did
    CHECK(fk_ours_lantern(true, true, true) && !fk_ours_lantern(false, true, true) && !fk_ours_lantern(true, false, false) && !fk_ours_lantern(true, true, false));
    printf("test_seamless_firestate: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
