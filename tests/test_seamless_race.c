// Who keeps a thing two players took at the same moment (runtime/coop/seamless_race.h): exactly one of them.
#include <stdio.h>
#include "coop/seamless_race.h"
#include <string.h>
#define S 1000000000ull
// One fruit picked up by `n` players at once, each hearing of every other twice: how many are left.
static int left_told(int n, const int *ids, int early) {
    int have = 0;
    for (int i = 0; i < n; i++) {
        struct SsTakes s = {0};
        const char *name = "";
        int mine = 1, other;
        for (int j = 0; j < early; j++)  // (told by these before we know we took it)
            if (j % n != i) ss_take_theirs(&s, 77, 100 * S, ids[i], ids[j % n], ids[i] == 0, &name);
        ss_take_note(&s, 77, "Item_Fruit_A", 100 * S);
        if (ss_take_claimed(&s, 77, 100 * S, &other) && ss_take_theirs(&s, 77, 100 * S, ids[i], other, ids[i] == 0, &name) == SS_TAKE_GIVE) mine--;
        if (!ss_take_known(&s, 77, 101 * S) || ss_take_known(&s, 78, 101 * S)) return -1;
        for (int j = early; j < 2 * n; j++)
            if (j % n != i && ss_take_theirs(&s, 77, 101 * S, ids[i], ids[j % n], ids[i] == 0, &name) == SS_TAKE_GIVE)
                mine -= !strcmp(name, "Item_Fruit_A") ? 1 : 100;
        if (mine < 0) return -1;
        have += mine;
    }
    return have;
}
static int left(int n, const int *ids) {  // (whatever was heard before our own pick-up was known: the same)
    int one = left_told(n, ids, 0);
    for (int e = 1; e <= 2 * n; e++)
        if (left_told(n, ids, e) != one) return -1;
    return one;
}
static int takes(void) {
    int bad = 0;
    bad += left(2, (int[]){0, 1}) != 1;
    bad += left(3, (int[]){2, 0, 1}) != 1;
    bad += left(3, (int[]){3, 1, 2}) != 1;  // (guests only)
    bad += left(8, (int[]){7, 6, 5, 4, 3, 2, 1, 0}) != 1;
    struct SsTakes s = {0};
    const char *name = "";
    bad += ss_take_theirs(&s, 77, 1 * S, 1, 0, false, &name) != SS_TAKE_THEIRS;    // (not ours: theirs)
    bad += ss_take_theirs(&s, 0, 1 * S, 1, 0, false, &name) != SS_TAKE_THEIRS;
    ss_take_note(&s, 77, "Item_Fruit_A", 100 * S);
    bad += ss_take_theirs(&s, 77, 111 * S, 1, 0, false, &name) != SS_TAKE_THEIRS;  // (long ago: it grew again)
    for (uint32_t h = 1; h <= SS_TAKES + 1; h++) ss_take_note(&s, h, "x", (200 + h) * S / 10);
    bad += ss_take_theirs(&s, SS_TAKES + 1, (201 + SS_TAKES) * S / 10, 1, 0, false, &name) != SS_TAKE_GIVE;
    return bad;
}
// Two games with one pouch, each looking at its own changes every few steps and told of the other's a little later: whatever
// each took or used meanwhile, both end with the same count.
static int pouches(void) {
    int bad = 0;
    for (unsigned seed = 1; seed <= 500; seed++) {
        unsigned rnd = seed;
        int32_t has[2] = {20, 20}, base[2] = {20, 20}, on_way[2][64] = {0}, sum = 20;
        for (int t = 0; t < 64; t++)
            for (int p = 0; p < 2; p++) {
                rnd = rnd * 1103515245u + 12345u;
                if (t < 40 && (rnd >> 16) % 3 == 0) {
                    int32_t d = (rnd >> 20) % 2 ? 1 : has[p] > 0 ? -1 : 0;
                    if (sum + d >= 4) has[p] += d, sum += d;
                }
                int32_t d = on_way[p][t], had = has[p];
                if (d) has[p] += d, base[p] = ss_base_moved(base[p], had, has[p]);
                if (t % 3 == p && t + 4 < 64) on_way[!p][t + 4] += has[p] - base[p], base[p] = has[p];
            }
        bad += has[0] != sum || has[1] != sum;
    }
    return bad + (ss_base_moved(3, 4, 5) != 4) + (ss_base_moved(0, 0, 0) != 0) + (ss_base_moved(1, 3, 1) != 0) + (ss_base_moved(2, -1, 5) != 5);
}
// `n` players share a count of 100; each uses up `use` and one finds 5, heard of in a different order by each. The counts
// left are the same, and nobody has less than without the rule.
static int shorts(int n, int use) {
    struct SsShorts q[3] = {0};
    int32_t have[3], cut[3];
    char name[64];
    int bad = 0;
    for (int i = 0; i < n; i++) {
        have[i] = 100 - use + (i == 0 ? 5 : 0);  // (own use, and the find of the first)
        ss_short_move(&q[i], "Item_Fruit_A", 100, 0, 1 * S);
        for (int j = 0; j < n; j++)
            for (int k = 0; j != i && k < 2; k++) {
                int32_t d = k ? (j ? 0 : 5) : -use;
                ss_short_move(&q[i], "Item_Fruit_A", have[i], d, 2 * S);
                have[i] = have[i] + d > 0 ? have[i] + d : 0;
            }
        cut[i] = have[i];
    }
    for (int i = 0; i < n; i++) {
        if (ss_short_due(&q[i], 2 * S + SS_SHORT_NS - 1, name)) bad++;  // (not before it is quiet)
        if (!ss_short_due(&q[i], 2 * S + SS_SHORT_NS, name)) continue;
        if (strcmp(name, "Item_Fruit_A") || ss_short_due(&q[i], 9 * S, name)) bad++;
        for (int j = 0; j < n; j++)
            if (have[j] < cut[i]) have[j] = cut[i];
    }
    for (int i = 0; i < n; i++) bad += have[i] != have[0] || have[i] < cut[i];
    if (use == 80 && n == 2 && cut[0] == cut[1]) bad++;  // (the case the rule is for)
    if (use == 10 && cut[0] != 105 - 10 * n) bad++;      // (enough for all: nothing to tell)
    return bad;
}
int main(void) {
    int bad = 0;
    for (int a = 0; a < 8; a++)
        for (int b = 0; b < 8; b++)
            if (a != b && ss_race_keep(a, b, a == 0) + ss_race_keep(b, a, b == 0) != 1) bad++;
    for (int a = 0; a < 8; a++)  // (three at once: each hears of the two others, and gives back as soon as one of them has it)
        for (int b = 0; b < a; b++)
            for (int c = 0; c < b; c++)
                if ((ss_race_keep(a, b, !a) && ss_race_keep(a, c, !a)) + (ss_race_keep(b, a, !b) && ss_race_keep(b, c, !b)) +
                        (ss_race_keep(c, a, !c) && ss_race_keep(c, b, !c)) != 1) bad++;
    if (!ss_race_keep(0, 1, true) || ss_race_keep(1, 0, false)) bad++;            // (two players: the host, as before)
    if (!ss_race_keep(-1, -1, true) || ss_race_keep(3, -1, false)) bad++;         // (number unknown: the host)
    bad += takes();
    int o[3] = {2, 0, 1}, first = -1;  // (told by three before we know we took it too: compared with the one who keeps it)
    for (int i = 0; i < 3; i++) first = ss_race_first(first, o[i]);
    bad += first != 0 || ss_race_first(3, -1) != 3 || ss_race_keep(1, first, false);
    bad += pouches();
    {   // (a rise explains a thing still there at once, or as long as its window stays open)
        uint64_t open = 0;
        bad += ss_rise_end(0, 5 * S) != 0 || ss_rise_end(10 * S, 0) != 10 * S + SS_RISE_NS;
        ss_rise_look(10 * S, &open, true, 14 * S);  // (a window opened much later: not its own)
        bad += open != 0;
        for (uint64_t t = 101; t <= 180; t += 2) ss_rise_look(10 * S, &open, true, t * S / 10);
        ss_rise_look(10 * S, &open, false, 18 * S);
        bad += open != 179 * S / 10 || ss_rise_end(10 * S, open) != 179 * S / 10 + SS_RISE_NS;
    }
    bad += shorts(2, 80) + shorts(3, 80) + shorts(2, 10) + shorts(3, 10);
    {
        struct SsShorts q = {0};
        char name[64];
        ss_short_move(&q, "a", 5, -5, S), ss_short_move(&q, "a", -1, -5, S);  // (just enough; unknown)
        bad += ss_short_due(&q, 99 * S, name);
    }
    bad += ss_since(5, 6) != 0 || ss_since(6, 5) != 1;
    bad += ss_dying(true, false, false, 12) || ss_dying(true, true, true, 12);  // (alive; back from a death)
    bad += !ss_dying(true, true, false, 12) || !ss_dying(false, false, false, 0) || !ss_dying(true, false, false, 0);
    // a game started again numbers its things past those of the last ten minutes (5000 dropped before), never twice alike
    bad += ss_drop_first(1000) == ss_drop_first(1001) || ss_drop_first(1767000000 + 330) - ss_drop_first(1767000000) <= 5000;
    bad += ss_drop_first(~0ull) > 0x03ffffffu;
    // told late: the same thing by its number, for ten minutes; what could not be told is told again
    bad += !ss_picked_same(7, 7, S, 200 * S) || ss_picked_same(7, 7, S, 700 * S) || ss_picked_same(0, 0, S, S) || ss_picked_same(7, 8, S, S);
    {
        struct SsUnsent q = {0};
        for (uint32_t i = 1; i <= SS_UNSENT + 1; i++) ss_unsent_add(&q, i, 0, i * S);
        ss_unsent_add(&q, 5, 1, S);
        bad += q.n != SS_UNSENT || q.g[0].id != SS_UNSENT + 1 || q.g[4].reason != 1;
        ss_unsent_old(&q, SS_LATE_NS + 11 * S);
        bad += q.n != SS_UNSENT - 9;  // (2..10 are too old; 1 had given its place)
    }
    printf("test_seamless_race: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
