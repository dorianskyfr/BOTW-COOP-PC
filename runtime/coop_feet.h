// The four feet of Vah Naboris in the assault beside Riju (BOTW Seamless Coop, runtime/coop/seamless_feet.inc).
// Rules only: no game access, tested by tests/test_seamless_feet.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define FEET_VER 1
#define FEET_N 4
#define FEET_FULL 2  // bomb arrows one foot takes

typedef struct {
    uint8_t ver;
    int8_t life[FEET_N];
    uint8_t pad[3];
} FeetWire;
_Static_assert(sizeof(FeetWire) == 8, "one small event");

// A foot counts once it is there for a while and the game's own counter says the same life: a foot just made reads 1 for
// a moment before the game gives it its 2 (two games, 2026-12-27: taken for a hit, all eight feet were half dead before
// the first arrow).
#define FEET_SETTLE_NS 2000000000ull
static inline bool feet_settled(uint64_t found_ns, uint64_t now, int32_t life, int32_t counter) {
    return found_ns && now >= found_ns && now - found_ns >= FEET_SETTLE_NS && life == counter;
}
// What to tell: only with the four feet here, each with a sane life.
static inline bool feet_pack(const bool here[FEET_N], const int32_t life[FEET_N], FeetWire *w) {
    memset(w, 0, sizeof *w);
    w->ver = FEET_VER;
    for (int i = 0; i < FEET_N; i++) {
        if (!here[i] || life[i] > FEET_FULL) return false;
        w->life[i] = (int8_t)(life[i] < 0 ? 0 : life[i]);
    }
    return true;
}
static inline bool feet_wire_ok(const FeetWire *w, int len) {
    if (len != (int)sizeof *w || w->ver != FEET_VER) return false;
    for (int i = 0; i < FEET_N; i++)
        if (w->life[i] < 0 || w->life[i] > FEET_FULL) return false;
    return true;
}
// The life foot i must be brought down to here, or -1: nothing to do (a foot never gets any life back).
static inline int feet_lower(const FeetWire *w, int i, bool here, int32_t life) {
    return here && life > 0 && life <= FEET_FULL && w->life[i] < life ? w->life[i] : -1;
}
