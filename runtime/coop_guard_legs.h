// A Guardian's legs (a Skywatcher's propellers) seen by several games: who hurt which, which are off. Plain C:
// tests/test_seamless_legs.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define COOP_LEGS 8
#define COOP_LEGS_PLAYERS 16
#define COOP_LEGS_SURE 12      // frames without its actor, its Guardian standing there: it broke
typedef struct {            // on the network: one player's word on one Guardian
    uint32_t hash;
    uint8_t n, off;         // how many legs it has; which are off in that game
    uint16_t own[COOP_LEGS];  // the harm that player's game did to each since it met this Guardian (a running total)
    uint8_t pad[2];
} CoopLegTag;
typedef struct {
    uint8_t n, seen, off;     // seen: legs we saw whole; off: broken, here or at a partner's
    uint8_t gone[COOP_LEGS];
    int32_t life[COOP_LEGS];
    uint16_t own[COOP_LEGS], took[COOP_LEGS_PLAYERS][COOP_LEGS];
} CoopLegs;

static inline bool coop_leg_tag_ok(const CoopLegTag *t) {
    return t->hash && t->n >= 1 && t->n <= COOP_LEGS && !(t->off >> t->n);
}
// Our game's leg k this frame (there: its actor stands; near: our player is by, so the game does not put it away). True when
// the others must hear of it. The game takes a broken leg away in the very frame its life ends: it is known by its absence,
// the Guardian still standing there. Never asked for one that is dead or being unloaded.
static inline bool coop_legs_see(CoopLegs *s, int k, bool there, bool near, int32_t life) {
    uint8_t bit = (uint8_t)(1u << k);
    if (s->off & bit) return false;
    if (!there) {
        if (!(s->seen & bit) || !near || ++s->gone[k] < COOP_LEGS_SURE) return false;
        life = 0;
    } else if (life <= 0 && (s->seen & bit)) return false;  // (going: the next frames tell)
    else s->gone[k] = 0;
    if (life > 100000) return false;
    if (!(s->seen & bit)) {
        if (life > 0) s->seen |= bit, s->life[k] = life;
        return false;
    }
    if (life >= s->life[k]) { s->life[k] = life; return false; }
    int32_t harm = s->life[k] - (life > 0 ? life : 0), sum = s->own[k] + harm;
    s->own[k] = (uint16_t)(sum > 65535 ? 65535 : sum);
    s->life[k] = life > 0 ? life : 0;
    if (life <= 0) s->off |= bit;
    return true;
}
// A partner's word: which of our legs get another life, and which one (0: it breaks). Each harm counts once.
static inline uint8_t coop_legs_take(CoopLegs *s, int pid, const CoopLegTag *t, int32_t out[COOP_LEGS]) {
    uint8_t set = 0;
    if (pid < 0 || pid >= COOP_LEGS_PLAYERS || t->n != s->n) return 0;
    for (int k = 0; k < s->n; k++) {
        uint8_t bit = (uint8_t)(1u << k);
        int32_t was = s->took[pid][k], harm = t->own[k] >= was ? t->own[k] - was : t->own[k];  // (less: he loaded a save, from 0 again)
        if (!(s->seen & bit)) continue;  // (not set up here yet: told again)
        s->took[pid][k] = t->own[k];
        if (s->off & bit) continue;
        int32_t want = (t->off & bit) ? 0 : s->life[k] - harm;
        if (want < 0) want = 0;
        if (want >= s->life[k]) continue;
        out[k] = s->life[k] = want;
        if (!want) s->off |= bit;
        set |= bit;
    }
    return set;
}
// A leg that goes costs the body COOP_LEGS_BODY of its life, in each game that breaks it: counted by the one that struck, and
// told by the enemy sync. How much of this fall of the body's life is the echo of a leg a partner broke (given back here).
#define COOP_LEGS_BODY 100
static inline int32_t coop_legs_echo(int *waiting, int32_t was, int32_t life) {
    if (*waiting <= 0 || life >= was) return 0;
    if (life <= 0) return *waiting = 0;  // (it died of it, as at the partner's: nobody is brought back)
    int n = (was - life) / COOP_LEGS_BODY;  // (0: a blow of somebody's; 2: two legs in the same frame)
    if (n > *waiting) n = *waiting;
    *waiting -= n;
    return n * COOP_LEGS_BODY;
}
// The shot we show for a partner's Guardian has no shooter here: its burst broke a leg of the very Guardian that "fired" it,
// for everybody, as a blow of ours. While such a shot flies, the legs are lent COOP_LEGS_LENT life. What a leg has once that
// is taken back: whole again, or with the blows our player really gave it.
#define COOP_LEGS_LENT 1000000
static inline bool coop_legs_lent(int32_t life) { return life > COOP_LEGS_LENT / 2; }
static inline int32_t coop_legs_real(int32_t life, int32_t was, bool ours) {
    int32_t left = life - COOP_LEGS_LENT;
    if (!ours || left > was) return was;
    return left > 0 ? left : 0;
}
