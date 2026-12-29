// BOTW Seamless Coop (BLASTGONE): a breakable gone with its life untouched, was it blown up? Plain C, no game:
// tests/test_seamless_blast.c.
//
// Real game of two players, 2026-12-28: barrels of explosives lit in a chain, 22 to 28 m from the player. Some went with
// the life they had, in the frame of the blast: "an unload, not sent" (FARBREAK_HIT, objects.inc). They were gone for one
// player and still there for the other. An unload takes nothing that a blast has just reached, nor a barrel in the air.
#ifndef SEAMLESS_BLAST_H
#define SEAMLESS_BLAST_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define SB_MAX 16
#define SB_NS 3000000000ull
#define SB_CHAIN_M 12.0f  // (between two barrels of explosives: they fly before they go off)
#define SB_REACH_M 6.0f   // (anything else that breaks)
typedef struct { struct { float p[3]; uint64_t at; } b[SB_MAX]; unsigned n; } SbList;
static bool sb_explosive(const char *name) { return !strcmp(name, "BarrelBomb") || !strncmp(name, "RemoteBomb", 10); }
static void sb_note(SbList *l, const float p[3], uint64_t now) {
    memcpy(l->b[l->n % SB_MAX].p, p, 12), l->b[l->n++ % SB_MAX].at = now;
}
static bool sb_near(const SbList *l, const float p[3], float m, uint64_t now) {
    for (unsigned i = 0; i < SB_MAX && i < l->n; i++) {
        float d = 0;
        for (int k = 0; k < 3; k++) d += (l->b[i].p[k] - p[k]) * (l->b[i].p[k] - p[k]);
        if (now - l->b[i].at < SB_NS && d < m * m) return true;
    }
    return false;
}
// moved_ns: when it last moved by itself (0: never).
static bool sb_blown(const SbList *l, const char *name, const float p[3], uint64_t moved_ns, uint64_t now) {
    if (!sb_explosive(name)) return sb_near(l, p, SB_REACH_M, now);
    return (moved_ns && now - moved_ns < SB_NS) || sb_near(l, p, SB_CHAIN_M, now);
}
#endif
