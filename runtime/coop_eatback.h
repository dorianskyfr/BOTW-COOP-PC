// What was eaten since the last save (BOTW Seamless Coop, EATBACK). Rules only, tested by tests/test_seamless_eatback.c.
//
// Real game of two players, 2026-12-28: after a death the save's pouch comes back with the meals eaten since; DEATHBAG
// took them away again two seconds after Link stood up ("0 dishes back, 1 eaten since the save taken", twice), and the game
// alone never does that: a player sees a cooked dish vanish. What was eaten comes back with the save's hearts, as in
// the game. What was given to a partner, sold or thrown stays gone: it would exist twice.
#pragma once
#include "coop_deathbag.h"

static inline bool bag_edible(const char *name) {
    if (!strncmp(name, "dish:", 5) || !strcmp(name, "Animal_Insect_F")) return true;
    return !strncmp(name, "Item_", 5) && strncmp(name, "Item_Enemy_", 11) && strncmp(name, "Item_Ore_", 9);
}
static inline void bag_count_add(BagItem *l, int *n, const char *name, int32_t count) {
    int i = 0;
    while (i < *n && strcmp(l[i].name, name)) i++;
    if (i == BAG_MAX) return;
    if (i == *n) l[i] = (BagItem){.count = 0}, strncpy(l[i].name, name, sizeof l[i].name - 1), (*n)++;
    l[i].count += count;
}
// Two looks at the pouch, `uses` meals between them (the menu's Link ate that many times): what went is what was eaten.
static inline void bag_ate_note(BagItem *ate, int *an, const BagItem *prev, int pn, const BagItem *now, int nn, int uses) {
    for (int i = 0; i < pn && uses > 0; i++) {
        if (!bag_edible(prev[i].name) || !bag_first(prev, i)) continue;
        int32_t d = bag_total(prev, pn, prev[i].name) - bag_total(now, nn, prev[i].name);
        if (d > uses) d = uses;
        if (d > 0) bag_count_add(ate, an, prev[i].name, d), uses -= d;
    }
}
// How many of `count` to take away are left alone, being eaten ones.
static inline int32_t bag_ate_keep(BagItem *ate, int an, const char *name, int32_t count) {
    for (int i = 0; i < an; i++) {
        if (strcmp(ate[i].name, name)) continue;
        int32_t k = ate[i].count < count ? ate[i].count : count;
        ate[i].count -= k;
        return k;
    }
    return 0;
}
// Eaten between the load and the moment the pouch is put right: not given back.
static inline int32_t bag_gone_since(const BagItem *loaded, int ln, const BagItem *now, int nn, const char *name) {
    int32_t d = bag_edible(name) ? bag_total(loaded, ln, name) - bag_total(now, nn, name) : 0;
    return d > 0 ? d : 0;
}
