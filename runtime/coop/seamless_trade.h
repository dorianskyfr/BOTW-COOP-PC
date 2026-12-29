// BOTW Seamless Coop: durable item trades (gap G6 of MIGRATION_AUDIT.md), game-independent part.
// Exercised by tests/test_seamless_trade.c (no game, no network).
//
// A trade moves one pouch entry (a weapon, bow or shield with its durability and bonus; or a stack of arrows or
// materials) from a giver to a receiver, both known by their durable ids (G7). Each side keeps its own ledger, an
// append-only file next to the playthrough's journal; a state only moves forward:
//   INTENT     the giver chose the item; it is still in its pouch
//   ESCROW     the item left the giver's pouch: the ledger holds it until the receiver has it
//   DELIVERED  the receiver's pouch has it (receiver: added; giver: the receiver said so)
//   REVERTED   the receiver refused (unknown item) or the trade was cancelled before delivery: back in
//              the giver's pouch
//   CANCELLED  stopped before the item left the giver (giver), or a cancel the receiver accepted (receiver: a later
//              offer of that trade is refused, so the item can never arrive twice)
//   DISPUTED   both may have it (a forced cancel with the receiver away): kept for an explicit decision
// Every message is idempotent: a repeated offer gets the recorded answer again, never a second item.
// Concepts from BOTW-COOP-mod tools/coop_ledger.py (same author); no exlaunch / GPL code.
#ifndef SEAMLESS_TRADE_H
#define SEAMLESS_TRADE_H

#include "../coop_onehit.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ST_ID_LEN 33
#define ST_ITEM_LEN 40
#define ST_MAX 65536  // defensive ceiling for untrusted journals, allocated on demand

enum { ST_NONE = 0, ST_INTENT, ST_ESCROW, ST_DELIVERED, ST_REVERTED, ST_CANCELLED, ST_DISPUTED };
enum { ST_GIVER = 0, ST_RECEIVER = 1 };

typedef struct {
    char tid[ST_ID_LEN];
    char giver[ST_ID_LEN], receiver[ST_ID_LEN];
    char item[ST_ITEM_LEN];
    int32_t type;          // PouchItemType: 0 sword, 1 bow, 2 arrow, 3 shield, 7 material
    int32_t count;         // stack size (1 for a weapon)
    int32_t value;         // durability (weapons), count (stacks)
    uint32_t mod, modval;  // weapon bonus: WeaponModifier bits and value
    uint8_t role, state;
    int64_t time;          // unix seconds of the last move
    long end;              // (memory only) where the line of the last move ends in the ledger file
} StTrade;

typedef struct {
    StTrade *t;
    int n, cap;
} StLedger;

// Zero-initialize before first use. Never evict a terminal ID: even a very old slot
// can cause a replay. Growing the index does not change any on-disk prefix offsets.
static bool st_reserve(StLedger *l, int count) {
    if (count <= l->cap) return true;
    if (count > ST_MAX) return false;
    int cap = l->cap ? l->cap : 32;
    while (cap < count) cap *= 2;
    StTrade *p = realloc(l->t, (size_t)cap * sizeof *p);
    if (!p) return false;
    l->t = p, l->cap = cap;
    return true;
}

static void st_free(StLedger *l) {
    free(l->t);
    *l = (StLedger){0};
}

static bool st_copy(StLedger *dst, const StLedger *src) {
    if (dst == src || !st_reserve(dst, src->n)) return false;
    if (src->n) memcpy(dst->t, src->t, (size_t)src->n * sizeof *src->t);
    dst->n = src->n;
    return true;
}

static const char *st_state_name(int s) {
    static const char *const n[] = {"NONE", "INTENT", "ESCROW", "DELIVERED", "REVERTED", "CANCELLED", "DISPUTED"};
    return s >= 0 && s <= ST_DISPUTED ? n[s] : "?";
}

static bool st_stackable(int type) { return type == 2 || type == 7; }

