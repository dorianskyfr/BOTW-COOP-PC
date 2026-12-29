// BOTW Seamless Coop (RIDEFOLLOW): a floating or lifted thing the other player's game moves, with our Link on it or near
// it. Plain C, no game: tests/test_seamless_ride.c.
//
// Real game of two players, 2026-12-28: a chest floating between two players changed hands nine times in 90 s ("moved here:
// taken over (0.20 m off its resting spot)"): the water moves both copies, and each game took it for its player's move. And
// a platform the other game moves was set in place at each frame, without speed: our Link on it was left behind.
#ifndef SEAMLESS_RIDE_H
#define SEAMLESS_RIDE_H
#include <stdbool.h>
#define SR_PUSH_MS 1.0f  // (faster than the water carries: a blast, an arrow, a push)
// A floating thing of theirs left its resting spot here: our player's doing?
static bool sr_float_claim(bool uses_it, bool ridden, float my_d, float owner_d, float speed) {
    return uses_it || speed > SR_PUSH_MS || (ridden && owner_d > 3.5f) || (my_d < 2.5f && my_d + 1.0f < owner_d);
}
// Moved by its speed (its physics carry our Link), or set in place.
static bool sr_steer(bool ridden, bool chained, bool magnet, float off_m, float jump_m) {
    return (ridden || chained || magnet) && off_m < jump_m;
}
#endif
