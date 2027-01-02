// (BOTW Seamless Coop, SAFEBACK) Where Link comes back after a Game Over when an enemy is near. Pure: see
// tests/test_seamless_safeback.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define SB_AWAKE_M 25.0f            // an enemy that is up, but fights nobody
#define SB_FIGHT_M 40.0f            // one that fights or looks for somebody (a Lynel's charge, a bow)
#define SB_AGAIN_NS 60000000000ull  // died that soon after the last return: that return was not a safe one
enum { SB_PARTNER, SB_SAVE_FOE, SB_SAVE_AGAIN };
// Does this enemy make the place dangerous? d: its distance; up: alive and neither asleep nor still to be set up by the game.
static inline bool sb_foe(float d, bool up, bool fights) { return d < SB_FIGHT_M && (fights || (up && d < SB_AWAKE_M)); }
// back_ns: when Link was last up again after a Game Over (0: never).
static inline bool sb_again(uint64_t back_ns, uint64_t died_ns) { return back_ns && died_ns > back_ns && died_ns - back_ns < SB_AGAIN_NS; }
// Next to the partner, or where the save put us. foe_there: an enemy near the partner; foe_here: one near the save's place.
static inline int sb_choose(bool foe_there, bool foe_here, bool again) {
    if (foe_there) return SB_SAVE_FOE;
    return again && !foe_here ? SB_SAVE_AGAIN : SB_PARTNER;  // (the save's place is the dangerous one: the partner's is better)
}
