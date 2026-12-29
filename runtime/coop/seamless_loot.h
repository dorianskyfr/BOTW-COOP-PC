// BOTW Seamless Coop (LOOTSHARE): the register of what the players took from the enemies, classic co-op. Plain C, no game:
// tests/test_seamless_loot.c.
//
// One record per thing taken: which enemy, which of its lives (it comes back with a blood moon), which item and the how many-th
// of that name. Two games that made the same enemy's loot give it the same name, so whoever takes it, and however often the
// record comes, each player has it once. The register as it was when a save was written is kept beside that save: a game that
// comes back from it is given what the save lacks, and nothing the save already has.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SL_MAX 1024     // (the oldest go first)
#define SL_NAME 40
#define SL_WHO 8        // players a record can name
enum { SL_KNOWN = 1, SL_PENDING, SL_HAVE };  // not for us (we were not in this game yet); still to be put in our bag; in it
typedef struct {
    uint32_t foe;
    uint8_t life, ord, kind, state;  // life: 1 the first; kind: the arrows' (1.., 0: the item's own name); state: SL_*
    uint8_t alive;                   // taken off an enemy that still stood
    int32_t count, value;            // value: a weapon's durability (0: not known)
    uint32_t mod, modval;            // its bonus
    uint32_t who[SL_WHO];            // the players it is for (a tag of their durable id, 0: none)
    char name[SL_NAME];
} SlRec;
typedef struct { SlRec r[SL_MAX]; int n; } SlBook;

static bool sl_name_ok(const char *s) {
    size_t n = 0;
    for (; n < SL_NAME && s[n]; n++)
        if (!((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= 'A' && s[n] <= 'Z') || (s[n] >= '0' && s[n] <= '9') || s[n] == '_')) return false;
    return n > 0 && n < SL_NAME && (!strncmp(s, "Item_", 5) || !strncmp(s, "Weapon_", 7) || !strncmp(s, "Obj_", 4) ||
                                    !strncmp(s, "Animal_Insect_", 14) || !strcmp(s, "BeeHome"));
}
static bool sl_ok(const SlRec *r) {
    return r->foe && r->life && r->kind <= 6 && r->count > 0 && r->count <= 99 && r->value >= 0 && r->value <= 1000000 && sl_name_ok(r->name) &&
           (strncmp(r->name, "Weapon_", 7) ? !r->mod && !r->modval && !r->value : r->count == 1 && !r->kind);
}
static int sl_find(const SlBook *b, uint32_t foe, int life, const char *name, int ord) {
    for (int i = b->n - 1; i >= 0; i--)
        if (b->r[i].foe == foe && b->r[i].life == life && b->r[i].ord == ord && !strcmp(b->r[i].name, name)) return i;
    return -1;
}
// The life an enemy just set up here is in: the one after the last whose loot was taken, or that same one when only a weapon
// had been knocked out of its hands.
static int sl_life(const SlBook *b, uint32_t foe) {
    int top = 0;
    bool died = false;
    for (int i = 0; i < b->n; i++) {
        if (b->r[i].foe != foe || b->r[i].life < top) continue;
        if (b->r[i].life > top) top = b->r[i].life, died = false;
        died |= !b->r[i].alive;
    }
    return top == 0 ? 1 : died && top < 255 ? top + 1 : top;
}
static bool sl_for(const SlRec *r, uint32_t me) {
    for (int k = 0; me && k < SL_WHO; k++) if (r->who[k] == me) return true;
    return false;
}
static SlRec *sl_put(SlBook *b, const SlRec *r) {
    if (b->n == SL_MAX) {  // the oldest one that owes us nothing
        int o = 0;
        while (o < b->n - 1 && b->r[o].state == SL_PENDING) o++;
        memmove(&b->r[o], &b->r[o + 1], (size_t)(b->n - 1 - o) * sizeof b->r[0]), b->n--;
    }
    b->r[b->n] = *r;
    return &b->r[b->n++];
}
// A record from a partner. 1: new, to be given to us; 2: new, only known; 0: we have it already, or not a record.
static int sl_take(SlBook *b, const SlRec *in, uint32_t me) {
    if (!sl_ok(in)) return 0;
    int i = sl_find(b, in->foe, in->life, in->name, in->ord);
    if (i >= 0) return 0;
    SlRec r = *in;
    r.state = sl_for(in, me) ? SL_PENDING : SL_KNOWN;
    sl_put(b, &r);
    return r.state == SL_PENDING ? 1 : 2;
}
// What we took ourselves. false: the register had it already (its copy for us, if still on its way, is this one).
static bool sl_mine(SlBook *b, const SlRec *in) {
    if (!sl_ok(in)) return false;
    int i = sl_find(b, in->foe, in->life, in->name, in->ord);
    if (i >= 0) { b->r[i].state = SL_HAVE; return false; }
    sl_put(b, in)->state = SL_HAVE;
    return true;
}
// The register beside a save, one record a line, closed by a line that says how many.
static int sl_line(const SlRec *r, char *out, size_t cap) {
    int n = snprintf(out, cap, "%08x %u %u %u %u %u %d %d %x %x", r->foe, r->life, r->ord, r->kind, r->state, r->alive, r->count, r->value,
                     r->mod, r->modval);
    for (int k = 0; k < SL_WHO; k++) n += snprintf(out + n, cap - (size_t)n, " %x", r->who[k]);
    return n + snprintf(out + n, cap - (size_t)n, " %s\n", r->name);
}
static bool sl_parse(const char *s, SlRec *r) {
    unsigned v[8], w[SL_WHO];
    char name[SL_NAME + 1];
    memset(r, 0, sizeof *r);
    if (sscanf(s, "%x %u %u %u %u %u %d %d %x %x %x %x %x %x %x %x %x %x %40s", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &r->count, &r->value,
               &v[6], &v[7], &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6], &w[7], name) != 19 ||
        v[1] > 255 || v[2] > 255 || v[3] > 6 || v[4] < SL_KNOWN || v[4] > SL_HAVE || v[5] > 1 || strlen(name) >= SL_NAME) return false;
    r->foe = v[0], r->life = (uint8_t)v[1], r->ord = (uint8_t)v[2], r->kind = (uint8_t)v[3], r->state = (uint8_t)v[4], r->alive = (uint8_t)v[5];
    r->mod = v[6], r->modval = v[7];
    for (int k = 0; k < SL_WHO; k++) r->who[k] = w[k];
    strcpy(r->name, name);
    return sl_ok(r);
}
// Adds a save's register to b: what the save has is in our bag, whatever a partner's record said meanwhile. -1: not whole.
static int sl_read(SlBook *b, const char *text) {
    int n = 0, end = -1;
    for (const char *p = text; *p; p += strcspn(p, "\n"), p += *p == '\n')
        if (!strncmp(p, "end ", 4)) sscanf(p, "end %d", &end); else n++;
    if (end != n) return -1;
    for (const char *p = text; *p && strncmp(p, "end ", 4); p += strcspn(p, "\n"), p += *p == '\n') {
        SlRec r;
        if (!sl_parse(p, &r)) continue;
        int i = sl_find(b, r.foe, r.life, r.name, r.ord);
        if (i >= 0) { if (r.state == SL_HAVE) b->r[i].state = SL_HAVE; }
        else sl_put(b, &r);
    }
    return n;
}
