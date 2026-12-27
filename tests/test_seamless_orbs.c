// Vah Ruta's four orbs shared in the assault (runtime/coop_orbs.h).
#include "coop_orbs.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))

typedef struct { int flag[ORBS_N]; bool battle; int won_t; uint8_t owed; } G;
static unsigned rnd = 3;
static unsigned next(void) { return rnd = rnd * 1103515245u + 12345u, rnd >> 16; }
static bool all(const G *g) { return g->flag[0] && g->flag[1] && g->flag[2] && g->flag[3]; }

int main(void) {
    OrbsWire w;
    CHECK(orbs_pack((int[4]){0, 0, 0, 0}, &w) && !w.broken && w.battle && orbs_wire_ok(&w, sizeof w));
    CHECK(!orbs_pack((int[4]){1, 0, -1, 0}, &w));
    CHECK(orbs_pack((int[4]){1, 0, 0, 1}, &w) && w.broken == 9 && orbs_wire_ok(&w, sizeof w) && !orbs_wire_ok(&w, 4));
    CHECK(orbs_missing(9, 0) == 9 && orbs_missing(9, 1) == 8 && !orbs_missing(9, 15) && !orbs_missing(0, 0));
    CHECK(orbs_done(9, 0, 1) && !orbs_done(9, 0, 0) && !orbs_done(9, 1, 1) && !orbs_done(9, 3, -1));
    CHECK(orbs_index(3357662476u) == 0 && orbs_index(3906609571u) == 3 && orbs_index(0) == -1 && orbs_index(7) == -1);
    w.battle = 0;
    CHECK(!orbs_wire_ok(&w, sizeof w));  // (left, not won: says nothing of the orbs)
    w.broken = ORBS_ALL;
    CHECK(orbs_wire_ok(&w, sizeof w));
    w.broken = 16, w.battle = 1;
    CHECK(!orbs_wire_ok(&w, sizeof w));
    w.broken = 1, w.ver = 9;
    CHECK(!orbs_wire_ok(&w, sizeof w));
    uint64_t at[8] = {0};
    CHECK(!orbs_fighting(at, 100));
    at[3] = 1000000000ull;
    CHECK(orbs_fighting(at, 3000000000ull) && !orbs_fighting(at, 6000000000ull));
    w = (OrbsWire){ORBS_VER, 1, 1, {0}};
    CHECK(!orbs_hears(&w, 0, 9000000000ull) && !orbs_hears(&w, 8000000000ull, 9000000000ull) && orbs_hears(&w, 6000000000ull, 9000000000ull));
    w = (OrbsWire){ORBS_VER, ORBS_ALL, 0, {0}};  // (the last word is not for an assault begun just after)
    CHECK(!orbs_hears(&w, 6000000000ull, 9000000000ull) && orbs_hears(&w, 1000000000ull, 12000000000ull));
    // 2 to 8 players, one event in three lost, one who falls and starts again, scenes that hold a game back: few hits are
    // enough, and nobody stays with an orb the others have put out. A game that has its four leaves the battle.
    for (int n = 2; n <= 8; n++)
        for (int k = 0; k < 300; k++) {
            G g[8] = {0};
            for (int p = 0; p < n; p++) g[p].battle = true;
            int hits = 0;
            for (int t = 0; t < 600; t++) {
                int p = next() % n, i = next() % ORBS_N;
                if (t % 9 == 0 && t < 400 && g[p].battle && !g[p].flag[i]) g[p].flag[i] = 1, hits++;
                if (t == 20 && g[0].battle) g[0] = (G){0};
                if (t == 30 && !g[0].won_t) g[0].battle = true;
                for (int q = 0; q < n; q++) {
                    bool scene = (t + q * 7 + k) % 40 < 6;
                    if (g[q].battle && g[q].owed && !scene) {
                        for (int o = 0; o < ORBS_N; o++) {  // (its AI is asked in its own time)
                            if ((g[q].owed >> o & 1) && next() % 2) g[q].flag[o] = 1;
                            if (orbs_done(g[q].owed, o, g[q].flag[o])) g[q].owed &= (uint8_t)~(1u << o);
                        }
                    }
                    if (g[q].battle && all(&g[q])) g[q].battle = false, g[q].won_t = t + 1;
                    if (g[q].battle) CHECK(orbs_pack(g[q].flag, &w));
                    else if (g[q].won_t && t < g[q].won_t + 10) w = (OrbsWire){ORBS_VER, ORBS_ALL, 0, {0}};
                    else continue;
                    CHECK(orbs_wire_ok(&w, sizeof w));
                    for (int r = 0; r < n; r++)
                        if (r != q && next() % 3 && g[r].battle) g[r].owed |= w.broken;
                }
            }
            for (int p = 0; p < n; p++) CHECK(all(&g[p]));
            CHECK(hits <= 2 * ORBS_N + 2);
        }
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
