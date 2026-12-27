// Shared inventory: who is behind the group, and what the group tells them (BOTW Seamless Coop,
// runtime/coop/seamless_onepouch.inc). Rules only: no game access, tested by tests/test_seamless_onepouch.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// COOP_SINV_GROUP messages (CoopSharedInv.orb_delta). Everybody says who they are (HERE) before anything of their pouch:
// name is their player id and the tag of their pouch, 16 hex digits each; delta: OP_ASK (say yours too), OP_OWN (played on alone for a while),
// OP_ANS (an answer to OP_ASK). The tag stays while the pouch goes on (a lost connection too) and changes when a save
// replaced it. BEHIND: the player of that tag was here with another one, for everybody who did not know them (it goes
// before the answer). BEGIN .. END: the group's list for the tag it names; DONE: that tag has it; AGAIN: it did not come through.
enum { OP_BEGIN = 1, OP_ITEM, OP_RUPEES, OP_END, OP_HERE, OP_DONE, OP_AGAIN, OP_BEHIND };
enum { OP_ASK = 1, OP_OWN = 2, OP_ANS = 4 };
#define SP_DONE_POS 1.0e9f  // EV_WORLD pos[0]: done in this session, for a player who comes in (no item with it)

static inline bool op_hex(const char *s, int from, uint64_t *out) {
    uint64_t v = 0;
    for (int i = from; i < from + 16; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;  // (the end too)
        v = v << 4 | (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    *out = v;
    return true;
}
static inline uint64_t op_id(const char *uid) {
    uint64_t h = 14695981039346656037ull;
    for (; *uid; uid++) h = (h ^ (uint8_t)*uid) * 1099511628211ull;
    return h;
}
// Everything but ITEM (checked as any item).
static inline bool op_msg_ok(int what, const char *name, size_t cap, int32_t delta) {
    uint64_t v;
    size_t len = strnlen(name, cap);
    if (what == OP_HERE) return len == 32 && op_hex(name, 0, &v) && op_hex(name, 16, &v) && delta >= 0 && delta <= (OP_ASK | OP_OWN | OP_ANS);
    if (what == OP_BEGIN) return len == 16 && op_hex(name, 0, &v) && delta >= 0 && delta <= 999;
    if (what == OP_DONE || what == OP_AGAIN || what == OP_BEHIND) return len == 16 && op_hex(name, 0, &v) && delta == 0;
    return len == 0 && delta >= 0 && ((what == OP_RUPEES && delta <= 999999) || (what == OP_END && delta <= 999));
}

#define OP_SEEN_MAX 32
#define OP_AWAY_NS 600000000000ull  // away for longer: they may have played on, their pouch counts too
typedef struct {
    int n, next;
    struct { uint64_t id, tag, heard_ns; bool behind; } e[OP_SEEN_MAX];  // behind: until they have the group's list
} OpSeen;
// true: this player was here with another pouch: they start from a save, behind the group.
static inline bool op_seen_back(OpSeen *s, uint64_t id, uint64_t tag, uint64_t now) {
    for (int i = 0; i < s->n; i++)
        if (s->e[i].id == id) {
            bool away = now - s->e[i].heard_ns >= OP_AWAY_NS;
            s->e[i].behind = !away && (s->e[i].behind || s->e[i].tag != tag);  // (the same tag again: the list had not come yet)
            s->e[i].tag = tag, s->e[i].heard_ns = now;
            return s->e[i].behind;
        }
    int k = s->n < OP_SEEN_MAX ? s->n++ : s->next++ % OP_SEEN_MAX;
    s->e[k].id = id, s->e[k].tag = tag, s->e[k].heard_ns = now, s->e[k].behind = false;
    return false;
}
static inline void op_seen_set(OpSeen *s, uint64_t id, bool behind) {
    for (int i = 0; i < s->n; i++)
        if (s->e[i].id == id) s->e[i].behind = behind;
}
static inline void op_seen_heard(OpSeen *s, uint64_t id, uint64_t now) {
    for (int i = 0; i < s->n; i++)
        if (s->e[i].id == id) s->e[i].heard_ns = now;
}
// What gives its thing once in a session: chests, Koroks, weapons lying about (until the blood moon: gate.inc).
static inline bool op_flag(const char *flag) {
    return strstr(flag, "_TBox_") || strstr(flag, "_Npc_HiddenKorok") || !strncmp(flag, "MainField_Weapon_", 17);
}
static inline bool op_item_ok(const char *name, int32_t count) { return name[0] && strlen(name) < 48 && count >= 1 && count <= 999; }
