// BOTW Seamless Coop (fork of Savage Wind Co-op): the collective progression journal, game-independent part.
// Included by runtime/coop/seamless_progress.inc and by tests/test_seamless_progress.c (no game, no network here).
//
// The journal is the list of quest steps and story flags this world has (done here, or taken from a partner), in the
// order they were done, each with the items it gave. It is kept in a file (one line per entry, appended), so that:
//   - a player who joins late, or comes back after a disconnect, is sent every entry and catches up (G1);
//   - a step done far from the partners still reaches them (G2, with the distance rule lifted in gate.inc);
//   - the items a step gave reach the partners with it, and an item handed to an NPC leaves every pouch (G3);
//   - a reload of an older save gets its steps back.
// An entry is known by its flag name: a second copy of it (two players doing the same step, a resend after a
// reconnect) is never applied twice.
//
// Concepts and step data ported from BOTW-COOP-mod (tools/collective_steps.py and tools/coop_ledger.py, by the same
// author); no exlaunch / GPL code.
#ifndef SEAMLESS_JOURNAL_H
#define SEAMLESS_JOURNAL_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SJ_MAX 8192        // entries kept (a whole playthrough: about 2 500 quest flags, 1 300 chests, 900 Koroks)
#define SJ_FLAG_LEN 80
#define SJ_ITEM_LEN 64
#define SJ_ITEMS 4         // items kept with one entry (a quest reward: one to three)
#define SJ_KIND_FLAG 1     // a quest / story flag (from the game's quest lists)
#define SJ_KIND_STEP 2     // a collective step (seamless_steps.inc): its trigger flag
#define SJ_UID_LEN 33      // a durable player / playthrough id: 32 lowercase hex digits (G7)

typedef struct {
    char name[SJ_ITEM_LEN];
    int32_t count;
} SjItem;

typedef struct {
    uint8_t kind;
    uint8_t n_items;
    int8_t origin;          // player slot that did it in that session (-1: unknown / from a file written before)
    uint8_t pad;
    uint32_t crc;           // crc32 of flag (looked up first)
    int64_t time;           // unix seconds when it entered this journal
    char flag[SJ_FLAG_LEN];
    SjItem items[SJ_ITEMS];
    char who[SJ_UID_LEN];   // durable id of the player who did it ("" : unknown; the slot alone is not an identity)
} SjEntry;

typedef struct {
    SjEntry e[SJ_MAX];
    int n;
} SjJournal;

typedef uint32_t (*SjCrcFn)(const char *s);

// A name the game could hold as a flag or an item: letters, digits, '_', '-', '.'; 1..len-1 characters.
static bool sj_name_ok(const char *s, size_t cap) {
    size_t n = 0;
    for (; n < cap && s[n]; n++) {
        char ch = s[n];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' ||
              ch == '-' || ch == '.'))
            return false;
    }
    return n > 0 && n < cap;
}

static int sj_find(const SjJournal *j, const char *flag, SjCrcFn crc) {
    uint32_t c = crc(flag);
    for (int i = 0; i < j->n; i++)
        if (j->e[i].crc == c && !strcmp(j->e[i].flag, flag)) return i;
    return -1;
}

// Adds an entry (or completes the items of the one already there). Returns its index, -1 if refused (bad name, full).
static int sj_add(SjJournal *j, uint8_t kind, const char *flag, const SjItem *items, int n_items, int origin,
                  int64_t time, SjCrcFn crc, bool *added) {
    if (added) *added = false;
    if (!sj_name_ok(flag, SJ_FLAG_LEN) || (kind != SJ_KIND_FLAG && kind != SJ_KIND_STEP)) return -1;
    int k = sj_find(j, flag, crc);
    if (k < 0) {
        if (j->n >= SJ_MAX) return -1;
        k = j->n++;
        memset(&j->e[k], 0, sizeof j->e[k]);
        j->e[k].kind = kind, j->e[k].crc = crc(flag), j->e[k].time = time;
        j->e[k].origin = (int8_t)(origin >= -1 && origin < 8 ? origin : -1);
        snprintf(j->e[k].flag, sizeof j->e[k].flag, "%s", flag);
        if (added) *added = true;
    }
    for (int i = 0; i < n_items; i++) {
        if (!sj_name_ok(items[i].name, SJ_ITEM_LEN) || items[i].count <= 0 || items[i].count > 999) continue;
        SjEntry *e = &j->e[k];
        int m = 0;
        while (m < e->n_items && strcmp(e->items[m].name, items[i].name)) m++;
        if (m < e->n_items) continue;  // (the same item named twice: kept once, its first count)
        if (e->n_items >= SJ_ITEMS) break;
        e->items[e->n_items++] = items[i];
    }
    return k;
}

