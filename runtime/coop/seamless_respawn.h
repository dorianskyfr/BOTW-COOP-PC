// (BOTW Seamless Coop, RESPAWNFADE) When the screen goes dark after a Game Over and when it comes back. Pure: see
// tests/test_seamless_respawn.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define SR_WAIT_NS 8000000000ull     // the partner can be joined by then, or we stay where we are
#define SR_LIT_NS 1500000000ull      // the world has been on the screen that long: Link is the player's again
#define SR_GROUND_NS 300000000ull    // on solid ground that long after the move
#define SR_SETTLE_MAX_NS 6000000000ull
typedef struct { bool dark; uint64_t since, moved, stood; } SrFade;
enum { SR_KEEP, SR_DARK, SR_LIGHT };
// Link died again behind the dark screen (real game of 2027-01-01, B11: a Lynel stood where the save put him back). That
// death is another one: its own load comes next, and it must still be known as a death then.
// away_ns: when the world of the first death was gone, 0: it is still there. (Also before the screen is dark: nobody to join yet.)
static bool sr_died_again(uint64_t away_ns, uint64_t died_ns, bool alive) { return away_ns && died_ns > away_ns && !alive; }
// The world Link died in is gone: a load began after that death. (Not "Link cannot be played": that is the Game Over screen too. The
// dark screen then started over the world he lay dead in, ran out after 8 s and forgot the death before its load came.)
static bool sr_world_gone(bool pending, bool loading, uint64_t load_ns, uint64_t died_ns) { return pending && loading && load_ns >= died_ns; }
// Is this load the one after a death? back_ns: when Link was up again in the world, 0: not yet.
static inline bool sr_death_load(bool pending, uint64_t back_ns, uint64_t died_ns, uint64_t now) { return pending && now - died_ns < (back_ns ? 180000000000ull : 3600000000000ull); }
// pending: the move is still to come; will: it is going to happen; stands: Link stands on ground that is loaded.
static int sr_fade_step(SrFade *f, uint64_t now, bool pending, bool will, bool stands) {
    if (!f->dark) {
        if (!pending || !will) return SR_KEEP;
        *f = (SrFade){.dark = true, .since = now};
        return SR_DARK;
    }
    if (pending) return !will || now - f->since > SR_WAIT_NS ? SR_LIGHT : SR_KEEP;
    if (!f->moved) f->moved = now;
    if (!stands) f->stood = 0;
    else if (!f->stood) f->stood = now;
    if (f->stood && now - f->stood >= SR_GROUND_NS) return SR_LIGHT;
    return now - f->moved > SR_SETTLE_MAX_NS ? SR_LIGHT : SR_KEEP;
}
