// BOTW Seamless Coop (CRASHKEEP): a reward is not lost when the game stops just after it. Plain C, no game:
// tests/test_seamless_given.c.
//
// 1. Notes. A step's flag comes on first, its reward up to 40 s later (a scene), and only then is the step written in the
//    journal and told to the others. A game that saved in between and stopped had the step and its reward for good, but its
//    journal did not, and no partner ever got them. What is being gathered is now noted in a small file of its own as it
//    comes. The next load compares it with the save: the step is on in it and the note has its reward: into the journal,
//    which takes it to everyone once. The step is off: it is still to be done here, nothing is owed. The step is on and its
//    reward was not seen: nobody can say what it was, nothing is told.
// 2. Bare steps. A partner's step went in our journal, its reward a moment later. Stopped in between: the step was set
//    again after the load without its reward, and the partner's whole copy was then refused ("done here already"). The save
//    is older than the step, so it surely lacks the reward: that copy's reward is taken, once.
// 3. When to ask the game for one of its autosaves after a reward or a purchase.
#pragma once
#include "seamless_store.h"
#include "seamless_worldflag.h"

#define CR_NOTES 16  // (the oldest go first)
#define CR_TEXT (CR_NOTES * SS_LINE + 32)
typedef struct { SjEntry e[CR_NOTES]; int n; } CrNotes;

static int cr_find(const CrNotes *b, const char *flag) {
    for (int i = 0; i < b->n; i++) if (!strcmp(b->e[i].flag, flag)) return i;
    return -1;
}
static bool cr_drop(CrNotes *b, const char *flag) {
    int i = cr_find(b, flag);
    if (i < 0) return false;
    memmove(&b->e[i], &b->e[i + 1], (size_t)(--b->n - i) * sizeof b->e[0]);
    return true;
}
// true: the file is to be written again.
static bool cr_put(CrNotes *b, const SjEntry *e) {
    int i = cr_find(b, e->flag);
    if (i >= 0) {
        bool same = b->e[i].n_items == e->n_items;
        for (int k = 0; same && k < e->n_items; k++)
            same = b->e[i].items[k].count == e->items[k].count && !strcmp(b->e[i].items[k].name, e->items[k].name);
        if (same) return false;
        b->e[i] = *e;
        return true;
    }
    if (b->n == CR_NOTES) memmove(&b->e[0], &b->e[1], (size_t)--b->n * sizeof b->e[0]);
    b->e[b->n++] = *e;
    return true;
}
static size_t cr_write(const CrNotes *b, char *out, size_t cap, SjCrcFn crc) {
    size_t n = 0;
    int lines = 0;
    for (int i = 0; i < b->n; i++) {
        int m = ss_format(&b->e[i], out + n, cap - n < SS_LINE ? cap - n : SS_LINE, crc);
        if (m > 0) n += (size_t)m, lines++;
        else out[n] = 0;
    }
    return n + (size_t)snprintf(out + n, cap - n, "end %d\n", lines);
}
// How many notes; -1: not whole, nothing is taken from it.
static int cr_read(CrNotes *b, const char *text, SjCrcFn crc) {
    int end = -1;
    memset(b, 0, sizeof *b);
    for (const char *p = text; *p; p += strcspn(p, "\n"), p += *p == '\n') {
        char line[SS_LINE];
        SjEntry e;
        if (sscanf(p, "end %d", &end) == 1) break;
        snprintf(line, sizeof line, "%.*s", (int)strcspn(p, "\n"), p);
        if (b->n == CR_NOTES || !ss_parse(line, &e, crc)) { end = -1; break; }
        b->e[b->n++] = e;
    }
    if (end != b->n) { memset(b, 0, sizeof *b); return -1; }
    return b->n;
}
// A step that gives something for sure: a chest, a Korok, a shrine, the end of a quest.
static bool cr_pays(const char *f) {
    size_t n = strlen(f);
    return sw_world_flag(f) || sw_shrine_flag(f, NULL) == SW_SHRINE_CLEAR || (n >= 6 && !strcmp(f + n - 6, "Finish"));
}
// A note against the save just loaded. flag_on: 1, 0, or -1 (not readable). journal_items: -1 when the journal lacks the step.
enum { CR_KEEP, CR_DROP, CR_JOURNAL, CR_UNSURE };
static int cr_verdict(const SjEntry *e, int flag_on, int journal_items) {
    if (flag_on < 0) return CR_KEEP;
    if (journal_items > 0 || (journal_items == 0 && !e->n_items)) return CR_DROP;
    if (!flag_on) return CR_KEEP;  // (still to be done here; or a newer save of ours is loaded next)
    return e->n_items || !cr_pays(e->flag) ? CR_JOURNAL : CR_UNSURE;
}

