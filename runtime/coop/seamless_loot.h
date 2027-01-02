// BOTW Seamless Coop (LOOTSHARE): the register of what the players took from the enemies, classic co-op. Plain C, no game:
// tests/test_seamless_loot.c.
//
// One record per thing taken: which enemy, which of its lives (it comes back with a blood moon), which item and the how many-th
// of that name. Two games that made the same enemy's loot give it the same name, so whoever takes it, and however often the
// record comes, each player has it once. The register as it was when a save was written is kept beside that save: a game that
// comes back from it is given what the save lacks, and nothing the save already has. The file names the save it goes with (a sum
// of its content): beside another one (saved alone meanwhile, cut short, put back by hand) nobody can say what that bag holds.
// Then the book is "unsure": the partners' older records are only noted, never given, until one of them has told all of his.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "seamless_worldflag.h"  // (a rupee's value)

#define SL_MAX 4096     // (the oldest go first)
#define SL_OLD 4096     // enemies whose oldest records went: up to which life
#define SL_NAME 40
#define SL_WHO 8        // players a record can name
#define SL_OURS 255     // ord: a weapon owed to us alone, never told to the others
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
// The loose rupees we were paid for, by our own hand or by a partner's record. Two games that both made one may both see it
// taken before either hears of the other: the same place and name, from another player, is that same rupee when both were taken
// at the same moment (and it was its taker's ord-th there), or while the two of us could not hear each other (cut).
// Our game's own copy of one a partner took goes when we get to see it (here).
#define SL_PAID 64
#define SL_SAME_NS 15000000000ull  // both took theirs "at the same moment"
#define SL_BACK_NS 60000000000ull  // what was taken apart is told this long after the line is back
typedef struct { uint64_t ns; float pos[3]; uint32_t area, by, cut, id_max; uint8_t ord; bool here; char name[SL_NAME]; } SlPaid;  // by, cut: players
typedef struct {
    SlRec r[SL_MAX];
    int n;
    struct { uint32_t foe; uint8_t life; } old[SL_OLD];
    int old_n;
    uint32_t team[SL_WHO];  // everybody met in this game: what is taken while they are away is theirs too
    SlPaid paid[SL_PAID];
    bool unsure;
} SlBook;

