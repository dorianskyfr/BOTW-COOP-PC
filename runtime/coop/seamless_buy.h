// The same armor gained in two games within three minutes is one piece (ARMORTWIN): a chest or a reward both got. Bought, it
// is not: each player paid for theirs. A purchase is a gain while our own rupees went down.
// BOTW Seamless Coop, BUYTWIN. No game access: tests/test_seamless_buy.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define SB_NEAR_NS 2000000000ull  // the rupees went at most so long before the gain
#define SB_WAIT_NS 1000000000ull  // a gain waits so long for them: the game may take them just after
struct SbWatch { bool have; int32_t wallet; uint64_t paid_ns; };
// At each look at the pouch, before it. true: we paid something since the last one.
static bool sb_look(struct SbWatch *w, int32_t wallet, uint64_t now) {
    bool paid = w->have && wallet < w->wallet;
    if (paid) w->paid_ns = now;
    w->have = true, w->wallet = wallet;
    return paid;
}
// A partner's rupees went in or out of the wallet we share: not our purchase.
static void sb_moved(struct SbWatch *w, int32_t d) { w->wallet += d; }
static bool sb_paid(const struct SbWatch *w, uint64_t now) { return w->paid_ns && now - w->paid_ns < SB_NEAR_NS; }
// Our gain would pair with a partner's. SB_WAIT: look again; *seen: since when it waits (0: it does not).
enum { SB_PAIR, SB_WAIT, SB_BOUGHT };
static int sb_gain(const struct SbWatch *w, uint64_t *seen, uint64_t now) {
    if (sb_paid(w, now)) { *seen = 0; return SB_BOUGHT; }
    if (!*seen || now - *seen > 5 * SB_WAIT_NS) *seen = now;  // (an old wait whose gain went away)
    if (now - *seen < SB_WAIT_NS) return SB_WAIT;
    *seen = 0;
    return SB_PAIR;
}
