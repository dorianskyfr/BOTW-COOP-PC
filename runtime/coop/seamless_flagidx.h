// (BOTW Seamless Coop, FLAGIDX) Where a flag is in the game's list of them. The list has 42 000 entries and was looked
// through from its start at every read: half of what the co-op costs in a frame. The place is only a hint: who reads it
// checks that the flag there has the right name, so a list the game built again is never read wrong.
// Tests: tests/test_seamless_flagidx.c. SAVAGEWIND_COOP_FLAGIDX=0: off.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define FI_N 131072u             // (the whole list fits: read in one go the first time, see fi_whole)
#define FI_NONE 0xffffffffu    // not known: look through the list
#define FI_ABSENT 0xfffffffeu  // looked for in this very list: it has no such flag
struct FlagIdx { uint64_t e[FI_N], list; uint32_t count; };  // e: name crc << 32 | place + 1 (one write: read from any thread)
// Has this list not been read whole yet? (Then it is now: each name looked up for the first time went through it from its
// start, 60 ms in one frame when a loaded save was compared with the journal.)
static bool fi_whole(struct FlagIdx *x, uint64_t list, uint32_t count) {
    if (x->list == list && x->count == count) return false;
    memset(x->e, 0, sizeof x->e);
    x->list = list, x->count = count;
    return true;
}
static uint32_t fi_slot(const struct FlagIdx *x, uint32_t crc) {  // its own place, a free one, or the first (two names there: 8 tries)
    uint32_t h = crc ^ crc >> 13;
    for (uint32_t i = 0; i < 8; i++) {
        uint64_t v = __atomic_load_n(&x->e[(h + i) & (FI_N - 1)], __ATOMIC_RELAXED);
        if (!v || (uint32_t)(v >> 32) == crc) return (h + i) & (FI_N - 1);
    }
    return h & (FI_N - 1);
}
static uint32_t fi_get(const struct FlagIdx *x, uint32_t crc, uint64_t list, uint32_t count) {
    uint64_t v = __atomic_load_n(&x->e[fi_slot(x, crc)], __ATOMIC_RELAXED);
    if (!v || (uint32_t)(v >> 32) != crc) return FI_NONE;
    uint32_t at = (uint32_t)v - 1;
    if (at == FI_ABSENT) return x->list == list && x->count == count ? FI_ABSENT : FI_NONE;
    return at < count ? at : FI_NONE;
}
static void fi_put(struct FlagIdx *x, uint32_t crc, uint32_t at, uint64_t list, uint32_t count) {
    if (at == FI_ABSENT && (x->list != list || x->count != count)) {  // (what an older list did not have may be here)
        memset(x->e, 0, sizeof x->e);
        x->list = list, x->count = count;
    }
    __atomic_store_n(&x->e[fi_slot(x, crc)], (uint64_t)crc << 32 | (uint32_t)(at + 1), __ATOMIC_RELAXED);
}