// ---- durable ids (G7): 32 lowercase hex digits
static bool sj_uid_ok(const char *s) {
    if (!s) return false;
    int n = 0;
    for (; s[n]; n++)
        if (n >= 32 || !((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'f'))) return false;
    return n == 32;
}
static uint64_t sj_mix64(uint64_t x) {  // (splitmix64's finalizer)
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}
// A new id from two seeds (the caller mixes in time, process id, addresses): out gets 32 hex digits.
static void sj_uid_make(uint64_t a, uint64_t b, char out[SJ_UID_LEN]) {
    uint64_t h = sj_mix64(a ^ sj_mix64(b)), l = sj_mix64(b + h);
    snprintf(out, SJ_UID_LEN, "%016llx%016llx", (unsigned long long)h, (unsigned long long)l);
}
// Who did an entry: kept once (the first known).
static void sj_set_who(SjJournal *j, int k, const char *who) {
    if (k >= 0 && k < j->n && !j->e[k].who[0] && sj_uid_ok(who)) snprintf(j->e[k].who, SJ_UID_LEN, "%s", who);
}

// The players met in this session (G7): one per slot, known by their durable id, never by name or slot.
typedef struct {
    char uid[SJ_UID_LEN];
    char play[SJ_UID_LEN];  // their playthrough id ("" : no save loaded yet)
    char name[32];          // shown only; not an identity
    uint64_t session;       // their connection's session id when they said hello
    int8_t mode;            // 0 Normal, 1 Expert (Master Mode), -1 not known yet
    bool dup;               // another connected player claims the same id
} SjPeer;
#define SJ_ID_OK 0
#define SJ_ID_DUP_OTHER 1  // the same id as another connected player
#define SJ_ID_DUP_MINE 2   // the same id as ours
// The check made when a player says hello in `slot`.
static int sj_id_check(const SjPeer *peers, int n, int slot, const char *uid, const char *mine) {
    if (mine && !strcmp(uid, mine)) return SJ_ID_DUP_MINE;
    for (int p = 0; p < n; p++)
        if (p != slot && peers[p].uid[0] && peers[p].session && !strcmp(peers[p].uid, uid)) return SJ_ID_DUP_OTHER;
    return SJ_ID_OK;
}
// Normal and Expert progress never mix: entries from a player in the other mode are refused (unknown: wait).
static bool sj_mode_compatible(int mine, int theirs) { return mine < 0 || theirs < 0 || mine == theirs; }

// One journal line: kind \t flag \t origin \t time \t item:count,item:count \t who \n
// (lines written before G7 have no last field: who unknown)
static int sj_format(const SjEntry *e, char *out, size_t cap) {
    char list[SJ_ITEMS * (SJ_ITEM_LEN + 8)] = "";
    for (int i = 0; i < e->n_items; i++)
        snprintf(list + strlen(list), sizeof list - strlen(list), "%s%s:%d", i ? "," : "", e->items[i].name,
                 (int)e->items[i].count);
    return snprintf(out, cap, "%u\t%s\t%d\t%lld\t%s\t%s\n", (unsigned)e->kind, e->flag, (int)e->origin,
                    (long long)e->time, list, e->who[0] ? e->who : "-");
}

