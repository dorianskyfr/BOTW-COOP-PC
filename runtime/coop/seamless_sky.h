// BOTW Seamless Coop (REGIONSKY): whose weather a player sees. Plain C, no game: tests/test_seamless_sky.c.
//
// The hour is one for everyone. The weather is one for each climate of the map, as in the game: the players in the same
// climate see the same sky, whoever hosts, and so do two players side by side across a border. Elsewhere each region keeps
// its own: no rain on Death Mountain or snow in the desert because of the host.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SKY_PLAYERS 8
#define SKY_NEAR_M 150.0f
#define SKY_LEAVE_M 180.0f
#define SKY_BORROWED 1  // the sender's sky is that of a player close by in another climate: only for who is near them
typedef struct { uint8_t weather, climate, flags, ver; } SkyWire;  // weather: type + 1; 0: not outdoors
#define SKY_VER 1
typedef struct { bool here; uint8_t weather, climate, flags; float pos[3]; } SkyPlayer;  // here: outdoors, heard of lately

static inline bool sky_wire_ok(const SkyWire *w, size_t len, int types) {
    return len == sizeof *w && w->ver == SKY_VER && w->weather <= types && !(w->flags & ~SKY_BORROWED);
}
// The player whose sky `me` takes, or -1: our own game's. Always one with a lower number, so two never follow each other.
// `was`: the one followed until now (a little farther before we let go).
static inline int sky_leader(const SkyPlayer p[SKY_PLAYERS], int me, int was, bool *near) {
    *near = false;
    if (me <= 0 || me >= SKY_PLAYERS || !p[me].here) return -1;
    for (int i = 0; i < me; i++) {
        if (!p[i].here || !p[i].weather) continue;
        float d = hypotf(p[i].pos[0] - p[me].pos[0], p[i].pos[2] - p[me].pos[2]);
        if (d < (i == was ? SKY_LEAVE_M : SKY_NEAR_M)) { *near = true; return i; }
    }
    for (int i = 0; i < me; i++)
        if (p[i].here && p[i].weather && p[i].climate == p[me].climate && !(p[i].flags & SKY_BORROWED)) return i;
    return -1;
}