// An item left on the ground and picked up by another player (seamless_ground.h): the other side is nobody, and each side
// only keeps what its own saves need.
#define ST_NOBODY "ffffffffffffffffffffffffffffffff"
static bool st_ground(const StTrade *t) { return !strcmp(t->role == ST_GIVER ? t->receiver : t->giver, ST_NOBODY); }
// Two players can pick the same thing up at once and one gives it back: delivered and reverted may follow each other.
static bool st_ground_ok(int role, int from, int to) {
    if (from == to) return true;
    if (from == ST_NONE) return to == (role == ST_GIVER ? ST_ESCROW : ST_DELIVERED);
    return (from == ST_ESCROW || from == ST_DELIVERED || from == ST_REVERTED) && (to == ST_DELIVERED || to == ST_REVERTED);
}

// Which moves a side may make. Giver: INTENT -> ESCROW | CANCELLED; ESCROW -> DELIVERED | REVERTED | DISPUTED.
// Receiver: (new) -> DELIVERED | CANCELLED. A final state never moves again (a repeat of it is idempotent).
static bool st_move_ok(int role, int from, int to) {
    if (from == to) return true;
    if (role == ST_GIVER) {
        if (from == ST_NONE) return to == ST_INTENT;
        if (from == ST_INTENT) return to == ST_ESCROW || to == ST_CANCELLED;
        if (from == ST_ESCROW) return to == ST_DELIVERED || to == ST_REVERTED || to == ST_DISPUTED;
        return false;
    }
    return from == ST_NONE && (to == ST_DELIVERED || to == ST_CANCELLED);
}
static bool st_final(int s) { return s == ST_DELIVERED || s == ST_REVERTED || s == ST_CANCELLED || s == ST_DISPUTED; }

static int st_find(const StLedger *l, const char *tid) {
    for (int i = l->n - 1; i >= 0; i--)
        if (!strcmp(l->t[i].tid, tid)) return i;
    return -1;
}

static bool st_name_ok(const char *s) {
    size_t n = 0;
    for (; s[n]; n++)
        if (n >= ST_ITEM_LEN - 1 || !((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= 'A' && s[n] <= 'Z') ||
                                     (s[n] >= '0' && s[n] <= '9') || s[n] == '_'))
            return false;
    return n > 0;
}
static bool st_id_ok(const char *s) {
    int n = 0;
    for (; s[n]; n++)
        if (n >= 32 || !((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'f'))) return false;
    return n == 32;
}
// Only accept pouch families handled by this protocol. The runtime must still check
// the exact actor against the local item database before granting it.
static bool st_family_ok(const StTrade *t) {
    const char *s = t->item;
    if (!strcmp(s, "Weapon_Sword_070") || !strcmp(s, "Weapon_Bow_071") || onehit_sword(s)) return false;
    switch (t->type) {
        case 0: return !strncmp(s, "Weapon_Sword_", 13) || !strncmp(s, "Weapon_Lsword_", 14) ||
                       !strncmp(s, "Weapon_Spear_", 13);
        case 1: return !strncmp(s, "Weapon_Bow_", 11);
        case 2: return !strcmp(s, "NormalArrow") || !strcmp(s, "FireArrow") || !strcmp(s, "IceArrow") ||
                       !strcmp(s, "ElectricArrow") || !strcmp(s, "BombArrow_A") || !strcmp(s, "AncientArrow");
        case 3: return !strncmp(s, "Weapon_Shield_", 14);
        case 7: return (!strncmp(s, "Item_", 5) && strncmp(s, "Item_Cook_", 10)) ||
                       !strncmp(s, "Animal_Insect_", 14) || !strcmp(s, "BeeHome");
        default: return false;
    }
}
static bool st_trade_ok(const StTrade *t) {
    return st_id_ok(t->tid) && st_id_ok(t->giver) && st_id_ok(t->receiver) && strcmp(t->giver, t->receiver) &&
           st_name_ok(t->item) && st_family_ok(t) && t->count >= 1 && t->count <= 999 &&
           (st_stackable(t->type) ? t->value == t->count && !t->mod && !t->modval : t->count == 1 && t->value >= 0 && t->value <= 1000000) &&
           t->role <= ST_RECEIVER;
}

static bool st_same(const StTrade *e, const StTrade *t) {
    return e->role == t->role && e->type == t->type && e->count == t->count &&
           !strcmp(e->tid, t->tid) && !strcmp(e->giver, t->giver) && !strcmp(e->receiver, t->receiver) &&
           !strcmp(e->item, t->item) && e->value == t->value && e->mod == t->mod && e->modval == t->modval;
}

