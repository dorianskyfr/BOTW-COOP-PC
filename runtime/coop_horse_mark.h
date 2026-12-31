// The partners' registered horses: name, owner, place (runtime/coop/seamless_horsemap.inc writes, ui/menu.mm draws).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COOP_HORSE_NAME 64
typedef struct {
    int pid, tint;
    float pos[3];            // in the world (the map uses x and z)
    bool ridden, label;      // label: also shown in the world, at sx, sy (0..1 of the 3D picture)
    float sx, sy, dist, aspect;
    char name[COOP_HORSE_NAME], owner[32];
} CoopHorseMark;
int coop_horse_marks(CoopHorseMark *out, int max);  // out NULL: only how many

// On the network. out: a horse is out of the stable (0: none, in the stable, or dead: the marker goes).
typedef struct {
    uint8_t out, ridden;
    uint16_t pad;
    float pos[3];
    char name[COOP_HORSE_NAME];
} CoopHorseTag;

// A name as the game keeps it: UTF-8, ended, no control character, nothing cut in the middle of a letter.
static inline bool coop_horse_name_ok(const char *s, size_t cap) {
    size_t i = 0;
    while (i < cap && s[i]) {
        unsigned char c = (unsigned char)s[i++];
        int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
        if (more < 0 || c < 0x20 || c == 0x7f) return false;
        for (; more; more--, i++) if (i >= cap || ((unsigned char)s[i] & 0xc0) != 0x80) return false;
    }
    return i > 0 && i < cap;
}
static inline bool coop_horse_tag_ok(const CoopHorseTag *t) {
    if (t->out > 1 || t->ridden > 1) return false;
    if (!t->out) return true;
    for (int i = 0; i < 3; i++) if (!(t->pos[i] > -20000.0f && t->pos[i] < 20000.0f)) return false;
    return coop_horse_name_ok(t->name, sizeof t->name);
}

#ifdef __cplusplus
}
#endif
