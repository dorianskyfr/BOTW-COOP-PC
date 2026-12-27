// Quest puzzles whose pieces are placed by several players (runtime/coop_pieces.h).
#include "coop_pieces.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))

// Up to 8 games: a piece placed in one arrives in the others after `lag`; a game checks the set when one is placed in it.
typedef struct { bool on[PIECE_MAX], done; uint64_t since; } G;
static G g[8], *cur;
static const PieceSet *set;
static int get(const char *f) {
    if (set->done && !strcmp(f, set->done)) return cur->done;
    for (int i = 0; i < PIECE_MAX && set->piece[i]; i++)
        if (!strcmp(f, set->piece[i])) return cur->on[i];
    return -1;
}
static unsigned rnd = 7;
static unsigned next(void) { return rnd = rnd * 1103515245u + 12345u, rnd >> 16; }
// -> how many games end without the shrine
static int play(int s, int players, int lag, int spread, bool shared, bool caught_up) {
    int n = 0, at[PIECE_MAX], who[PIECE_MAX], closed = 1 << 30, off = 0;
    set = &piece_sets[s];
    memset(g, 0, sizeof g);
    while (n < PIECE_MAX && set->piece[n]) at[n] = next() % spread, who[n] = next() % players, n++;
    for (int t = 0; t < spread + lag + 200; t++) {
        for (int i = 0; i < n; i++) {
            if (t == at[i]) {
                g[who[i]].on[i] = true;
                bool all = true;
                for (int k = 0; k < n; k++) all &= g[who[i]].on[k];
                if (all) g[who[i]].done = true, closed = t < closed ? t : closed;
            }
            if (shared && t == at[i] + lag)
                for (int p = 0; p < players; p++) g[p].on[i] = true;
        }
        for (int p = 0; p < players; p++) {
            cur = &g[p];
            if (caught_up && piece_overdue(set, get, t % 50 > 1 || t > spread + lag, (t + 1) * 1000000000ull, &g[p].since))
                g[p].done = true, closed = t < closed ? t : closed;
            if (t >= closed + lag) g[p].done = true;  // (the end itself was always shared)
        }
    }
    for (int p = 0; p < players; p++) off += !g[p].done;
    return off;
}
int main(void) {
    CHECK(piece_name("giant_ball1") && piece_name("KnightDoll_SetG") && piece_name("ZoraRelief_Check_10"));
    CHECK(!piece_name("giant_ball") && !piece_name("giant_dungeon") && !piece_name("giant_ball_killA") && !piece_name(""));
    CHECK(!piece_name("NakedIsland_SetBall_1"));  // Eventide: its trial starts again for each player
    int left = 0, alone = 0, race = 0;
    for (int s = 0; s < PIECE_SETS; s++) {
        for (int i = 0; i < PIECE_MAX && piece_sets[s].piece[i]; i++) CHECK(strlen(piece_sets[s].piece[i]) < 40);
        if (!piece_sets[s].done) continue;
        for (int players = 2; players <= 8; players++)
            for (int k = 0; k < 100; k++) {
                left += play(s, players, 1 + k % 5, k % 2 ? 6 : 300, true, true);
                alone += play(s, players, 1 + k % 5, 300, false, false);
                race += play(s, players, 1 + k % 5, 6, true, false);
            }
    }
    CHECK(!left);
    CHECK(alone);  // (before: pieces not shared)
    CHECK(race);   // (shared, but two last ones at the same moment)
    set = &piece_sets[0], cur = g, memset(g, 0, sizeof g);
    uint64_t since = 0, sec = 1000000000ull;
    g[0].on[0] = g[0].on[1] = true;
    CHECK(!piece_overdue(set, get, true, 5 * sec, &since) && !since);
    g[0].on[2] = true;
    CHECK(!piece_overdue(set, get, true, 5 * sec, &since) && since);
    CHECK(!piece_overdue(set, get, true, 64 * sec, &since) && piece_overdue(set, get, true, 65 * sec, &since));
    CHECK(!piece_overdue(set, get, false, 66 * sec, &since) && !since);  // the game's scene: from the start again
    CHECK(!piece_overdue(set, get, true, 67 * sec, &since) && !piece_overdue(set, get, true, 126 * sec, &since));
    g[0].done = true;
    CHECK(!piece_overdue(set, get, true, 200 * sec, &since) && !since);
    set = &piece_sets[PIECE_SETS - 1], since = 0;
    memset(g[0].on, 1, sizeof g[0].on), g[0].done = false;
    CHECK(!set->done && !piece_overdue(set, get, true, 1, &since) && !piece_overdue(set, get, true, 900 * sec, &since));
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
