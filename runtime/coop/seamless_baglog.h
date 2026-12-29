// What we did to the things we share, numbered, so that a player who was away gets exactly what they missed.
// BOTW Seamless Coop, BAGLOG. Rules only, no game access: tests/test_seamless_baglog.c. The rest: seamless_baglog.inc.
//
// Each game numbers its own changes 1, 2, 3... and keeps the last BL_LOG of them. Each game also knows, for every other
// pouch it has met (its tag), the highest number seen and which ones below it are missing. Whatever was lost is asked for
// again, and what comes twice is known by its number.
#pragma once
#include "../coop_net.h"
#include <string.h>
#define COOP_EV_SEAMLESS_BAGLOG 217
#define BL_LOG 4096   // changes kept (a power of two)
#define BL_DATA 68    // the biggest change (CoopSharedDish)
#define BL_PEERS 16   // pouches known
enum {
    BL_LAST = 1,  // tag: ours, a: our newest number (0: none yet). flags BL_ASKS: say yours too
    BL_WANT,      // tag: the other's, a: the first one we miss (their newest + 1: none)
    BL_ITEM,      // tag: ours, a: its number, then the change itself. flags BL_AGAIN: asked for
    BL_GONE,      // tag: ours, a: nothing before this number will come any more
};
enum { BL_ASKS = 1, BL_AGAIN = 2 };
typedef struct {
    uint64_t tag;
    uint32_t a;
    uint8_t what, flags, type, len;  // ITEM: the event the change is (COOP_EV_SHAREDINV or _DISH) and its size
    uint8_t data[BL_DATA];           // (only `len` bytes are sent)
} CoopBagLog;
#define BL_HEAD ((int)offsetof(CoopBagLog, data))
_Static_assert(sizeof(CoopBagLog) <= COOP_EVENT_DATA && sizeof(CoopSharedDish) <= BL_DATA && sizeof(CoopSharedInv) <= BL_DATA, "bag log layout");

// The change itself is checked by the event it is (sharedinv_ev). false: not one of ours.
static bool bl_msg_ok(const void *data, int size, CoopBagLog *m) {
    if (size < BL_HEAD || size > (int)sizeof *m) return false;
    memset(m, 0, sizeof *m);
    memcpy(m, data, (size_t)size);
    if (m->a > 0x7fffffffu) return false;
    if (!m->tag || m->len != size - BL_HEAD || (m->flags & ~(BL_ASKS | BL_AGAIN))) return false;
    if (m->what == BL_LAST) return !m->len;
    if (m->what == BL_WANT || m->what == BL_GONE) return !m->len && m->a;
    if (m->what != BL_ITEM || !m->a) return false;
    if (m->type == COOP_EV_SHAREDINV_DISH) return m->len == sizeof(CoopSharedDish) && m->data[0] != COOP_SDISH_FLOOR;
    return m->type == COOP_EV_SHAREDINV && m->len == sizeof(CoopSharedInv) &&
           (m->data[0] == COOP_SINV_ITEM || m->data[0] == COOP_SINV_RUPEE_DELTA || m->data[0] == COOP_SINV_PROG || m->data[0] == COOP_SINV_POUCH);
}

// ---- ours
struct BlOut { uint8_t type, len, data[BL_DATA]; };
struct BlLog {
    uint32_t last;  // the newest number (0: none)
    uint32_t told;  // somebody heard of the numbers up to this one: those stay as they are
    struct BlOut it[BL_LOG];
};
static struct BlOut *bl_at(struct BlLog *l, uint32_t n) { return &l->it[n % BL_LOG]; }
// (one less than there is room for: bl_fold gives back the newest place, which the oldest change had)
static uint32_t bl_first(const struct BlLog *l) { return l->last >= BL_LOG ? l->last - BL_LOG + 2 : 1; }
static uint32_t bl_add(struct BlLog *l, uint8_t type, const void *data, int len) {
    struct BlOut *o = bl_at(l, ++l->last);
    memset(o, 0, sizeof *o);
    o->type = type, o->len = (uint8_t)len;
    memcpy(o->data, data, (size_t)len);
    return l->last;
}
static bool bl_sums(const struct BlOut *o, CoopSharedInv *e) {  // a count of plain things (each weapon has its own bonus)
    if (o->type != COOP_EV_SHAREDINV) return false;
    memcpy(e, o->data, sizeof *e);
    return e->kind == COOP_SINV_RUPEE_DELTA || (e->kind == COOP_SINV_ITEM && strncmp(e->name, "Weapon_", 7));
}
// Nobody heard the newest one: put it together with an earlier one of the same thing nobody heard either, so a long time
// alone stays short.
static void bl_fold(struct BlLog *l) {
    CoopSharedInv n, e;
    if (l->last <= l->told || !bl_sums(bl_at(l, l->last), &n)) return;
    for (uint32_t i = l->last - 1; i > l->told && i >= bl_first(l); i--) {
        if (!bl_sums(bl_at(l, i), &e) || e.kind != n.kind || strcmp(e.name, n.name)) continue;
        if (e.delta + n.delta > 999 || e.delta + n.delta < -999) return;
        e.delta += n.delta;  // (0 is kept: a number that changes nothing)
        memcpy(bl_at(l, i)->data, &e, sizeof e);
        l->last--;
        return;
    }
}
static bool bl_void(const CoopBagLog *m) {
    CoopSharedInv e;
    if (m->type != COOP_EV_SHAREDINV) return false;
    memcpy(&e, m->data, sizeof e);
    return !e.delta && (e.kind == COOP_SINV_ITEM || e.kind == COOP_SINV_RUPEE_DELTA);
}

