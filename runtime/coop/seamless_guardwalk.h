// BOTW Seamless Coop (GUARDWALK): walking and flying Guardians. Plain C, no game: tests/test_seamless_guardwalk.c.
//
// Measured with two games (2027-01-01): beyond the 120 m of the other enemies nothing was shared, and a Guardian is seen, and
// walks, from much farther: the same one was up to 41 m apart in the two games, and jumped when a player came within 120 m.
// And a Guardian shows no animation name ("AS -"), which the rules read to know a fight: it was "calm" all through one, went
// from game to game with the nearest player, and each time was hit twice more "to wake it".
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define GW_RADIUS 260.0f          // shared from so far
#define GW_FIGHT_NS 10000000000ull  // a hit by either player, or its laser on one: in a fight for so long
#define GW_FIGHT_M 100.0f         // ... while the player whose game runs it is this close
#define GW_FAR_M 60.0f            // both players farther than this: only a clear difference moves it
#define GW_FAR_MARGIN 25.0f
// Those that move: Stalkers ("Enemy_Guardian_A", and its variants but the rooted "_Fixed" ones) and Skywatchers ("_C").
static bool gw_moves(const char *name) {
    if (strncmp(name, "Enemy_Guardian_", 15)) return false;
    return (name[15] == 'A' || name[15] == 'C') && (!name[16] || name[16] == '_') && !strstr(name, "Fixed");
}
// Stalkers alone aim at the other player too (GUARDIANPICK); a Skywatcher sees only the Link of the game that runs it.
static bool gw_aims_at_all(const char *name) { return gw_moves(name) && name[15] == 'A'; }
static float gw_radius(const char *name, float def) { return gw_moves(name) && def < GW_RADIUS ? GW_RADIUS : def; }
static bool gw_recent(uint64_t hit_ns, uint64_t now) { return hit_ns && (now < hit_ns || now - hit_ns < GW_FIGHT_NS); }
// In a fight a Stalker's runner keeps it: nothing is gained by moving it.
static bool gw_keeps(uint64_t own_hit_ns, uint64_t peer_hit_ns, uint64_t aim_ns, float runner_m, uint64_t now) {
    return runner_m < GW_FIGHT_M && (gw_recent(own_hit_ns, now) || gw_recent(peer_hit_ns, now) || gw_recent(aim_ns, now));
}
#define GW_RETRY_NS 10000000000ull  // handed over asleep and no position came: tried again so soon (the other copy sleeps too)
static float gw_margin(const char *name, float a_m, float b_m, float def) {
    return gw_moves(name) && a_m > GW_FAR_M && b_m > GW_FAR_M ? GW_FAR_MARGIN : def;
}
