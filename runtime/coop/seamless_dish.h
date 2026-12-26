// A dish given while one of the two games joins again under a new session (seamless_rejoin.inc). The offer and the answer
// name both sessions: the answer was refused, the dish came back to the giver and the receiver had it too. The transfer's
// id now starts at random, so it is enough to know a transfer again. No game code: tests/test_seamless_dish.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// The first id of a game: never small (older versions count from 1: two of them give the same id), room to grow.
static uint64_t sdi_first(uint64_t random) { return (random >> 1) | (1ull << 40); }
static bool sdi_unique(uint64_t id) { return id >> 32; }

// giver, a dish on its way: our session changed: the same transfer goes on, from who we are now.
static bool sdi_offer_renew(CoopDishOffer *out, uint64_t us, int me) {
    if (!out->id || !sdi_unique(out->id) || !us || me < 0 || me == out->to_pid || (out->from == us && out->from_pid == me)) return false;
    out->from = us, out->from_pid = (uint8_t)me;
    return true;
}
// receiver: our session changed: our answers are said again, from who we are now.
static bool sdi_result_renew(CoopDishResult *r, uint64_t us, int me) {
    if (!r->id || !sdi_unique(r->id) || !us || me < 0 || me == r->to_pid || (r->from == us && r->from_pid == me)) return false;
    r->from = us, r->from_pid = (uint8_t)me;
    return true;
}
// receiver: an offer we answered already, from a giver whose session (or place) was another one. The place in `last`
// whose answer holds, now addressed to the giver as it is; -1: a new offer.
static int sdi_answered(CoopDishResult *last, int n, const CoopDishOffer *offer) {
    if (!sdi_unique(offer->id)) return -1;
    for (int g = 0; g < n; g++) {
        if (last[g].id != offer->id) continue;
        if (last[g].to == offer->from && last[g].to_pid == offer->from_pid) return g;
        CoopDishResult r = last[g];
        memset(&last[g], 0, sizeof last[g]);
        r.to = offer->from, r.to_pid = offer->from_pid;
        last[offer->from_pid] = r;
        return offer->from_pid;
    }
    return -1;
}
// giver: an answer for this transfer (the network checked who sends it, and that it is for our session). An id that is
// unique says enough; else the sessions and places must be the ones of the offer.
static bool sdi_answer_for(const CoopDishOffer *out, const CoopDishResult *r) {
    if (!out->id || r->id != out->id) return false;
    return sdi_unique(r->id) || (r->to == out->from && r->from_pid == out->to_pid && (!out->to || r->from == out->to));
}
