// BOTW Seamless Coop (DRAGONPHASE): two games' sky dragons at the same place of the same path. Plain C, no game:
// tests/test_seamless_dragon.c.
//
// Seen 2026-12-29 at Lake Hylia: each game starts its dragon at its own moment, on the same closed path at the same speed. So
// the two players saw it hundreds of metres apart, for good. The dragon that has flown longest leads; the other game's is set
// at the same place of the path, once. Then both go on by themselves.
#ifndef SEAMLESS_DRAGON_H
#define SEAMLESS_DRAGON_H
#include <math.h>
#include <stdbool.h>
#define SD_NEAR_M 40.0f    // (closer than this: the same dragon for both, left alone)
#define SD_YOUNG_S 12.0f   // (just appeared here: set at once)
#define SD_WATCH_M 200.0f  // (later, only when our Link is not beside it)
// Theirs leads: it has flown longer; about the same: the lower player number.
static bool sd_leads(float their_age, int them, float our_age, int us) {
    if (fabsf(their_age - our_age) > 3.0f) return their_age > our_age;
    return them < us;
}
// off_m: from our dragon to theirs; link_m: from our Link to the nearer of the two places; since_s: from our last setting.
static bool sd_align(float off_m, float our_age, float link_m, float since_s) {
    if (!isfinite(off_m) || off_m < SD_NEAR_M || since_s < 5.0f) return false;
    return our_age < SD_YOUNG_S || (link_m > SD_WATCH_M && since_s > 30.0f);
}
// A place of the path a game can give: t is the point's number and how far to the next one.
static bool sd_place_ok(float t, unsigned points) {
    return isfinite(t) && t >= 0.0f && points >= 2 && points <= 256 && t < (float)points;
}
#endif