// Records a move. Returns 1 moved, 0 repeat (same state: nothing to do), -1 refused (illegal move or bad trade).
// A new trade takes the fields of `t`; a known one keeps its item fields (a message cannot change the item).
static int st_apply(StLedger *l, const StTrade *t, int to, int64_t now) {
    if (now < 0 || !st_trade_ok(t) || to <= ST_NONE || to > ST_DISPUTED) return -1;
    int k = st_find(l, t->tid);
    if (k < 0) {
        if (!(st_ground(t) ? st_ground_ok(t->role, ST_NONE, to) : st_move_ok(t->role, ST_NONE, to)) || !st_reserve(l, l->n + 1)) return -1;
        k = l->n++;
        l->t[k] = *t;
        l->t[k].state = (uint8_t)to, l->t[k].time = now;
        return 1;
    }
    StTrade *e = &l->t[k];
    if (!st_same(e, t)) return -1;
    if (e->state == to) return 0;
    if (!(st_ground(e) ? st_ground_ok(e->role, e->state, to) : st_move_ok(e->role, e->state, to))) return -1;
    e->state = (uint8_t)to, e->time = now;
    return 1;
}

// Canonical on-disk records. Only committed changes are appended, never retries.
#define ST_LINE 256
static int st_format(const StTrade *t, char *out, size_t cap) {
    return snprintf(out, cap, "%s\t%u\t%s\t%s\t%s\t%s\t%d\t%d\t%d\t%u\t%u\t%lld\n", t->tid, (unsigned)t->role,
                    st_state_name(t->state), t->giver, t->receiver, t->item, (int)t->type, (int)t->count,
                    (int)t->value, (unsigned)t->mod, (unsigned)t->modval, (long long)t->time);
}

static bool st_parse(const char *line, StTrade *t) {
    char state[16], canonical[ST_LINE];
    unsigned role;
    unsigned long long mod, modval, tm;
    memset(t, 0, sizeof *t);
    // Widths bound every numeric conversion before narrowing. Reject signs, padding,
    // extra fields and torn final records by comparing with the canonical encoding.
    if (sscanf(line, "%32[^\t]\t%1u\t%15[^\t]\t%32[^\t]\t%32[^\t]\t%39[^\t]\t%1d\t%3d\t%7d\t%10llu\t%10llu\t%19llu",
               t->tid, &role, state, t->giver, t->receiver, t->item, &t->type, &t->count, &t->value,
               &mod, &modval, &tm) != 12 || mod > UINT32_MAX || modval > UINT32_MAX || tm > INT64_MAX)
        return false;
    t->role = (uint8_t)role, t->mod = (uint32_t)mod, t->modval = (uint32_t)modval, t->time = (int64_t)tm;
    for (int i = ST_INTENT; i <= ST_DISPUTED; i++)
        if (!strcmp(state, st_state_name(i))) t->state = (uint8_t)i;
    return t->state && st_trade_ok(t) && st_format(t, canonical, sizeof canonical) < ST_LINE &&
           !strcmp(line, canonical);
}

static bool st_replay(StLedger *l, const char *line) {
    StTrade t;
    return st_parse(line, &t) && st_apply(l, &t, t.state, t.time) == 1;
}

// Net change to this profile's pouch since the beginning of a trade, in whole entries.
// The delivery ACK does not debit again. A refund reverses a previously saved debit.
static int st_balance(const StTrade *t) {
    if (t->role == ST_RECEIVER) return t->state == ST_DELIVERED;
    return -(t->state == ST_ESCROW || t->state == ST_DELIVERED || t->state == ST_DISPUTED);
}

// 'saved' must be the verified journal prefix for the particular loaded save.
// Unknown coverage must stop reconciliation, never default to an empty prefix.
// delta: in units (5 apples: 5; a weapon: 1).
static bool st_reload_plan(const StLedger *current, const StLedger *saved, int32_t delta[ST_MAX]) {
    if (!saved || saved->n > current->n) return false;
    for (int i = 0; i < saved->n; i++)
        if (!st_same(&current->t[i], &saved->t[i])) return false;
    for (int i = 0; i < current->n; i++)
        delta[i] = (st_balance(&current->t[i]) - (i < saved->n ? st_balance(&saved->t[i]) : 0)) * current->t[i].count;
    return true;
}

#endif
