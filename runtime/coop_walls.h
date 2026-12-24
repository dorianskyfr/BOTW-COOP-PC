// The cracked walls broken in a shrine while somebody is still in it (BOTW Seamless Coop,
// runtime/coop/seamless_walls.inc). Rules only: no game access, tested by tests/test_seamless_walls.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WALLS_VER 1
#define WALLS_MAX 96
#define WALLS_WIRE 26

typedef struct {
    uint32_t hash[WALLS_MAX];
    int n, next;  // next: where the next packet starts
} WallSet;

typedef struct {
    uint8_t ver, n;
    uint16_t pad;
    uint32_t area;
    uint32_t hash[WALLS_WIRE];
} WallWire;
_Static_assert(sizeof(WallWire) == 112, "fits one event");

static inline bool walls_has(const WallSet *s, uint32_t h) {
    for (int i = 0; i < s->n; i++)
        if (s->hash[i] == h) return true;
    return false;
}
static inline bool walls_add(WallSet *s, uint32_t h) {
    if (!h || s->n >= WALLS_MAX || walls_has(s, h)) return false;
    s->hash[s->n++] = h;
    return true;
}
// The next part of the list (all of it over a few packets); false: nothing to tell.
static inline bool walls_pack(WallSet *s, uint32_t area, WallWire *w) {
    if (!s->n || !area) return false;
    memset(w, 0, sizeof *w);
    w->ver = WALLS_VER, w->area = area;
    if (s->next >= s->n) s->next = 0;
    while (w->n < WALLS_WIRE && s->next < s->n) w->hash[w->n++] = s->hash[s->next++];
    return true;
}
static inline bool walls_wire_ok(const WallWire *w, int len, uint32_t area) {
    return len == (int)sizeof *w && w->ver == WALLS_VER && w->n && w->n <= WALLS_WIRE && area && w->area == area;
}
