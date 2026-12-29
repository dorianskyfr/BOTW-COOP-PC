// BOTW Seamless Coop (STASISPUSH): one Stasis for both. Plain C, no game: tests/test_seamless_stasis.c.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

// Both locked the same object: one of them holds it. Who sees the other's lock already there gives way; both at the same
// moment, the lower player number keeps it. True: ours does not count, we follow theirs until our own lock is over.
static bool sz_yield(bool ours, bool theirs, bool held_there_before, int me, int them) {
    return ours && theirs && me != them && (held_there_before || them < me);
}

// (STASISEND) What each game moves by itself (gears, seesaws) is shared only while a Stasis holds it. At its end the holder let
// go without a word, so the partner's copy stayed frozen until the last pose was too old (1.5 s): from then on the two gears
// turned 1.5 s apart. The holder says for a moment that it is free: an entry without the OWNED flag, which every version reads.
#define SZ_FREE_NS 1000000000ull
static inline bool sz_tell_free(int owner, uint64_t let_ns, uint64_t now) {
    return owner == 0 && let_ns && now >= let_ns && now - let_ns < SZ_FREE_NS;
}

// Our blows on an object the partner's Stasis holds: our game stores them and throws our copy when the lock ends. That
// throw is what they did to it: the speed it gained since our last look, along the arrow the game had drawn.
#define SZ_PUSH_MIN 0.5f    // m/s: less is the object's own settling
#define SZ_PUSH_MAX 120.0f  // m/s: more is not a throw of this game
static bool sz_push(const float before[3], const float now[3], const float arrow[3], float out[3]) {
    float d = 0, l = 0, a = 0;
    for (int k = 0; k < 3; k++) {
        out[k] = now[k] - before[k];
        d += out[k] * arrow[k], l += out[k] * out[k], a += arrow[k] * arrow[k];
    }
    l = sqrtf(l), a = sqrtf(a);
    return isfinite(l) && l >= SZ_PUSH_MIN && l <= SZ_PUSH_MAX && a > 0.5f && d > 0.7f * l * a;
}

typedef struct {
    uint32_t hash;
    float vel[3];
} SzPush;
static bool sz_push_ok(const SzPush *p) {
    float l = p->vel[0] * p->vel[0] + p->vel[1] * p->vel[1] + p->vel[2] * p->vel[2];
    return p->hash && isfinite(l) && l <= SZ_PUSH_MAX * SZ_PUSH_MAX;
}
