// Seamless (MAPNAME): the game-data flag of a placed enemy the game made stronger. As the adventure goes on the game places
// a blue Bokoblin where the map has a red one: the actor is Enemy_Bokoblin_Middle, but its flag keeps the map's name,
// MainField_Enemy_Bokoblin_Junior_<HashId> (seen in three games, 2026-12-27). Pure rules, tests/test_seamless_mapname.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Does the map's own name stand for this actor's flag? Only an enemy, the same placed object, under another name.
static inline bool map_name_differs(const char *shown, uint32_t hash, const char *placed, uint32_t placed_hash) {
    return hash && hash == placed_hash && shown && placed && !strncmp(shown, "Enemy_", 6) &&
           !strncmp(placed, "Enemy_", 6) && strcmp(shown, placed);
}
// Is a flag's actor name (from another player) this actor? The same name, or an enemy with another strength here.
static inline bool map_name_may_match(const char *flag_actor, const char *shown, bool on) {
    return !strcmp(flag_actor, shown) ||
           (on && !strncmp(flag_actor, "Enemy_", 6) && !strncmp(shown, "Enemy_", 6));
}
static inline bool map_flag_make(char *out, size_t cap, const char *name, uint32_t hash) {
    int n = snprintf(out, cap, "MainField_%s_%u", name, hash);
    return n > 0 && n < (int)cap;
}
