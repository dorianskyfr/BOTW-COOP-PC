// BOTW Seamless Coop, DROPLEDGER: a thing left on the ground and picked up by another player is one thing, whatever save is
// loaded afterwards. Rules only, no game: tests/test_seamless_trade.c. The rest: seamless_ground.inc.
//
// Before: the one who had dropped it loaded a save from before and had it again, while the other one kept theirs. And the one
// who had picked it up lost it for good with a save from before.
// Now each game writes in its own G6 ledger what it left on the ground (ESCROW), then that another player has it (DELIVERED)
// or that it was picked up again (REVERTED); and what it picked up of theirs (DELIVERED). A save that is loaded is put right
// with that, as for a gift. Nothing is sent for it: the game's own drop events say it all.
//
// Never a thing that is ours by right: how many of that name were left is kept with it. A pouch with no more than that is not
// from before the drop (or the thing had been found since), and nothing is taken. Nothing stays owed for later either.
#ifndef SEAMLESS_GROUND_H
#define SEAMLESS_GROUND_H
#include "seamless_trade.h"

enum { SG_WAIT, SG_MOVE, SG_WAIVE };
// The trade's id: the drop's own number, how many were left in the pouch then, whether a save was running, whose, when.
static void sg_tid(char out[ST_ID_LEN], uint32_t drop, int32_t left, bool saving, const char *uid, int64_t now) {
    snprintf(out, ST_ID_LEN, "%08x%04x%x%03x%.8s%08x", drop, (unsigned)(left < 0 ? 0 : left > 0xffff ? 0xffff : left), saving ? 1u : 0u, 0u, uid,
             (uint32_t)now);
}
static uint32_t sg_drop_of(const char *tid) {
    char s[9];
    memcpy(s, tid, 8), s[8] = 0;
    return (uint32_t)strtoul(s, NULL, 16);
}
static int32_t sg_left(const char *tid) {
    char s[5];
    memcpy(s, tid + 8, 4), s[4] = 0;
    return (int32_t)strtol(s, NULL, 16);
}
static bool sg_saving(const char *tid) { return tid[12] == '1'; }
// The newest one of that drop, on that side (numbers come from the clock and come back after weeks).
#define SG_OLD_S (20 * 86400)
static int sg_find(const StLedger *l, int role, uint32_t drop, int64_t now) {
    for (int i = l->n - 1; i >= 0; i--)
        if (l->t[i].role == role && st_ground(&l->t[i]) && sg_drop_of(l->t[i].tid) == drop && now - l->t[i].time < SG_OLD_S) return i;
    return -1;
}
// What to do about one thing the loaded save has too many (d < 0) or lacks (d > 0), `have` of that name in the pouch.
static int sg_settle(const StTrade *t, int d, int32_t have) {
    int32_t left = sg_left(t->tid);
    if (t->role == ST_GIVER) {
        if (d < 0) return t->state == ST_ESCROW ? SG_WAIT : t->state == ST_DELIVERED && have > left ? SG_MOVE : SG_WAIVE;
        return have <= left ? SG_MOVE : SG_WAIVE;
    }
    // (picked up while a save was being written: whether that save has it is told by the count alone)
    if (d > 0) return t->state == ST_DELIVERED && (!sg_saving(t->tid) || have < left) ? SG_MOVE : SG_WAIVE;
    return have >= left ? SG_MOVE : SG_WAIVE;
}
#endif
