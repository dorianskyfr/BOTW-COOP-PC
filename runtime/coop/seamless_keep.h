// BOTW Seamless Coop: disk writes that failed wait here and are tried again until they work (a full disk, a file held by an
// antivirus or a backup program). Plain C, no game: tests/test_seamless_store.c.
//
// - Small files (identity, playthrough, roster): the latest contents of each path.
// - A journal left behind when another playthrough was opened: its entries are added to what its file holds, and the
//   file is written again whole.
// - The journal's lines being written out to the disk (ss_flush_*): a failed one is owed again.
#pragma once
#include "seamless_store.h"

typedef struct SkTodo {
    struct SkTodo *next;
    char path[760];
    char *data;    // (a small file) its contents
    size_t len;
    SjJournal *j;  // (a journal) what it must hold
} SkTodo;
static SkTodo *sk_first;

static SkTodo **sk_find(const char *path) {
    SkTodo **at = &sk_first;
    while (*at && strcmp((*at)->path, path)) at = &(*at)->next;
    return at;
}
static void sk_remove(SkTodo **at) {
    SkTodo *t = *at;
    *at = t->next;
    free(t->data), free(t->j), free(t);
}
static SkTodo *sk_new(const char *path) {
    SkTodo **at = sk_find(path);
    if (*at) return *at;
    SkTodo *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    snprintf(t->path, sizeof t->path, "%s", path);
    return *at = t;
}
// Writes a small file; one that cannot be written now is kept and written later. True: it is on the disk.
static bool sk_write(const char *path, const char *data, size_t len) {
    if (ss_write_file(path, data, len)) {
        SkTodo **at = sk_find(path);
        if (*at) sk_remove(at);
        return true;
    }
    char *copy = malloc(len + 1);
    SkTodo *t = copy ? sk_new(path) : NULL;
    if (!t) { free(copy); return false; }
    memcpy(copy, data, len);
    free(t->data);
    t->data = copy, t->len = len;
    return false;
}
static void sk_merge(SjJournal *to, const SjJournal *from, SjCrcFn crc) {
    for (int i = 0; i < from->n; i++) {
        const SjEntry *e = &from->e[i];
        sj_set_who(to, sj_add(to, e->kind, e->flag, e->items, e->n_items, e->origin, e->time, crc, NULL), e->who);
    }
}
// `j` is about to be replaced in memory although its file lacks some of it: a copy is kept until the file has it all.
static bool sk_journal(const char *path, const SjJournal *j, SjCrcFn crc) {
    SkTodo *t = sk_new(path);
    if (!t) return false;
    if (!t->j) t->j = calloc(1, sizeof *t->j);
    if (!t->j) { sk_remove(sk_find(path)); return false; }
    sk_merge(t->j, j, crc);
    return true;
}
// A journal opened again before its owed entries were written: they join it (true: it must be written again whole).
static bool sk_reopen(const char *path, SjJournal *j, SjCrcFn crc) {
    SkTodo **at = sk_find(path);
    if (!*at || !(*at)->j) return false;
    sk_merge(j, (*at)->j, crc);
    sk_remove(at);
    return true;
}
// Tries everything that waits once; returns how many files are still owed.
static int sk_turn(SjCrcFn crc) {
    int left = 0;
    for (SkTodo **at = &sk_first; *at;) {
        SkTodo *t = *at;
        bool ok;
        if (t->j) {
            SjJournal *all = calloc(1, sizeof *all);
            ok = all && !ss_journal_read(all, t->path, crc).unreadable;  // (never written over unread)
            if (ok) sk_merge(all, t->j, crc), ok = ss_journal_write(t->path, all, crc);
            free(all);
        } else ok = ss_write_file(t->path, t->data, t->len);
        if (ok) sk_remove(at);
        else left++, at = &t->next;
    }
    return left;
}

// ---- lines added to a file, written out to the disk by a thread of their own (it may take long)
enum { SK_IDLE, SK_BUSY, SK_DONE, SK_FAILED, SK_GONE };  // (GONE: there is no such file any more)
typedef struct {
    int state;       // (atomic) the thread moves BUSY to DONE / FAILED / GONE, the game thread everything else
    char path[760];  // (the thread's while BUSY)
    bool owed;       // the current file has lines not written out yet
} SkFlush;
// The thread's part. flush: true, or false with errno.
static void sk_flush_run(SkFlush *f, bool (*flush)(const char *)) {
    errno = 0;
    bool ok = flush(f->path);
    __atomic_store_n(&f->state, ok ? SK_DONE : errno == ENOENT ? SK_GONE : SK_FAILED, __ATOMIC_RELEASE);
}
// The game thread's: takes the result; a failure is owed again. Returns the state it was in (SK_IDLE too when the file is
// not the current one any more: sk_flush_pending had it kept another way).
static int sk_flush_result(SkFlush *f, const char *current) {
    int was = __atomic_load_n(&f->state, __ATOMIC_ACQUIRE);
    if (was == SK_IDLE || was == SK_BUSY) return was;
    bool same = !strcmp(f->path, current);
    if (was == SK_FAILED && same) f->owed = true;
    __atomic_store_n(&f->state, SK_IDLE, __ATOMIC_RELEASE);
    return same ? was : SK_IDLE;
}
// Whether the file may still lack something on the disk (another one is about to become the current one).
static bool sk_flush_pending(const SkFlush *f) {
    int was = __atomic_load_n(&f->state, __ATOMIC_ACQUIRE);
    return f->owed || (was != SK_IDLE && was != SK_DONE);
}
// Before the thread is started; the lines added from here on are owed anew.
static void sk_flush_begin(SkFlush *f, const char *path) {
    snprintf(f->path, sizeof f->path, "%s", path);
    f->owed = false;
    __atomic_store_n(&f->state, SK_BUSY, __ATOMIC_RELEASE);
}