// A rupee: what it is worth, 0: something else. It goes in each player's own wallet, never in a common one.
static int sl_rupee(const char *s) { return sw_rupee_actor(s, strlen(s)); }
// A rupee no enemy of the map left (a broken pot or crate, a rabbit): its number is drawn by whoever takes it and its record
// says where, so that a partner whose game made the same one is not paid twice. Packed in mod (never 0) and modval.
#define SL_TWIN_M 8.0f
static void sl_place(SlRec *r, const float p[3], uint32_t area) {
    float x = p[0] < -8000 ? -8000 : p[0] > 8000 ? 8000 : p[0], z = p[2] < -8000 ? -8000 : p[2] > 8000 ? 8000 : p[2];
    float y = p[1] < -4000 ? -4000 : p[1] > 8000 ? 8000 : p[1];
    r->mod = 0x80000000u | (uint32_t)(x + 8192.5f) << 14 | (uint32_t)(z + 8192.5f);
    r->modval = area << 16 | (uint32_t)(y + 4096.5f);
}
static bool sl_twin(const SlRec *r, const char *name, const float p[3], uint32_t area) {
    if (!r->mod || !sl_rupee(r->name) || strcmp(r->name, name) || r->modval >> 16 != (area & 0xffff)) return false;
    float x = (float)(r->mod >> 14 & 0x3fff) - 8192 - p[0], z = (float)(r->mod & 0x3fff) - 8192 - p[2];
    float y = (float)(r->modval & 0xffff) - 4096 - p[1];
    return x * x + y * y + z * z <= SL_TWIN_M * SL_TWIN_M;
}
static void sl_where(const SlRec *r, float p[3]) {
    p[0] = (float)(r->mod >> 14 & 0x3fff) - 8192, p[1] = (float)(r->modval & 0xffff) - 4096, p[2] = (float)(r->mod & 0x3fff) - 8192;
}
static bool sl_paid_at(const SlPaid *e, const char *name, const float p[3], uint32_t area) {
    float x = e->pos[0] - p[0], y = e->pos[1] - p[1], z = e->pos[2] - p[2];
    return e->ns && !((e->area ^ area) & 0xffff) && !strcmp(e->name, name) && x * x + y * y + z * z <= SL_TWIN_M * SL_TWIN_M;
}
static int sl_paid_ord(const SlPaid *l, const char *name, const float p[3], uint32_t area, uint64_t now) {
    int n = 0;
    for (int i = 0; i < SL_PAID; i++) n += sl_paid_at(&l[i], name, p, area) && now - l[i].ns < SL_SAME_NS;
    return n;
}
// away: the players we do not hear now.
static SlPaid *sl_paid_put(SlPaid *l, const char *name, const float p[3], uint32_t area, int by, int ord, bool here, uint32_t id_max,
                           uint32_t away, uint64_t now) {
    int o = 0;
    for (int i = 1; i < SL_PAID; i++) if (l[i].ns < l[o].ns) o = i;
    l[o] = (SlPaid){.ns = now, .pos = {p[0], p[1], p[2]}, .area = area, .by = 1u << by, .cut = away, .ord = (uint8_t)ord, .here = here, .id_max = id_max};
    snprintf(l[o].name, sizeof l[o].name, "%s", name);
    return &l[o];
}
// Players we no longer hear since `since`: what was paid from then on may be told to them, and by them, late. Players back for
// good: what they take now is of now.
static void sl_paid_cut(SlPaid *l, uint32_t lost, uint64_t since, uint32_t back) {
    for (int i = 0; i < SL_PAID; i++) {
        if (l[i].ns >= since) l[i].cut |= lost;
        l[i].cut &= ~back;
    }
}
// A partner's record: a rupee we were paid for already? Each of ours stands for one of his.
static bool sl_paid_same(SlPaid *l, const SlRec *r, int by, uint64_t now) {
    float p[3];
    sl_where(r, p);
    for (int cut = 0; cut < 2; cut++)
        for (int i = 0; i < SL_PAID; i++)
            if (sl_paid_at(&l[i], r->name, p, r->modval >> 16) && !(l[i].by >> by & 1) &&
                (cut ? (l[i].cut >> by & 1) != 0 : l[i].ord == r->ord && now - l[i].ns < SL_SAME_NS)) { l[i].by |= 1u << by; return true; }
    return false;
}
// A rupee our game shows: the copy of one a partner's record paid? id_max: the newest actor when that record came.
static bool sl_paid_copy(SlPaid *l, const char *name, const float p[3], uint32_t area, uint32_t id, uint64_t now) {
    for (int i = 0; i < SL_PAID; i++)
        if (!l[i].here && sl_paid_at(&l[i], name, p, area) && (id <= l[i].id_max || now - l[i].ns < SL_SAME_NS)) return l[i].here = true;
    return false;
}
// Our wallet moved by step, by_mod of it our own doing. near: what the rupees beside us are worth together. What of it cannot be
// one of them (a sale, a purchase, a partner's share): never to be taken for a pick-up.
static int32_t sl_purse_fold(int32_t step, int32_t by_mod, int32_t near) {
    step -= by_mod;
    return by_mod + (step < 0 || step > near ? step : 0);
}
static bool sl_name_ok(const char *s) {
    size_t n = 0;
    for (; n < SL_NAME && s[n]; n++)
        if (!((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= 'A' && s[n] <= 'Z') || (s[n] >= '0' && s[n] <= '9') || s[n] == '_')) return false;
    return n > 0 && n < SL_NAME && (!strncmp(s, "Item_", 5) || !strncmp(s, "Weapon_", 7) || !strncmp(s, "Obj_", 4) ||
                                    !strncmp(s, "Animal_Insect_", 14) || !strcmp(s, "BeeHome") || sl_rupee(s));
}
static bool sl_ok(const SlRec *r) {
    return r->foe && r->life && r->kind <= 6 && r->count > 0 && r->count <= 99 && r->value >= 0 && r->value <= 1000000 && sl_name_ok(r->name) &&
           (sl_rupee(r->name) ? r->count == 1 && r->kind <= (r->mod != 0) && !r->value :  // (kind 1: sl_twin_mark)
            strncmp(r->name, "Weapon_", 7) ? !r->mod && !r->modval && !r->value : r->count == 1 && !r->kind);
}
static int sl_find(const SlBook *b, uint32_t foe, int life, const char *name, int ord) {
    for (int i = b->n - 1; i >= 0; i--)
        if (b->r[i].foe == foe && b->r[i].life == life && b->r[i].ord == ord && !strcmp(b->r[i].name, name)) return i;
    return -1;
}
static int sl_old(const SlBook *b, uint32_t foe) {
    for (int i = b->old_n - 1; i >= 0; i--) if (b->old[i].foe == foe) return b->old[i].life;
    return 0;
}
static void sl_old_put(SlBook *b, uint32_t foe, int life) {
    int i = 0;
    while (i < b->old_n && b->old[i].foe != foe) i++;
    if (i == b->old_n) {
        if (b->old_n == SL_OLD) memmove(&b->old[0], &b->old[1], (SL_OLD - 1) * sizeof b->old[0]), i = --b->old_n;
        b->old[i].foe = foe, b->old[i].life = 0, b->old_n++;
    }
    if (life > b->old[i].life) b->old[i].life = (uint8_t)life;
}
// The life an enemy just set up here is in: the one after the last whose loot was taken, or that same one when only a weapon
// had been knocked out of its hands.
static int sl_life(const SlBook *b, uint32_t foe) {
    int top = sl_old(b, foe);
    bool died = top > 0;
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
// The enemy fell: the weapon knocked out of its hands before belongs to a life that is over. true: something changed.
static bool sl_died(SlBook *b, uint32_t foe, int life) {
    bool any = false;
    for (int i = 0; i < b->n; i++)
        if (b->r[i].foe == foe && b->r[i].life == life && b->r[i].alive) b->r[i].alive = 0, any = true;
    return any;
}
static SlRec *sl_put(SlBook *b, const SlRec *r) {
    if (b->n == SL_MAX) {  // the oldest one that owes us nothing goes, with all that enemy's up to that life: known without a record
        int o = 0;
        while (o < b->n - 1 && b->r[o].state == SL_PENDING) o++;
        uint32_t foe = b->r[o].foe;
        int life = b->r[o].life, k = 0;
        if (b->r[o].ord != SL_OURS) sl_old_put(b, foe, life);
        for (int i = 0; i < b->n; i++)
            if (i != o && (b->r[i].foe != foe || b->r[i].life > life || b->r[i].state == SL_PENDING)) b->r[k++] = b->r[i];
        b->n = k;
    }
    b->r[b->n] = *r;
    return &b->r[b->n++];
}
// A record from a partner. 1: new, to be given to us; 2: new, only known; 0: we have it already, or not a record.
// again: he tells all he has once more, this one is not of just now.
static int sl_take(SlBook *b, const SlRec *in, uint32_t me, bool again) {
    if (!sl_ok(in)) return 0;
    int i = sl_find(b, in->foe, in->life, in->name, in->ord);
    if (i >= 0) { b->r[i].alive &= in->alive; return 0; }
    if (in->life <= sl_old(b, in->foe)) return 0;
    SlRec r = *in;
    r.state = sl_for(in, me) && !(again && b->unsure) ? SL_PENDING : SL_KNOWN;
    sl_put(b, &r);
    return r.state == SL_PENDING ? 1 : 2;
}
// Of a loose rupee two players' records tell of, one pays: the other, told as that rupee's twin or found to be it here (kind
// 1), is told on as a twin. One that is only noted (we came later) is no twin: it is still owed to the others it names.
static bool sl_twin_marked(const SlRec *r) { return r->mod && r->kind == 1 && r->state == SL_KNOWN && sl_rupee(r->name); }
static void sl_twin_mark(SlBook *b, const SlRec *in, bool twin) {
    int i = twin ? sl_find(b, in->foe, in->life, in->name, in->ord) : -1;
    if (i >= 0 && b->r[i].state == SL_KNOWN) b->r[i].kind = 1;
}
// What we took ourselves. false: the register had it already (its copy for us, if still on its way, is this one).
static bool sl_mine(SlBook *b, const SlRec *in) {
    if (!sl_ok(in)) return false;
    int i = sl_find(b, in->foe, in->life, in->name, in->ord);
    if (i >= 0) { b->r[i].state = SL_HAVE, b->r[i].alive &= in->alive; return false; }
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
// Somebody we play with. Full: one who is not here now gives his place.
static void sl_met(SlBook *b, uint32_t tag, const uint32_t here[SL_WHO]) {
    int k = 0, spare = -1;
    if (!tag) return;
    for (; k < SL_WHO; k++) {
        if (b->team[k] == tag) return;
        bool in = false;
        for (int h = 0; h < SL_WHO; h++) in |= b->team[k] && b->team[k] == here[h];
        if (!in && (spare < 0 || (b->team[spare] && !b->team[k]))) spare = k;
    }
    if (spare >= 0) b->team[spare] = tag;
}
// A sum of a save's content (FNV-1a), never 0.
static uint64_t sl_sum(uint64_t h, const unsigned char *p, size_t n) {
    if (!h) h = 0xcbf29ce484222325ull;
    while (n--) h = (h ^ *p++) * 0x100000001b3ull;
    return h ? h : 1;
}
// The whole register as text, for the save of that sum. cap: SL_TEXT.
#define SL_TEXT ((size_t)SL_MAX * 220 + (size_t)SL_OLD * 24 + (size_t)SL_PAID * 120 + 1024)
static size_t sl_write(const SlBook *b, uint64_t save, char *out, size_t cap) {
    size_t n = (size_t)snprintf(out, cap, "save %016llx %d\nteam", (unsigned long long)save, b->unsure);
    for (int k = 0; k < SL_WHO; k++) n += (size_t)snprintf(out + n, cap - n, " %x", b->team[k]);
    n += (size_t)snprintf(out + n, cap - n, "\n");
    for (int i = 0; i < b->old_n; i++) n += (size_t)snprintf(out + n, cap - n, "old %x %u\n", b->old[i].foe, b->old[i].life);
    for (int i = 0; i < b->n; i++) n += (size_t)sl_line(&b->r[i], out + n, cap - n);
    int paid = 0;  // (the loose rupees a player we could not hear may have taken too)
    for (int i = 0; i < SL_PAID; i++)
        if (b->paid[i].ns) paid++, n += (size_t)snprintf(out + n, cap - n, "paid %x %.1f %.1f %.1f %s\n", b->paid[i].area, b->paid[i].pos[0],
                                                         b->paid[i].pos[1], b->paid[i].pos[2], b->paid[i].name);
    return n + (size_t)snprintf(out + n, cap - n, "end %d\n", b->n + b->old_n + paid + 2);
}
// The sum of the save a register was written for (0: it is not whole). A save has bytes: its sum is never SL_AHEAD, written in
// the register kept ahead of a save, whose sum is not known yet.
#define SL_AHEAD 1u
static uint64_t sl_of(const char *text) {
    int n = 0, end = -1, unsure;
    unsigned long long of = 0;
    for (const char *p = text; *p; p += strcspn(p, "\n"), p += *p == '\n')
        if (!strncmp(p, "end ", 4)) sscanf(p, "end %d", &end); else n++;
    return end == n && sscanf(text, "save %llx %d", &of, &unsure) == 2 ? of : 0;
}
// Which register goes with a save of that sum: its own (0), the one written ahead of it (1: the game stopped, or the disk
// refused, between the save and its register) or its own as far as it goes (-1: what it owed may have been given since).
// for_it: the register ahead was written for that very save (sl_ahead_refused).
static int sl_which(uint64_t own, uint64_t ahead, uint64_t save, bool for_it) {
    if (save && own == save) return 0;
    return save && ahead == SL_AHEAD && for_it ? 1 : -1;
}
// What a register ahead is for: the save begun at that moment (unix seconds), by that player in that game, when the slots' saves
// were of those times (0: none). Nobody knows yet which slot it goes to: it is the one that changed just then.
#define SL_SLOTS 8
#define SL_LATE_S 15  // (a save is written within seconds; a game that stopped is not back, and saving, that fast)
typedef struct { char play[40], uid[40]; int mode; int64_t begun, was[SL_SLOTS]; } SlThen;
static size_t sl_write_ahead(const SlBook *b, const SlThen *a, char *out, size_t cap) {
    size_t n = sl_write(b, SL_AHEAD, out, cap), e = n - 1;
    while (e && out[e - 1] != '\n') e--;  // (the last line: how many)
    int lines = 0;
    sscanf(out + e, "end %d", &lines);
    e += (size_t)snprintf(out + e, cap - e, "then %s %s %d %lld", a->play, a->uid, a->mode, (long long)a->begun);
    for (int i = 0; i < SL_SLOTS; i++) e += (size_t)snprintf(out + e, cap - e, " %lld", (long long)a->was[i]);
    return e + (size_t)snprintf(out + e, cap - e, "\nend %d\n", lines + 1);
}
static bool sl_ahead_fits(const SlThen *a, int slot, const int64_t at[SL_SLOTS]) {
    return at[slot] && at[slot] != a->was[slot] && at[slot] >= a->begun - 2 && at[slot] <= a->begun + SL_LATE_S;  // (2: a disk's rounding)
}
// May the register ahead serve for the save of that slot? at: the times of the slots' saves now. NULL: yes, else why not.
static const char *sl_ahead_refused(const char *text, const char *play, const char *uid, int mode, int slot, const int64_t at[SL_SLOTS]) {
    SlThen a = {0};
    long long begun, w[SL_SLOTS];
    const char *p = strstr(text, "\nthen ");
    if (!p || sscanf(p, "\nthen %39s %39s %d %lld %lld %lld %lld %lld %lld %lld %lld %lld", a.play, a.uid, &a.mode, &begun, &w[0], &w[1], &w[2],
                     &w[3], &w[4], &w[5], &w[6], &w[7]) != 12) return "it does not say which save it is for";
    a.begun = begun;
    for (int i = 0; i < SL_SLOTS; i++) a.was[i] = w[i];
    if (strcmp(a.play, play) || strcmp(a.uid, uid) || a.mode != mode) return "of another game";
    if (slot < 0 || slot >= SL_SLOTS || !at[slot]) return "no such save";
    if (at[slot] == a.was[slot]) return "this save was there before it";
    if (!sl_ahead_fits(&a, slot, at)) return "this save was not written just after it";
    for (int i = 0; i < SL_SLOTS; i++) if (i != slot && sl_ahead_fits(&a, i, at)) return "two saves were written just after it";
    return NULL;
}
// Adds the register found beside the save of that sum to b: what the save has is in our bag, whatever a partner's record said
// meanwhile. How many lines; 0: it goes with another save (what it owed us may have been given since); -1: not whole.
static int sl_read(SlBook *b, const char *text, uint64_t save) {
    int n = 0, end = -1, unsure = 1;
    unsigned long long of = 0;
    for (const char *p = text; *p; p += strcspn(p, "\n"), p += *p == '\n')
        if (!strncmp(p, "end ", 4)) sscanf(p, "end %d", &end); else n++;
    if (end != n || sscanf(text, "save %llx %d", &of, &unsure) != 2) return -1;
    bool same = save && of == save;
    if (same && !unsure) b->unsure = false;
    for (const char *p = text; *p && strncmp(p, "end ", 4); p += strcspn(p, "\n"), p += *p == '\n') {
        SlRec r;
        unsigned foe, life, w[SL_WHO];
        if (!strncmp(p, "team ", 5)) {
            static const uint32_t none[SL_WHO];
            int got = sscanf(p, "team %x %x %x %x %x %x %x %x", &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6], &w[7]);
            for (int k = 0; k < got; k++) sl_met(b, w[k], none);
            continue;
        }
        SlPaid e = {0};
        if (sscanf(p, "paid %x %f %f %f %39s", &e.area, &e.pos[0], &e.pos[1], &e.pos[2], e.name) == 5) {
            if (same && sl_rupee(e.name)) sl_paid_put(b->paid, e.name, e.pos, e.area, 31, 0, true, 0, ~0u, 1);  // (1: older than any)
            continue;
        }
        if (sscanf(p, "old %x %u", &foe, &life) == 2) { if (foe && life && life < 256) sl_old_put(b, foe, (int)life); continue; }
        if (!sl_parse(p, &r)) continue;
        if (!same && r.state == SL_PENDING) r.state = SL_KNOWN;
        int i = sl_find(b, r.foe, r.life, r.name, r.ord);
        if (i >= 0) { b->r[i].alive &= r.alive; if (r.state == SL_HAVE) b->r[i].state = SL_HAVE; }
        else sl_put(b, &r);
    }
    return same ? n : 0;
}