// ---- theirs
struct BlPeer {
    uint64_t tag, heard_ns, ask_ns;
    uint32_t top;        // the highest number seen
    int missing, slot, tries;
    uint8_t miss[BL_LOG / 8];  // for the numbers top - BL_LOG + 1 .. top
};
struct BlPeers { struct BlPeer p[BL_PEERS]; };
static struct BlPeer *bl_peer(struct BlPeers *s, uint64_t tag, bool add, uint64_t now) {
    struct BlPeer *old = &s->p[0];
    for (int i = 0; i < BL_PEERS; i++) {
        if (s->p[i].tag == tag) { s->p[i].heard_ns = now; return &s->p[i]; }
        if (s->p[i].heard_ns < old->heard_ns) old = &s->p[i];
    }
    if (!add) return NULL;
    memset(old, 0, sizeof *old);
    old->tag = tag, old->heard_ns = now;
    return old;
}
static bool bl_missed(const struct BlPeer *p, uint32_t n) { return p->miss[n % BL_LOG / 8] >> (n % 8) & 1; }
static void bl_mark(struct BlPeer *p, uint32_t n, bool miss) {
    uint8_t *b = &p->miss[n % BL_LOG / 8], bit = (uint8_t)(1u << (n % 8));
    if (*b & bit) p->missing--;
    if (miss) *b |= bit, p->missing++;
    else *b &= (uint8_t)~bit;
}
// They are at `last`: the ones between are missing. Returns how many are too old to be asked for.
static uint32_t bl_upto(struct BlPeer *p, uint32_t last) {
    if (last <= p->top) return 0;
    uint32_t from = p->top + 1, lost = 0;
    if (last - p->top > BL_LOG) lost = last - BL_LOG - p->top, from += lost;
    for (uint32_t n = from; n <= last && n; n++) bl_mark(p, n, true);
    p->top = last;
    return lost;
}
static bool bl_take(struct BlPeer *p, uint32_t n) {  // number n came: is it new to us?
    if (n > p->top) bl_upto(p, n);
    else if (p->top - n >= BL_LOG || !bl_missed(p, n)) return false;
    bl_mark(p, n, false);
    return true;
}
// A change told live while earlier ones are still missing: it waits for its turn, and comes again after them. (A dish eaten told
// before the dish cooked: nothing to take away, then one too many.)
static bool bl_early(struct BlPeer *p, uint32_t n) {
    if (!p->missing && n <= p->top + 1) return false;
    bl_upto(p, n);
    return true;
}
static uint32_t bl_low(const struct BlPeer *p) { return p->top > BL_LOG ? p->top - BL_LOG + 1 : 1; }
static uint32_t bl_want(const struct BlPeer *p) {  // the first one missing (top + 1: none)
    uint32_t n = p->missing ? bl_low(p) : p->top + 1;
    while (n <= p->top && !bl_missed(p, n)) n++;
    return n;
}
static int bl_forgo(struct BlPeer *p, uint32_t before) {  // nothing before that number comes any more
    int was = p->missing;
    for (uint32_t n = bl_low(p); p->missing && n <= p->top && n < before; n++)
        if (bl_missed(p, n)) bl_mark(p, n, false);
    if (before > p->top + 1) p->top = before - 1;  // (and we know of it)
    return was - p->missing;
}
