// Expert mode: one reserve of life per enemy for all players (runtime/coop_pool.h).
#include "coop_pool.h"
#include <stdio.h>
#include <string.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))
#define S 1000000000ull

typedef struct { PoolSide s; int32_t pool, life; } G;
static void hit(G *g, int d) {  // (the game: the reserve first, then the life)
    int a = d < g->pool ? d : g->pool;
    g->pool -= a, g->life -= d - a;
}
static void talk(G *g, int n, int runner, uint64_t now) {
    for (int i = 0; i < n; i++) {
        PoolItem it = {7, 0, 0, 0};
        if (g[i].s.owed) it.kind = POOL_TAKEN, it.amount = (uint16_t)g[i].s.owed, g[i].s.owed = 0;
        else if (i == runner && pool_tell(&g[i].s, true, now))
            it.kind = POOL_VALUE, it.amount = (uint16_t)g[i].s.last, g[i].s.told = g[i].s.last, g[i].s.told_ns = now;
        else continue;
        for (int k = 0; k < n; k++) if (k != i) pool_hear(&g[k].s, &it, k == runner, now);
    }
}
static void frame(G *g, int n, int runner, uint64_t now) {
    for (int i = 0; i < n; i++) pool_step(&g[i].s, &g[i].pool, 30, i == runner, true, now);
    talk(g, n, runner, now);
}

int main(void) {
    G g[3];
    memset(g, 0, sizeof g);
    for (int i = 0; i < 3; i++) g[i].life = 40, g[i].pool = 0;
    uint64_t t = 10 * S;
    frame(g, 3, 0, t);
    // it fills where it runs; the copies' own games fill at another speed: the runner's counts
    g[0].pool = 12, g[1].pool = 30, g[2].pool = 3;
    frame(g, 3, 0, t += S), frame(g, 3, 0, t += S / 10);
    CHECK(g[0].pool == 12 && g[1].pool == 12 && g[2].pool == 12);
    // a player who follows takes 5 off it: off everybody's
    hit(&g[1], 5);
    frame(g, 3, 0, t += S / 10), frame(g, 3, 0, t += S / 10), frame(g, 3, 0, t += S / 10);
    CHECK(g[0].pool == 7 && g[1].pool == 7 && g[2].pool == 7);
    // both at once: both count
    hit(&g[1], 2), hit(&g[2], 3);
    frame(g, 3, 0, t += S / 10), frame(g, 3, 0, t += S / 10);
    CHECK(g[0].pool == 2);
    frame(g, 3, 0, t += 2 * S);
    CHECK(g[1].pool == 2 && g[2].pool == 2);
    // never below 0, and the life is not touched
    hit(&g[1], 2), hit(&g[2], 2);
    frame(g, 3, 0, t += S / 10), frame(g, 3, 0, t += S / 10);
    CHECK(g[0].pool == 0 && g[0].life == 40);
    // the runner's own hits are shown to the others, not told as taken
    g[0].pool = 20;
    frame(g, 3, 0, t += 2 * S), frame(g, 3, 0, t += S / 10);
    hit(&g[0], 8);
    frame(g, 3, 0, t += S / 10), frame(g, 3, 0, t += S / 10);
    CHECK(g[0].pool == 12 && g[1].pool == 12 && !g[0].s.owed);
    // another player runs it now
    frame(g, 3, 2, t += S / 10);
    hit(&g[0], 4);
    frame(g, 3, 2, t += S / 10), frame(g, 3, 2, t += S / 10);
    CHECK(g[2].pool == 8);
    frame(g, 3, 2, t += 2 * S), frame(g, 3, 2, t += S / 10);
    CHECK(g[0].pool == 8 && g[1].pool == 8);

    // a new actor: its first value is no hit; no news for long: the copy's own game fills it
    PoolSide s = {0};
    int32_t p = 9;
    s.last = 20;
    CHECK(!pool_step(&s, &p, 30, false, true, t) && !s.owed);
    s.rx = 4, s.rx_ns = t;
    CHECK(pool_step(&s, &p, 30, false, true, t + S) == POOL_WRITE && p == 4);
    p = 7;
    CHECK(!pool_step(&s, &p, 30, false, true, t + 13 * S) && p == 7);
    s.rx = 50, s.rx_ns = t + 13 * S;
    CHECK(pool_step(&s, &p, 30, false, true, t + 14 * S) == POOL_WRITE && p == 30);  // (never above what it holds here)
    s.take = 5;
    CHECK(pool_step(&s, &p, 30, true, true, t + 15 * S) == (POOL_WRITE | POOL_WAIT) && p == 25 && !s.take);
    // a burn on a copy: the runner's game counts it
    s = (PoolSide){0}, p = 20;
    pool_step(&s, &p, 30, false, false, t);
    p = 15;
    CHECK(pool_step(&s, &p, 30, false, false, t) == POOL_WRITE && p == 20 && !s.owed);
    // told: when it changes, then again only while the enemy is wounded
    s.last = s.told = 25, s.told_ns = t;
    CHECK(!pool_tell(&s, true, t + S / 2) && pool_tell(&s, true, t + 6 * S));
    s.last = s.told = 0;
    CHECK(!pool_tell(&s, false, t + 6 * S) && pool_tell(&s, true, t + 6 * S));

    PoolWire w = {.ver = POOL_WIRE_VER, .n = 2, .item = {{1, 5, POOL_VALUE, 0}, {2, 6, POOL_TAKEN, 0}}};
    CHECK(sizeof w <= 116 && pool_wire_ok(&w, POOL_WIRE_LEN(2)) && !pool_wire_ok(&w, POOL_WIRE_LEN(1)) && !pool_wire_ok(&w, 3));
    w.item[1].kind = 3;
    CHECK(!pool_wire_ok(&w, POOL_WIRE_LEN(2)));
    w.item[1].kind = POOL_TAKEN, w.ver = 2;
    CHECK(!pool_wire_ok(&w, POOL_WIRE_LEN(2)));
    if (!bad) printf("pool: all OK\n");
    return bad != 0;
}