// Reads one line back (false: not a journal line; such lines are skipped, the rest of the file still counts).
static bool sj_parse(const char *line, SjEntry *e, SjCrcFn crc) {
    char buf[640], *field[6] = {0};
    memset(e, 0, sizeof *e);
    snprintf(buf, sizeof buf, "%s", line);
    buf[strcspn(buf, "\r\n")] = 0;
    int nf = 0;
    for (char *p = buf; nf < 6;) {  // (tab-separated; empty fields kept)
        field[nf++] = p;
        char *t = strchr(p, '\t');
        if (!t) break;
        *t = 0, p = t + 1;
    }
    if (nf < 4) return false;
    char *end;
    unsigned long kind = strtoul(field[0], &end, 10);
    if (end == field[0] || *end) return false;
    long origin = strtol(field[2], &end, 10);
    if (end == field[2] || *end) return false;
    long long t = strtoll(field[3], &end, 10);
    if (end == field[3] || *end) return false;
    if ((kind != SJ_KIND_FLAG && kind != SJ_KIND_STEP) || !sj_name_ok(field[1], SJ_FLAG_LEN)) return false;
    char list[SJ_ITEMS * (SJ_ITEM_LEN + 8) + 1] = "";
    if (nf >= 5) snprintf(list, sizeof list, "%s", field[4]);
    if (nf >= 6 && sj_uid_ok(field[5])) snprintf(e->who, sizeof e->who, "%s", field[5]);
    e->kind = (uint8_t)kind, e->origin = (int8_t)(origin >= -1 && origin < 8 ? origin : -1), e->time = t;
    snprintf(e->flag, sizeof e->flag, "%s", field[1]);
    e->crc = crc(e->flag);
    for (char *p = list; *p && e->n_items < SJ_ITEMS;) {
        char *comma = strchr(p, ','), *colon;
        if (comma) *comma = 0;
        colon = strrchr(p, ':');
        if (colon) {
            *colon = 0;
            int cnt = atoi(colon + 1);
            if (sj_name_ok(p, SJ_ITEM_LEN) && cnt > 0 && cnt <= 999) {
                snprintf(e->items[e->n_items].name, SJ_ITEM_LEN, "%s", p);
                e->items[e->n_items++].count = cnt;
            }
        }
        if (!comma) break;
        p = comma + 1;
    }
    return true;
}

// ---- collective steps (seamless_steps.inc): a quest action that writes several flags at once.
typedef struct {
    const char *label;
    const char *trigger;            // the flag the game sets at the end of the action (it alone is sent)
    const char *const *sets;        // NULL-terminated: flags set to 1 with it
    const char *const *clears;      // NULL-terminated: flags set to 0 with it
    int after;                      // index of the step it needs first (-1: none)
    const char *handed_item;        // an item the action gives to an NPC: leaves every pouch (NULL: none)
} SjStep;

typedef struct {
    const char *name;
    const char *requires;           // the quest accepted here: without it nothing of the chain is applied
    int first, count;               // its steps in the step table
} SjChain;

// The steps to apply, in order, to get step `want` done here: those it needs first (that are not done here yet), then
// itself. done(i) says if step i is done here. Returns how many were written to out (0: nothing to do).
static int sj_step_order(const SjStep *steps, int n_steps, int want, bool (*done)(int, void *), void *ctx, int *out,
                         int cap) {
    int chain[64], n = 0;
    for (int s = want; s >= 0 && s < n_steps && n < 64; s = steps[s].after) {
        if (done(s, ctx)) break;
        for (int k = 0; k < n; k++)
            if (chain[k] == s) return 0;  // (a loop in the table: refused)
        chain[n++] = s;
    }
    int w = 0;
    for (int k = n - 1; k >= 0 && w < cap; k--) out[w++] = chain[k];
    return w;
}

// The chain a step belongs to (-1: none).
static int sj_chain_of(const SjChain *chains, int n_chains, int step) {
    for (int c = 0; c < n_chains; c++)
        if (step >= chains[c].first && step < chains[c].first + chains[c].count) return c;
    return -1;
}

// Whether a loaded save is this journal's playthrough: most of the journal's oldest entries (up to SJ_ANCHORS of
// them) are on in it. An older save of the same game has them; a new game started in the same profile does not (its
// first steps are still to do). on(flag) is 1 / 0 / -1 (unknown here: not counted). Since G7 the journal belongs to
// the save profile's playthrough id (seamless_identity.inc): this check only catches a save of another playthrough
// copied into the profile, so fewer than 4 known entries (a young journal) is "same".
#define SJ_ANCHORS 24
static bool sj_same_playthrough(const SjJournal *j, int (*on)(const char *, void *), void *ctx, int *have, int *known) {
    int h = 0, k = 0;
    for (int i = 0; i < j->n && k < SJ_ANCHORS; i++) {
        int v = on(j->e[i].flag, ctx);
        if (v < 0) continue;
        k++;
        if (v == 1) h++;
    }
    if (have) *have = h;
    if (known) *known = k;
    return k < 4 || h * 2 >= k;  // (too few to tell: same; else half of them on)
}

// G5. A journal receipt is not evidence that the game reached its own ending.
// Only retry a known partner's receipt on an unambiguously unfinished save.
static bool sj_resume_ending(const char *who, const char *local, int clear, int played, int living) {
    return sj_uid_ok(who) && sj_uid_ok(local) && strcmp(who, local) &&
           clear == 0 && played == 0 && living == 1;
}

#endif
