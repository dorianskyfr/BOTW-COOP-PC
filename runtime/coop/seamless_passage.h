// BOTW Seamless Coop (PASSAGES): which broken walls, melted ice, blue lanterns and malice eyes are told to everyone, at any
// distance. Plain C, no game: tests/test_seamless_passage.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// KEEP: once open it stays open in the game's own save (its flag has no reset): in the adventure's journal.
// LAMP: a blue flame lantern, the same, but it stays there and burns.
// EYE: a malice eye. It comes back with the blood moon: told to who is there, never kept in the journal.
enum { PASS_NONE, PASS_KEEP, PASS_LAMP, PASS_EYE };
static inline int pass_name(const char *n) {
    if (!strncmp(n, "TwnObj_GanonGrudgeSolid_Eyeball_", 32)) return PASS_EYE;
    if (!strncmp(n, "TwnObj_AncientCandlePoleRoofOff_", 32)) return PASS_LAMP;
    static const char *const keep[] = {"WallCrack", "DgnObj_WallCrack", "IceWall", "FldObj_BreakableRockDeathMT",
                                       "TwnObj_HyruleCastleObject_Wallcrack_Before", "TwnObj_HyruleCity_Tower_WallCrack"};
    for (size_t i = 0; i < sizeof keep / sizeof *keep; i++)
        if (!strncmp(n, keep[i], strlen(keep[i]))) return PASS_KEEP;
    return !strcmp(n, "BreakableRock") || !strcmp(n, "Obj_ThunderRock") ? PASS_KEEP : PASS_NONE;
}
// The maps whose flags count: the overworld, and the Divine Beasts and Ganon's place. The trials' maps start anew each time.
static inline const char *pass_map(const char *area) {
    if (!strncmp(area, "MainFieldDungeon", 16)) return "MainFieldDungeon";
    return !strcmp(area, "MainField") ? "MainField" : NULL;
}
static inline bool pass_flag_make(char *out, size_t cap, const char *map, const char *name, uint32_t hash) {
    int n = map && hash ? snprintf(out, cap, "%s_%s_%u", map, name, hash) : -1;
    return n > 0 && n < (int)cap;
}
// A flag's kind, its map object's number and its map (all from the name).
static inline int pass_flag(const char *f, uint32_t *hash, const char **map) {
    const char *m = !strncmp(f, "MainFieldDungeon_", 17) ? "MainFieldDungeon" : !strncmp(f, "MainField_", 10) ? "MainField" : NULL;
    if (!m) return PASS_NONE;
    const char *n = f + strlen(m) + 1, *u = strrchr(n, '_');
    char name[72];
    if (!u || u == n || u - n >= (int)sizeof name || !u[1] || strspn(u + 1, "0123456789") != strlen(u + 1)) return PASS_NONE;
    unsigned long long h = strtoull(u + 1, NULL, 10);
    if (!h || h > 0xffffffffu) return PASS_NONE;
    memcpy(name, n, (size_t)(u - n)), name[u - n] = 0;
    if (hash) *hash = (uint32_t)h;
    if (map) *map = m;
    return pass_name(name);
}

// The eyes destroyed since the last blood moon, by any player: told again to who joins, and to our own game after a load.
#define PASS_EYES 64
#define PASS_FLAG_LEN 84
typedef struct { char f[PASS_EYES][PASS_FLAG_LEN]; int n; } PassEyes;
static inline bool pass_eye_add(PassEyes *l, const char *flag) {
    for (int i = 0; i < l->n; i++) if (!strcmp(l->f[i], flag)) return false;
    if (l->n == PASS_EYES || strlen(flag) >= PASS_FLAG_LEN) return false;
    snprintf(l->f[l->n++], PASS_FLAG_LEN, "%s", flag);
    return true;
}
typedef struct { char flag[PASS_FLAG_LEN]; } PassWire;
static inline bool pass_wire_ok(const PassWire *w, size_t len) {
    return len == sizeof *w && memchr(w->flag, 0, sizeof w->flag) && pass_flag(w->flag, NULL, NULL) == PASS_EYE;
}
