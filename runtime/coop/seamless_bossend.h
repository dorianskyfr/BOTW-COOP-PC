// (Seamless) The end of a Blight: its death scene once, and always. 2026-12-27, run s149, two players in the Sanctum:
//  - The Blight fell in both games. The partner's death scene was started here, then our own copy, dead too, asked for the
//    same scene: it played twice, and Ganon's arrival with it (a minute and a half).
//  - A player who died against Ganon came back, and the Blight fell while the room's first scene was still running: the game
//    refused its death scene. It stood in Damage_Last_Loop, at 0 life, for good; no way on to Ganon.
#ifndef SEAMLESS_BOSSEND_H
#define SEAMLESS_BOSSEND_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SS_BOSSEND_WAIT_NS 6000000000ull   // free, at 0 life, in the last loop for this long: start the scene
#define SS_BOSSEND_AGAIN_NS 15000000000ull
#define SS_BOSSEND_TRIES 3                 // after these the game keeps refusing: less often, never given up
#define SS_BOSSEND_LATER_NS 60000000000ull
#define SS_BOSSEND_OWN_NS 10000000000ull   // a partner's death scene waits this long for ours

// The death scene of a Blight, by its actor name (the beasts' and the castle's; the DLC's own scenes are not known here).
static inline bool ss_blight_end(const char *actor, char flow[16], char entry[16]) {
    static const char *const kind[4] = {"Bow", "Lsword", "Sword", "Spear"};
    char n[40];
    for (int i = 0; i < 4; i++)
        for (int castle = 0; castle < 2; castle++) {
            snprintf(n, sizeof n, "Enemy_SiteBoss_%s%s", kind[i], castle ? "_Castle" : "");
            if (strcmp(actor, n)) continue;
            snprintf(flow, 16, "Demo712_%d", i), snprintf(entry, 16, castle ? "Die_Castle" : "Die");
            return true;
        }
    return false;
}
typedef struct { uint64_t actor, since, tried; int tries; } SsBossEnd;
// One frame of a Blight. `last`: at 0 life, in its last loop. `busy`: a scene runs, or we are not in the world.
static inline bool ss_bossend_step(SsBossEnd *b, uint64_t actor, bool last, bool busy, uint64_t now) {
    if (b->actor != actor) *b = (SsBossEnd){.actor = actor};
    if (!last || busy) { b->since = 0; return false; }
    if (!b->since) b->since = now;
    if (now - b->since < SS_BOSSEND_WAIT_NS ||
        (b->tried && now - b->tried < (b->tries < SS_BOSSEND_TRIES ? SS_BOSSEND_AGAIN_NS : SS_BOSSEND_LATER_NS))) return false;
    b->tries++, b->tried = now;
    return true;
}
#endif
