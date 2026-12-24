// The pouch a player had when they died, against the older save's their Game Over loaded (BOTW Seamless Coop,
// runtime/coop/seamless_deathbag.inc). Rules only: no game access, tested by tests/test_seamless_deathbag.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define BAG_MAX 420

typedef struct {
    char name[64];
    int32_t type, count, value;  // count: a stack's size (1 for equipment); value: durability
    uint32_t mod, modval;        // weapon bonus
} BagItem;

// Equipment has one entry each; everything else is counted by name.
static inline bool bag_equipment(const BagItem *i) {
    return strstr(i->name, "Arrow") == NULL && (!strncmp(i->name, "Weapon_", 7) || !strncmp(i->name, "Armor_", 6));
}
// Paid for hearts, stamina or pouch slots, which the older save has back: what it still holds of these stays.
static inline bool bag_currency(const char *name) {
    return !strcmp(name, "Obj_DungeonClearSeal") || !strcmp(name, "Obj_KorokNuts");
}
static inline bool bag_same(const BagItem *a, const BagItem *b) {
    return a->type == b->type && a->mod == b->mod && a->modval == b->modval && !strcmp(a->name, b->name);
}
static inline int32_t bag_total(const BagItem *l, int n, const char *name) {
    int32_t t = 0;
    for (int i = 0; i < n; i++)
        if (!strcmp(l[i].name, name)) t += l[i].count;
    return t;
}
static inline bool bag_first(const BagItem *l, int i) {
    for (int j = 0; j < i; j++)
        if (!strcmp(l[j].name, l[i].name)) return false;
    return true;
}
// want: at the death, have: after the load. add / del: what makes `have` the same again (at most wn / hn entries).
// A weapon both hold keeps the save's durability: it is the same one, not a second.
static inline void bag_diff(const BagItem *want, int wn, const BagItem *have, int hn, BagItem *add, int *an, BagItem *del,
                            int *dn) {
    bool wu[BAG_MAX] = {0}, hu[BAG_MAX] = {0};
    *an = *dn = 0;
    for (int exact = 1; exact >= 0; exact--)
        for (int i = 0; i < wn; i++) {
            if (wu[i] || !bag_equipment(&want[i])) continue;
            for (int j = 0; j < hn; j++) {
                if (hu[j] || !bag_same(&want[i], &have[j]) || (exact && want[i].value != have[j].value)) continue;
                wu[i] = hu[j] = true;
                break;
            }
        }
    for (int i = 0; i < wn; i++) {
        if (bag_equipment(&want[i])) {
            if (!wu[i]) add[(*an)++] = want[i];
        } else if (bag_first(want, i)) {
            int32_t d = bag_total(want, wn, want[i].name) - bag_total(have, hn, want[i].name);
            if (d > 0) add[*an] = want[i], add[(*an)++].count = d;
        }
    }
    for (int j = 0; j < hn; j++) {
        if (bag_equipment(&have[j])) {
            if (!hu[j]) del[(*dn)++] = have[j];
        } else if (bag_first(have, j) && !bag_currency(have[j].name)) {
            int32_t d = bag_total(have, hn, have[j].name) - bag_total(want, wn, have[j].name);
            if (d > 0) del[*dn] = have[j], del[(*dn)++].count = d;
        }
    }
}
