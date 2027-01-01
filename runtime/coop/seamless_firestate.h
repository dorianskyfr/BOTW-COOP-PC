// BOTW Seamless Coop (FIRESTATE): the fires the players lit or put out, kept for the session. Plain C, no game:
// tests/test_seamless_firestate.c.
//
// Before: a fire was told once, when it changed. After a death, a load or a walk away and back, the game makes its cooking
// pots and campfires anew, unlit: lit for one player, out for the other, and nothing said so. A player who came in later
// never knew.
#ifndef SEAMLESS_FIRESTATE_H
#define SEAMLESS_FIRESTATE_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define FK_MAX 64
#define FK_KEEP_NS 900000000000ull  // (a fire nobody has seen for 15 minutes: as the game has it)
typedef struct { uint32_t hash, area; float pos[3]; bool on, blue; uint64_t at_ns, changed_ns; } FkFire;  // (seen last; lit or put out)
typedef struct { FkFire f[FK_MAX]; int n; } FkList;
static FkFire *fk_find(FkList *l, uint32_t hash, uint32_t area, uint64_t now) {
    for (int i = 0; hash && i < l->n; i++)
        if (l->f[i].hash == hash && l->f[i].area == area) return now - l->f[i].at_ns < FK_KEEP_NS ? &l->f[i] : NULL;
    return NULL;
}
static void fk_note(FkList *l, uint32_t hash, uint32_t area, const float pos[3], bool on, bool blue, uint64_t now) {
    if (!hash) return;  // (a run-time fire, a lit bundle: it goes with the load)
    int k = 0;
    while (k < l->n && (l->f[k].hash != hash || l->f[k].area != area)) k++;
    if (k == l->n) {
        if (l->n < FK_MAX) l->n++;
        else for (int i = k = 0; i < l->n; i++) if (l->f[i].at_ns < l->f[k].at_ns) k = i;
    }
    l->f[k] = (FkFire){.hash = hash, .area = area, .on = on, .blue = on && blue, .at_ns = now, .changed_ns = now};
    memcpy(l->f[k].pos, pos, 12);
}
// How long ago, for one who came: whole seconds, never 0 (that is "just now").
static uint16_t fk_age(uint64_t then, uint64_t now) {
    uint64_t s = now > then ? (now - then) / 1000000000ull : 0;
    return (uint16_t)(s < 1 ? 1 : s > 65535 ? 65535 : s);
}
// Both tell all they know when they meet again: the newer of two different stories holds. true: theirs, age_s old, does.
static bool fk_newer(uint64_t mine_ns, uint16_t age_s, uint64_t now) {
    uint64_t age = (uint64_t)age_s * 1000000000ull;
    return !age_s || !mine_ns || (now > age && now - age > mine_ns + 1000000000ull);
}
// A fire that no longer burns. The game makes a fire's object anew as a player walks (a Hateno lantern 8 m away, 2027-01-01),
// and the new one is out: seen in that instant it looked put out, it was told, and the partner's went out for good. So it is
// only believed when the same object is still there, out, at the next look. A lantern whose flag in the save says lit is never
// out: nothing puts one out in the game (rain, blows: tried), it is lit again here and nothing is told.
enum { FK_LOOK_AGAIN, FK_OUT, FK_RELIGHT };
#define FK_RELIGHTS 20  // (for one object: after that the game wins)
static int fk_out(bool seen_before, bool lantern_lit, int relit) {
    if (lantern_lit) return relit < FK_RELIGHTS ? FK_RELIGHT : FK_LOOK_AGAIN;
    return seen_before ? FK_OUT : FK_LOOK_AGAIN;
}
// A fire that changes in the 15 s after its load is taken for the game's own (campfires light themselves then) and was never
// told: a pot lit by a player who has just come back from a death stayed out for the partner. Our Link right beside it and the
// first seconds over: it is ours.
#define FK_OWN_NS 5000000000ull
#define FK_BESIDE_M 5.0f
static bool fk_ours_early(const float fire[3], const float me[3], uint64_t since_found) {
    float dx = fire[0] - me[0], dy = fire[1] - me[1], dz = fire[2] - me[2];
    return since_found > FK_OWN_NS && dx * dx + dy * dy + dz * dz < FK_BESIDE_M * FK_BESIDE_M;
}
// A Hateno lantern never lights itself unless its flag is lit: dark in the save at the last look and blue now, a player here did
// it, however new the object and however far. The object is made anew 8 m away: a player who ran up with the torch lit it in its
// first seconds, and nobody was told (2027-01-01).
static bool fk_ours_lantern(bool was_dark, bool burning, bool blue) { return was_dark && burning && blue; }
#endif
