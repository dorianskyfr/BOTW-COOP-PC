// The four orbs of Vah Ruta in the assault on Sidon's back (BOTW Seamless Coop, runtime/coop/seamless_orbs.inc).
// Rules only: no game access, tested by tests/test_seamless_orbs.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define ORBS_VER 1
#define ORBS_N 4

typedef struct {
    uint8_t ver;
    uint8_t broken;  // bit i: the sender's own game says orb i is out (its flag Water_Relic_BreakWeakPoint<i+1>)
    uint8_t battle;  // the sender is in the assault now (0: just won, its last word)
    uint8_t pad[5];
} OrbsWire;
_Static_assert(sizeof(OrbsWire) == 8, "one small event");

#define ORBS_ALL ((1u << ORBS_N) - 1)
#define ORBS_WON_NS 10000000000ull  // (told that long after the last orb: a partner in a scene or loading missed it)
#define ORBS_START_NS 2000000000ull
#define ORBS_FIGHT_NS 4000000000ull

// flag: the game's four flags (1 on, 0 off, <0 not readable: nothing to tell). Told with none out too: the others know
// that somebody is in the assault.
static inline bool orbs_pack(const int flag[ORBS_N], OrbsWire *w) {
    memset(w, 0, sizeof *w);
    w->ver = ORBS_VER, w->battle = 1;
    for (int i = 0; i < ORBS_N; i++) {
        if (flag[i] < 0) return false;
        if (flag[i]) w->broken |= (uint8_t)(1u << i);
    }
    return true;
}
static inline bool orbs_wire_ok(const OrbsWire *w, int len) {
    return len == (int)sizeof *w && w->ver == ORBS_VER && w->broken <= ORBS_ALL && w->battle <= 1 &&
           (w->battle || w->broken == ORBS_ALL);
}
// The orb of this map id, -1 if none (map file: RemainsWater_WeakPoint, flags Water_Relic_BreakWeakPoint1..4).
static inline int orbs_index(uint32_t hash) {
    static const uint32_t id[ORBS_N] = {3357662476u, 2124891532u, 2827889743u, 3906609571u};
    for (int i = 0; i < ORBS_N; i++)
        if (hash == id[i]) return i;
    return -1;
}
// Out there, not here (mine: our own flags): these must go out here too.
static inline uint8_t orbs_missing(uint8_t broken, uint8_t mine) { return (uint8_t)(broken & ~mine & ORBS_ALL); }
// Our own assault has run long enough to take what a partner says: Ruta has made her first count (from the flags, an orb
// that goes out in that instant would count twice), and the winner's last word is for those who fought with them, not for
// an assault begun after.
static inline bool orbs_hears(const OrbsWire *w, uint64_t since, uint64_t now) {
    return since && now - since >= (w->battle ? ORBS_START_NS : ORBS_WON_NS);
}
// Orb i, owed, has gone out here.
static inline bool orbs_done(uint8_t owed, int i, int flag) { return (owed >> i & 1) && flag == 1; }
// Somebody else is in the assault now. Their Sidon is not on the dock: the talk that begins it here cannot wait for them.
static inline bool orbs_fighting(const uint64_t at_ns[8], uint64_t now) {
    for (int p = 0; p < 8; p++)
        if (at_ns[p] && now - at_ns[p] < ORBS_FIGHT_NS) return true;
    return false;
}
