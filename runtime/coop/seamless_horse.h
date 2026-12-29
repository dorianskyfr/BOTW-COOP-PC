// BOTW Seamless Coop (HORSECALL): which saddled horse near our Link is his, before he rides it. Plain C, no game:
// tests/test_seamless_horse.c.
//
// Before: only the very horse ridden before, as long as the game kept that same object. Called with a whistle in a new session,
// or made again by the game after a load or a journey, it was not shown to the partner until it was mounted (Savage Wind issue
// #202). A traveller's horse must still not be taken for ours (issue #31).
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SH_RIDER_FAR_M 12.0f  // no traveller this close to it: nobody walks beside it
#define SH_CALLED_M 15.0f     // it has come this near ...
#define SH_CALLED_S 30.0f     // ... this soon after the whistle
typedef struct { uint64_t actor; uint32_t id; char name[48], saddle[48]; } ShMine;  // (the horse ridden last)
// saddle: its saddle's name, or its reins'; rider_m: the nearest road traveller; called_s: since our whistle (< 0: never).
static inline bool sh_ours(const ShMine *m, uint64_t actor, uint32_t id, const char *name, const char *saddle, float dist,
                           float rider_m, float called_s) {
    if (m->actor && m->actor == actor && m->id == id) return true;
    if (!saddle || !saddle[0] || rider_m < SH_RIDER_FAR_M) return false;
    if (m->name[0] && !strcmp(m->name, name) && !strcmp(m->saddle, saddle)) return true;
    return called_s >= 0 && called_s < SH_CALLED_S && dist < SH_CALLED_M;
}
// In the saddle, but the horse sent stays behind: another one is ridden (mounted beside the first one). off_s: for how long.
static inline bool sh_wrong(float dist, float find_m, float off_s) { return dist > find_m + 2.0f && off_s > 0.5f; }
