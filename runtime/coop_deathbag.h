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
// What a challenge puts aside: everything but the key items (Eventide, the Trial of the Sword: coop/seamless_trial.inc).
typedef struct { char name[64]; } BagKind;
static inline bool bag_taken_kind(const char *name) { return strncmp(name, "Obj_", 4) && strcmp(name, "PlayerStole2"); }
// Nearly all the kinds we carried are gone at one look. (A few can be in the set a challenge gives.)
static inline bool bag_put_aside(const BagKind *had, int hn, const BagKind *now, int nn) {
    int gone = 0;
    for (int i = 0; i < hn; i++) {
        int j = 0;
        while (j < nn && strcmp(had[i].name, now[j].name)) j++;
        gone += j == nn;
    }
    return hn > 0 && gone * 10 >= hn * 7;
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
// Orbs and Korok seeds paid for hearts, stamina and pouch slots. The older save has lost some of those again: what they
// cost comes back with the rest of the pouch. A purchase is lost when the save's level is below the one it brought.
#define BAG_PAID_MAX 64
typedef struct { int32_t amount, level; } BagPaid;
typedef struct {
    int32_t count, level;  // as last seen (count -1: not yet)
    int32_t drop;          // gone with no upgrade yet: the statue takes the orbs first
    uint64_t drop_ns;
} BagPaidSeen;
// each: the most one level costs (0: any). alone: the pouch is ours only, a drop waits a minute for its upgrade.
static inline void bag_paid_note(BagPaid *p, int *n, BagPaidSeen *s, int32_t count, int32_t level, int32_t each, bool alone,
                                 uint64_t now) {
    if (s->count >= 0) {
        // A heart sold back (the statue of Hateno): a save made after it is not one from before the purchase.
        for (int i = 0; i < *n && level < s->level; i++) p[i].level -= s->level - level;
        if (s->drop && now - s->drop_ns > 60000000000ull) s->drop = 0;
        int32_t gone = count < s->count ? s->count - count : 0;
        if (level > s->level) {
            gone += s->drop, s->drop = 0;
            if (each && gone > each * (level - s->level)) gone = each * (level - s->level);
            if (gone && *n == BAG_PAID_MAX) memmove(p, p + 1, sizeof *p * (size_t)(--*n));
            if (gone) p[(*n)++] = (BagPaid){gone, level};
        } else if (gone && alone) s->drop += gone, s->drop_ns = now;
    } else s->drop = 0;
    s->count = count, s->level = level;
}
static inline int32_t bag_paid_back(BagPaid *p, int *n, int32_t level) {
    int32_t back = 0;
    int w = 0;
    for (int i = 0; i < *n; i++) {
        if (p[i].level > level) back += p[i].amount;
        else p[w++] = p[i];
    }
    *n = w;
    return back;
}
// Where that goes. The shared settings bring back what the partners have, but only if one of them is here.
typedef enum { BAG_REFUND_OWN, BAG_REFUND_SHARED, BAG_REFUND_NONE } BagRefund;
static inline BagRefund bag_refund(bool shared_pouch, bool pouch_back, bool shared_upgrade, bool partner) {
    if (shared_upgrade && partner) return BAG_REFUND_NONE;  // (the upgrade itself comes back)
    if (!shared_pouch) return BAG_REFUND_OWN;
    return pouch_back ? BAG_REFUND_SHARED : BAG_REFUND_NONE;  // (alone: the pouch is the save's, from before the payment)
}
// Nobody uses up nearly every kind they carry, to the last one, between two saves: the copy is not our pouch, then.
// Nothing is taken for it.
static inline bool bag_doubtful(const BagItem *want, int wn, const BagItem *have, int hn) {
    int kinds = 0, gone = 0;
    for (int j = 0; j < hn; j++)
        if (bag_first(have, j)) kinds++, gone += bag_total(want, wn, have[j].name) == 0;
    return gone >= 5 && gone * 10 >= kinds * 7;
}
