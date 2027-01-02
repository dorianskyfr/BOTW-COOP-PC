// BOTW Seamless Coop: small files that survive a crash, a full disk or a power cut, and the progress journal's file.
// Plain C, no game: tests/test_seamless_store.c.
//
// - ss_write_file: the whole file or the old one, never a half: a new file beside it, written out to the disk, then put
//   in its place in one step (identity, playthrough, roster, a journal rewritten).
// - The journal grows by one line per entry. Each line ends with the CRC of what precedes it (a 7th field: versions from
//   before read the first six and ignore it). Lines without one, written by those versions, are still read.
// - A last line cut short is not joined with the next one any more (both were lost). A file with a cut or damaged line
//   is copied to journal.tsv.damaged and written again from what is good.
#pragma once
#include "seamless_journal.h"
#include "seamless_slowdisk.h"
#include <errno.h>
#ifdef _WIN32
#include <io.h>
__declspec(dllimport) int __stdcall MoveFileExA(const char *, const char *, unsigned long);
#else
#include <unistd.h>
#endif

static bool ss_flush(FILE *f) {
    slow_disk();
    if (fflush(f)) return false;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}
static bool ss_replace(const char *from, const char *to) {
#ifdef _WIN32
    return MoveFileExA(from, to, 1 | 8) != 0;  // (replace, write through)
#else
    return rename(from, to) == 0;
#endif
}
static bool ss_write_file(const char *path, const char *data, size_t len) {
    char tmp[760];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return false;
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    ok = ss_flush(f) && ok;
    ok = !fclose(f) && ok;
    if (ok) ok = ss_replace(tmp, path);
    if (!ok) remove(tmp);
    return ok;
}
static bool ss_copy_file(const char *from, const char *to) {
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
    bool ok = a && b;
    char buf[4096];
    for (size_t n; ok && (n = fread(buf, 1, sizeof buf, a)) > 0;) ok = fwrite(buf, 1, n, b) == n;
    if (a) ok = !ferror(a) && ok, fclose(a);
    if (b) ok = ss_flush(b) && ok, ok = !fclose(b) && ok;
    return ok;
}

// An id kept in a small text file, on a line "key=<32 hex digits>". SS_ID_HELD: the file is there but cannot be read
// now (an antivirus, a backup program): the id must not be replaced by a new one. SS_ID_BAD: read, and no id in it.
enum { SS_ID_OK, SS_ID_NONE, SS_ID_HELD, SS_ID_BAD };
static int ss_id_read(const char *path, const char *key, char out[SJ_UID_LEN]) {
    char line[160];
    size_t k = strlen(key);
    out[0] = 0;
    errno = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? SS_ID_NONE : SS_ID_HELD;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, key, k) && line[k] == '=' && sj_uid_ok(line + k + 1)) snprintf(out, SJ_UID_LEN, "%s", line + k + 1);
    }
    bool held = ferror(f) != 0;
    fclose(f);
    return held ? SS_ID_HELD : out[0] ? SS_ID_OK : SS_ID_BAD;
}
static int ss_id_file(const char *path, const char *key, char out[SJ_UID_LEN], void (*wait_ms)(int)) {
    int r = ss_id_read(path, key, out);
    for (int i = 0; r == SS_ID_HELD && i < 20; i++) wait_ms(25), r = ss_id_read(path, key, out);
    if (r == SS_ID_BAD) {  // (kept beside it before a new one is made)
        char kept[760];
        snprintf(kept, sizeof kept, "%s.damaged", path);
        ss_copy_file(path, kept);
    }
    return r;
}

