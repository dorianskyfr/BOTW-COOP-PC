// The feet of Vah Naboris, one assault for everybody (runtime/coop_feet.h).
#include "coop_feet.h"
#include <stdio.h>

static int bad;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)

typedef struct { bool here[FEET_N]; int32_t life[FEET_N]; } Game;
static void hear(Game *g, const FeetWire *w) {
    for (int i = 0; i < FEET_N; i++) {
        int to = feet_lower(w, i, g->here[i], g->life[i]);
        if (to >= 0) g->life[i] = to;
    }
}
static bool tell(const Game *from, Game *to) {
    FeetWire w;
    if (!feet_pack(from->here, from->life, &w) || !feet_wire_ok(&w, sizeof w)) return false;
    hear(to, &w);
    return true;
}
static bool is(const Game *g, int a, int b, int c, int d) {
    return g->life[0] == a && g->life[1] == b && g->life[2] == c && g->life[3] == d;
}
int main(void) {
    // the state seen in the two games on 2026-12-27
    Game h = {{1, 1, 1, 1}, {2, 1, 2, 1}}, g = {{1, 1, 1, 1}, {1, 0, 0, 0}};
    CHECK(tell(&g, &h) && is(&h, 1, 0, 0, 0));
    CHECK(tell(&h, &g) && is(&g, 1, 0, 0, 0));  // told back: nothing moves
    h.life[0] = 0;                              // the host ends it: over for both
    CHECK(tell(&h, &g) && is(&g, 0, 0, 0, 0));
    // the battle started again at one player's: the feet come back as the other left them, never the other way round
    Game a = {{1, 1, 1, 1}, {2, 2, 2, 2}}, b = {{1, 1, 1, 1}, {2, 0, 1, 2}};
    CHECK(tell(&a, &b) && is(&b, 2, 0, 1, 2));
    CHECK(tell(&b, &a) && is(&a, 2, 0, 1, 2));
    // three players: the lowest of all, in any order
    Game t = {{1, 1, 1, 1}, {1, 2, 2, 2}};
    tell(&t, &a), tell(&t, &b), tell(&b, &t);
    CHECK(is(&a, 1, 0, 1, 2) && is(&b, 1, 0, 1, 2) && is(&t, 1, 0, 1, 2));
    // a foot not there yet, or a life that is no foot's: nothing told, nothing written
    Game n = {{1, 1, 0, 1}, {0, 0, 0, 0}}, odd = {{1, 1, 1, 1}, {2, 2, 77, 2}};
    CHECK(!tell(&n, &a) && !tell(&odd, &a) && is(&a, 1, 0, 1, 2));
    FeetWire w;
    Game z = {{1, 1, 1, 1}, {0, 0, 0, 0}};
    CHECK(feet_pack(z.here, z.life, &w));
    hear(&n, &w), hear(&odd, &w);
    CHECK(odd.life[2] == 77 && odd.life[0] == 0 && feet_lower(&w, 2, false, 2) == -1);
    // a foot just made reads 1 before the game gives it its life: not a hit
    uint64_t s = 1000000000ull;
    CHECK(!feet_settled(0, 9 * s, 2, 2) && !feet_settled(5 * s, 6 * s, 1, 2) && !feet_settled(5 * s, 6 * s, 2, 2));
    CHECK(!feet_settled(5 * s, 9 * s, 1, 2) && feet_settled(5 * s, 7 * s, 2, 2) && feet_settled(5 * s, 9 * s, 0, 0));
    // packets that are not ours
    CHECK(!feet_wire_ok(&w, 7));
    w.ver = 2; CHECK(!feet_wire_ok(&w, sizeof w));
    w.ver = FEET_VER, w.life[3] = 3; CHECK(!feet_wire_ok(&w, sizeof w));
    w.life[3] = -1; CHECK(!feet_wire_ok(&w, sizeof w));
    puts(bad ? "FAILED" : "ok");
    return bad;
}
