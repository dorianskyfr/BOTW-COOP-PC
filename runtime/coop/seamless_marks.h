// BOTW Seamless Coop (MARKSYNC): the map markers the players share, kept for the session. Plain C, no game:
// tests/test_seamless_marks.c.
//
// Before: a marker was told once, when placed. A death or a load brought the older save's map back without it, a player who
// was away never heard of it, and a pin of a colour already used by the other player was not shown at all.
#ifndef SEAMLESS_MARKS_H
#define SEAMLESS_MARKS_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define SM_MAX 96
typedef struct {
    int8_t no;      // the marker as its player placed it: with the spot, the same for everyone
    int8_t here;    // what it is on our map (a pin of a free colour when ours of that colour is in use; 0: none yet)
    bool alive;     // false: removed, by anyone
    bool ours;      // our player placed it (a pin of ours that goes is removed for all; a partner's one may just have lost its colour)
    uint8_t tries;
    float pos[3];
    uint64_t changed_ns;
} SmMark;
typedef struct { SmMark m[SM_MAX]; int n; } SmList;

static bool sm_near(const float a[3], const float b[3]) { return fabsf(a[0] - b[0]) < 0.5f && fabsf(a[2] - b[2]) < 0.5f; }
static SmMark *sm_find(SmList *l, int no, const float pos[3]) {
    for (int i = 0; i < l->n; i++)
        if (l->m[i].no == no && sm_near(l->m[i].pos, pos)) return &l->m[i];
    return NULL;
}
// By what it is on our map.
static SmMark *sm_find_here(SmList *l, int here, const float pos[3]) {
    for (int i = 0; i < l->n; i++)
        if (l->m[i].alive && l->m[i].here == here && sm_near(l->m[i].pos, pos)) return &l->m[i];
    return NULL;
}
static SmMark *sm_put(SmList *l, int no, const float pos[3], int here) {
    SmMark *e = sm_find(l, no, pos);
    if (!e) {
        if (l->n == SM_MAX) {  // (the oldest removed one gives its place, else the oldest)
            int k = 0;
            while (k < l->n && l->m[k].alive) k++;
            if (k == l->n) k = 0;
            memmove(&l->m[k], &l->m[k + 1], sizeof l->m[0] * (size_t)(l->n - k - 1));
            l->n--;
        }
        e = &l->m[l->n++];
        e->no = (int8_t)no;
        memcpy(e->pos, pos, 12);
    }
    e->alive = true, e->here = (int8_t)here, e->tries = 0;
    return e;
}
// used: one bit for each pin colour (37 to 41) on our map. No colour free: a stamp.
static int sm_pick(int no, uint32_t used) {
    if (no < 37 || no > 41 || !(used & 1u << (no - 37))) return no;
    for (int k = 0; k < 5; k++)
        if (!(used & 1u << k)) return 37 + k;
    return 27;
}
#endif