// ---- the journal's lines
#define SS_LINE 720
static int ss_format(const SjEntry *e, char *out, size_t cap, SjCrcFn crc) {
    int n = sj_format(e, out, cap);
    if (n <= 1 || (size_t)n + 10 >= cap) return -1;
    out[n - 1] = 0;  // (the line without its end)
    return n - 1 + snprintf(out + n - 1, cap - (size_t)n + 1, "\t%08x\n", (unsigned)crc(out));
}
static bool ss_parse(const char *line, SjEntry *e, SjCrcFn crc) {
    char buf[SS_LINE];
    if (snprintf(buf, sizeof buf, "%s", line) >= (int)sizeof buf) return false;
    buf[strcspn(buf, "\r\n")] = 0;
    int tabs = 0;
    for (const char *p = buf; *p; p++) tabs += *p == '\t';
    if (tabs >= 6) {
        char *last = strrchr(buf, '\t'), *end;
        unsigned long want = strtoul(last + 1, &end, 16);
        if (*end || end - last != 9) return false;
        *last = 0;
        if ((uint32_t)want != crc(buf)) return false;
    }
    return sj_parse(buf, e, crc);
}
typedef struct { int lines, bad; bool cut, found, unreadable; } SsRead;
// Reads a journal file into `j` (added to what it holds). unreadable: the file is there but could not be read (held by
// another program...): it must not be written over.
static SsRead ss_journal_read(SjJournal *j, const char *path, SjCrcFn crc) {
    SsRead r = {0};
    errno = 0;
    FILE *f = fopen(path, "rb");
    if (!f) {
        r.unreadable = errno != ENOENT;
        return r;
    }
    r.found = true;
    char line[SS_LINE];
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        if (line[0] == '#' || line[0] == '\n') continue;
        r.lines++;
        SjEntry e;
        bool whole = n && line[n - 1] == '\n';
        if (!whole) r.cut = true;
        if (!whole || !ss_parse(line, &e, crc)) { r.bad++; continue; }
        int k = sj_add(j, e.kind, e.flag, e.items, e.n_items, e.origin, e.time, crc, NULL);
        sj_set_who(j, k, e.who);
    }
    r.unreadable = ferror(f) != 0;
    fclose(f);
    return r;
}
static bool ss_journal_append_many(const char *path, const SjJournal *j, const int *at, int count, SjCrcFn crc) {
    FILE *f = fopen(path, "ab");
    if (!f) return false;
    bool ok = true;
    for (int i = 0; i < count && ok; i++) {
        char line[SS_LINE];
        int n = ss_format(&j->e[at[i]], line, sizeof line, crc);
        ok = n > 0 && fwrite(line, 1, (size_t)n, f) == (size_t)n;
    }
    return !fclose(f) && ok;
}
static bool ss_journal_append(const char *path, const SjEntry *e, SjCrcFn crc) {
    char line[SS_LINE];
    int n = ss_format(e, line, sizeof line, crc);
    if (n <= 0) return false;
    FILE *f = fopen(path, "ab");
    if (!f) return false;
    bool ok = fwrite(line, 1, (size_t)n, f) == (size_t)n;
    return !fclose(f) && ok;
}
static bool ss_journal_write(const char *path, const SjJournal *j, SjCrcFn crc) {
    size_t cap = (size_t)j->n * SS_LINE + 1, n = 0;
    char *all = malloc(cap);
    if (!all) return false;
    bool ok = true;
    for (int i = 0; i < j->n && ok; i++) {
        int m = ss_format(&j->e[i], all + n, cap - n < SS_LINE ? cap - n : SS_LINE, crc);
        ok = m > 0;
        if (ok) n += (size_t)m;
    }
    ok = ok && ss_write_file(path, all, n);
    free(all);
    return ok;
}
// Opens a journal: reads it and, when a line was cut or damaged, keeps the file as it was beside it and writes it again
// from the good lines. False: it could not be put right (the caller tries again later).
static bool ss_journal_open(SjJournal *j, const char *path, SjCrcFn crc, SsRead *r) {
    *r = ss_journal_read(j, path, crc);
    if (r->unreadable) return false;
    if (!r->bad && !r->cut) return true;
    char kept[760];
    snprintf(kept, sizeof kept, "%s.damaged", path);
    return ss_copy_file(path, kept) && ss_journal_write(path, j, crc);
}

// ---- the entries received, waiting to be applied here
// A partner's entry: `want` items follow it, one message each. Two partners may both send the same entry: the items are
// the first one's only (they were added up: a reward twice), and it is not applied before they are all here.
typedef struct {
    int origin;
    uint64_t session;
    uint8_t want, got;
    bool ended;  // the sender went on to another entry: the missing items do not come any more
} SsFrom;
static bool ss_item_take(SjEntry *e, SsFrom *from, const char *name, int32_t count) {
    if (from->got >= from->want) return false;
    from->got++;
    if (!sj_name_ok(name, SJ_ITEM_LEN) || count <= 0 || count > 999 || e->n_items >= SJ_ITEMS) return false;
    for (int i = 0; i < e->n_items; i++)
        if (!strcmp(e->items[i].name, name)) return false;
    snprintf(e->items[e->n_items].name, SJ_ITEM_LEN, "%s", name);
    e->items[e->n_items++].count = count;
    return true;
}
enum { SS_READY, SS_WAIT, SS_LATE, SS_DROP };
// session_now: the sender's connection now (0: gone). An entry whose sender left before its items is dropped: the sender
// starts its whole journal again when it comes back. One still without them is never applied, however long it takes
// (after 60 s it was, and the reward was lost for good): SS_WAIT: the later entries wait behind it (the order of the
// steps); SS_LATE: this one alone goes on waiting.
static int ss_items_state(const SsFrom *from, uint64_t session_now, uint64_t waited_ns) {
    if (from->got >= from->want) return SS_READY;
    if (from->ended || (from->session && session_now != from->session)) return SS_DROP;
    return waited_ns < 60000000000ull ? SS_WAIT : SS_LATE;
}
// The same entry comes while one waits already. SS_SAME: that one will do (whole, or our own journal's). SS_AGAIN: the
// same sender starts it again: its items from the first one on. SS_OTHER: the one waiting may never be applied (its items
// are not here, or its sender is not trusted): this copy is kept beside it, and the first one applied ends the others.
// have: the items the waiting one holds; want: how many this copy announces. A copy with more of them is never SS_SAME: a
// step held live whose sender crashed before its reward, or one from a journal that lost it (ss_poorer).
enum { SS_SAME, SS_AGAIN, SS_OTHER };
static bool ss_poorer(const SsFrom *a, int have, int want) { return have < want && a->want < want; }
static int ss_copy_of(const SsFrom *waiting, bool restore, bool trusted, int origin, int have, int want) {
    if (restore) return SS_SAME;
    bool whole = waiting->got >= waiting->want && !ss_poorer(waiting, have, want);
    if (waiting->origin == origin) return whole ? SS_SAME : SS_AGAIN;
    return whole && trusted ? SS_SAME : SS_OTHER;
}
// An item the game holds once. Two steps finished together may both name it in the journal (the Zora armour with
// Water_Relic_ArmorSend and ZoraMini_DiveChallenge_Ready): the second one gives nothing. Orbs, seeds, arrows... add up.
static bool ss_item_single(const char *name) {
    if (!strcmp(name, "Obj_DungeonClearSeal") || !strcmp(name, "Obj_KorokNuts")) return false;
    return !strncmp(name, "Obj_", 4) || !strncmp(name, "Armor_", 6) || !strcmp(name, "PlayerStole2");
}
