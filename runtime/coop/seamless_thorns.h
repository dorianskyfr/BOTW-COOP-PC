// BOTW Seamless Coop (THORNS): the brambles the players burnt away. Plain C, no game: tests/test_seamless_thorns.c.
//
// Brambles (DgnObj_IvyBurn*, Obj_Plant_IvyBurn*, Obj_IcicleMountainThorn*) have no flag in the save: the game makes them
// anew with their map part. Two holes: a patch is nine pieces that burn together, and more than six breakables gone at
// once was taken for an unload (nothing told); and a player far away, or who came later, was left to gone.inc, which
// works with the save's flags (nothing done). Now one that burns is lit for the others like any fire (fire.inc), and one
// burnt away is kept here for the session, told to whoever joins, and removed in every game where it is made anew, the
// burner's too, until the blood moon.
#ifndef SEAMLESS_THORNS_H
#define SEAMLESS_THORNS_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define TH_MAX 512  // (the overworld has 271)
typedef struct { uint32_t hash, area; float pos[3]; } Thorn;
typedef struct { Thorn t[TH_MAX]; int n, head; } ThornSet;
static bool th_name(const char *n) {
    return !strncmp(n, "DgnObj_IvyBurn", 14) || !strncmp(n, "Obj_Plant_IvyBurn", 17) || !strncmp(n, "Obj_IcicleMountainThorn", 23);
}
static bool th_has(const ThornSet *s, uint32_t hash, uint32_t area) {
    for (int i = 0; i < s->n; i++) if (s->t[i].hash == hash && s->t[i].area == area) return true;
    return false;
}
// true: new.
static bool th_add(ThornSet *s, uint32_t hash, uint32_t area, const float pos[3]) {
    if (!hash || !area || th_has(s, hash, area)) return false;
    int k = s->n < TH_MAX ? s->n++ : s->head++ % TH_MAX;
    s->t[k].hash = hash, s->t[k].area = area;
    memcpy(s->t[k].pos, pos, sizeof s->t[k].pos);
    return true;
}
// One that is not there any more: burnt away, or only unloaded? Its map object says "dead" when the game took it for good;
// without that, it was on fire when last seen, a moment ago, close to our Link.
static bool th_burnt(bool mo_dead, bool burning, float m) { return mo_dead || (burning && m < 60.0f); }
#endif