// ---- steps set again from our journal without a reward, since this load
#define CR_BARE 512
typedef struct { uint32_t crc[CR_BARE]; int n; } CrBare;
static bool cr_is_bare(const CrBare *b, uint32_t crc) {
    for (int i = 0; i < b->n; i++) if (b->crc[i] == crc) return true;
    return false;
}
static void cr_bare_add(CrBare *b, uint32_t crc) {
    if (b->n < CR_BARE && !cr_is_bare(b, crc)) b->crc[b->n++] = crc;
}
static void cr_bare_drop(CrBare *b, uint32_t crc) {
    for (int i = 0; i < b->n; i++) if (b->crc[i] == crc) { b->crc[i] = b->crc[--b->n]; return; }
}
// Our journal's bare step and a partner's copy of it that has (or announces) a reward: both wait, neither replaces the other.
static bool cr_beside(const CrBare *b, uint32_t crc, bool a_restore, bool b_restore, int copy_items) {
    return a_restore != b_restore && copy_items > 0 && cr_is_bare(b, crc);
}
// A partner's copy of a step that is on here: its reward is still owed to us.
static bool cr_bare_owed(const CrBare *b, uint32_t crc, int journal_items, int copy_items) {
    return copy_items > 0 && journal_items <= 0 && cr_is_bare(b, crc);
}

// ---- the autosave asked after a reward or a purchase
#define CR_SAVE_SETTLE 4000000000ull   // (what comes together is saved together)
#define CR_SAVE_CALM 2000000000ull
#define CR_SAVE_EVERY 60000000000ull   // between two saves, whoever made the last one
#define CR_SAVE_RETRY 15000000000ull
typedef struct {
    uint64_t first_ns, want_ns;  // the first and the last thing no save has yet (0: none)
    uint64_t begun_ns, last_ns, retry_ns, calm_ns;
} CrSave;
static void cr_save_want(CrSave *s, uint64_t now) {
    s->want_ns = now;
    if (!s->first_ns) s->first_ns = now;
}
static void cr_save_begun(CrSave *s, uint64_t now) { s->begun_ns = s->last_ns = now; }
static void cr_save_done(CrSave *s) {  // (what came after its beginning is not in it)
    if (s->begun_ns && s->want_ns < s->begun_ns) s->first_ns = s->want_ns = 0;
    else if (s->begun_ns) s->first_ns = s->want_ns;
    s->begun_ns = 0;
}
static void cr_save_loaded(CrSave *s) { s->first_ns = s->want_ns = s->begun_ns = s->calm_ns = 0; }
static bool cr_save_due(CrSave *s, uint64_t now, bool can) {
    if (!can) { s->calm_ns = 0; return false; }
    if (!s->calm_ns) s->calm_ns = now;
    return s->first_ns && now - s->first_ns >= CR_SAVE_SETTLE && now - s->calm_ns >= CR_SAVE_CALM &&
           (!s->last_ns || now - s->last_ns >= CR_SAVE_EVERY) && now >= s->retry_ns;
}
static void cr_save_asked(CrSave *s, uint64_t now, bool ok) {
    if (ok) s->last_ns = now;
    else s->retry_ns = now + CR_SAVE_RETRY;
}
