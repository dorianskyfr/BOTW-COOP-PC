// Seamless G6: game-thread owner. The FS worker only reports writes under the same mutex.
#ifndef SEAMLESS_TRADE_STORE_H
#define SEAMLESS_TRADE_STORE_H
#include "seamless_trade_save.h"
#include "seamless_trade_io.h"
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef _WIN32
#include <share.h>
__declspec(dllimport) int __stdcall MoveFileExA(const char *, const char *, unsigned long);
#else
#include <sys/file.h>
#endif

typedef struct {
    StLog log;
    FILE *stream; // retained even if st_commit poisons log.file
    char base[768];
    bool frozen, failed, closed;
    bool opened;     // the running save has opened its file
    bool ready;      // its receipt is already written (.next)
    bool was_frozen; // before the running save
    bool verified;   // the pouch and the ledger agreed once since the load
    long prefix;
    int slot;
    uint64_t epoch;
} StStore;

static void st_shutdown(StStore *s) {
    if (s->stream) fclose(s->stream);
    st_free(&s->log.ledger);
    *s = (StStore){0};
}

static bool st_stop(StStore *s) {
    s->failed = s->frozen = true;
    s->log.file = NULL;
    return false;
}

// Never truncate an existing file or silently recreate a missing ledger on restore.
static bool st_acquire(StStore *s, const char *path, const StOwner *owner, bool create) {
    if (s->stream || s->failed || strlen(path) >= sizeof s->base) return false;
    if (create) {
        // A surviving marker (even a pending publication) rules out a fresh profile.
        static const char *const tail[] = {"", ".tmp", ".next"};
        for (int i = 0; i < 8 * 3; ++i) {
            char marker[800];
            struct stat sb;
            snprintf(marker, sizeof marker, "%s.%d.mark%s", path, i / 3, tail[i % 3]);
            if (!stat(marker, &sb) || errno != ENOENT) return st_stop(s);
        }
    }
    strcpy(s->base, path);
#ifdef _WIN32
    int fd = _sopen(path, _O_BINARY | _O_RDWR | (create ? _O_CREAT | _O_EXCL : 0), _SH_DENYWR, 0600);
#else
    int fd = open(path, O_RDWR | (create ? O_CREAT | O_EXCL : 0), 0600);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) {
        close(fd);
        return false;
    }
#endif
    if (fd < 0) return false;
    s->stream = fdopen(fd, "r+b");
    if (!s->stream) {
        close(fd);
        return false;
    }
    if (!st_open(&s->log, s->stream, owner, create, 0, NULL)) return st_stop(s);
    s->frozen = true; // wait for a verified load or first full save
    return true;
}

// The save that was starting wrote nothing (the game refused it): as if it had not been asked.
static bool st_drop(StStore *s) {
    if (!s->epoch) return true;
    if (s->opened || s->closed) return st_stop(s);
    s->epoch = 0;
    s->frozen = s->was_frozen;
    return true;
}

static bool st_begin_save(StStore *s, uint64_t epoch) {
    if (s->epoch && !st_drop(s)) return false;
    if (!s->log.file || !epoch || (s->frozen && s->log.ledger.n)) return st_stop(s);
    s->was_frozen = s->frozen;
    s->frozen = true;
    s->closed = s->opened = s->ready = false;
    s->epoch = epoch;
    s->prefix = s->log.end;
    return true;
}

static bool st_closed(StStore *s, uint64_t epoch, int slot, bool complete) {
    if (!complete || !epoch || epoch != s->epoch || s->closed || slot < 0 || slot >= 8) return st_stop(s);
    s->slot = slot;
    s->closed = true;
    return true;
}

static bool st_move_file(const char *from, const char *to) {
#ifdef _WIN32
    return MoveFileExA(from, to, 1 | 8) != 0; // replace existing, write through
#else
    if (rename(from, to)) return false;
    char dirname[832];
    snprintf(dirname, sizeof dirname, "%s", to);
    char *slash = strrchr(dirname, '/');
    if (slash) *slash = 0;
    int dir = open(slash ? (*dirname ? dirname : "/") : ".", O_RDONLY | O_DIRECTORY);
    bool ok = dir >= 0 && fsync(dir) == 0;
    if (dir >= 0) close(dir);
    return ok;
#endif
}

static bool st_file_hash(const char *path, uint8_t hash[32]) {
    FILE *f = fopen(path, "rb");
    bool ok = f && !fseek(f, 0, SEEK_END) && ftell(f) == ST_SAVE_BYTES && st_hash_stream(f, ST_SAVE_BYTES, hash);
    if (f) fclose(f);
    return ok;
}

// The receipt of a save with this content, whole on the disk under <marker><tail>.
static bool st_write_mark(StStore *s, int slot, const char *tail, const uint8_t hash[32]) {
    char tmp[832], out[832];
    snprintf(tmp, sizeof tmp, "%s.%d.mark.tmp", s->base, slot);
    snprintf(out, sizeof out, "%s.%d.mark%s", s->base, slot, tail);
    FILE *f = fopen(tmp, "w+b");
    bool ok = f && st_mark_hash(&s->log, hash, f);
    if (f && fclose(f)) ok = false;
    return ok && st_move_file(tmp, out);
}

// The save file is about to be complete: its receipt waits beside the old one, which stays true until then. A failure here
// is not one of the save: st_publish writes it again.
static bool st_prepare(StStore *s, uint64_t epoch, int slot, const uint8_t hash[32]) {
    if (!s->log.file || !epoch || epoch != s->epoch || s->closed || slot < 0 || slot >= 8 || s->prefix != s->log.end) return false;
    s->ready = st_write_mark(s, slot, ".next", hash);
    return s->ready;
}

static bool st_publish(StStore *s, int slot, const char *path, const uint8_t expected[32]) {
    uint8_t actual[32];
    if (!s->log.file || !s->epoch || !s->closed || slot != s->slot || s->prefix != s->log.end || !expected ||
        !st_file_hash(path, actual) || memcmp(actual, expected, 32)) return st_stop(s);
    char marker[800], next[832];
    snprintf(marker, sizeof marker, "%s.%d.mark", s->base, slot);
    snprintf(next, sizeof next, "%s.next", marker);
    if ((!s->ready && !st_write_mark(s, slot, ".next", expected)) || !st_move_file(next, marker)) return st_stop(s);
    s->epoch = 0;
    s->closed = s->frozen = s->opened = s->ready = false;
    s->verified = true;
    s->log.covered = s->prefix;
    return true;
}

// As long as nothing was ever given, every save agrees with the ledger: each one here gets its receipt now, so an old save
// loaded later is known. A receipt that already covers trades is left as it is.
static void st_first_marks(StStore *s, const char *const path[8]) {
    if (!s->log.file || s->epoch || s->log.ledger.n) return;
    for (int i = 0; i < 8; i++) {
        char marker[800], line[24] = "";
        uint8_t hash[32], known[32] = {0};
        snprintf(marker, sizeof marker, "%s.%d.mark", s->base, i);
        errno = 0;
        FILE *f = fopen(marker, "rb");
        if (!f && errno != ENOENT) continue;
        bool other = f && (!fgets(line, sizeof line, f) || strtol(line, NULL, 10) != s->log.end);
        bool have = f && !other && fread(known, 1, 32, f) == 32;
        if (f) fclose(f);
        if (!other && path[i] && st_file_hash(path[i], hash) && !(have && !memcmp(hash, known, 32))) st_write_mark(s, i, "", hash);
    }
}

static bool st_check_slot(StStore *s, int slot, const char *path) {
    if (!s->log.file || s->epoch || slot < 0 || slot >= 8) return st_stop(s);
    char marker[800], next[832];
    snprintf(marker, sizeof marker, "%s.%d.mark", s->base, slot);
    snprintf(next, sizeof next, "%s.next", marker);
    FILE *save = fopen(path, "rb");
    StLedger scratch = {0};
    int32_t *delta = calloc(ST_MAX, sizeof *delta);
    StOwner owner = s->log.owner;
    bool ok = false;
    for (int k = 0; k < 2 && !ok; k++) {
        FILE *in = fopen(k ? next : marker, "rb");
        ok = save && in && delta && st_restore(&s->log, s->stream, &owner, save, in, &scratch, delta);
        if (in) fclose(in);
        // (the game stopped between the end of the save and its receipt taking the place of the old one)
        if (ok && k) ok = st_move_file(next, marker);
    }
    // The save predates (or outlives) some trades: the game thread applies what it lacks (seamless_trade_give.inc).
    s->log.n_owed = 0;
    ok = ok && st_owe(&s->log, delta);
    free(delta);
    st_free(&scratch);
    if (save) fclose(save);
    if (!ok) return st_stop(s);
    s->frozen = false;
    s->verified = true;
    return true;
}

// A fresh profile may wait for its first verified save. Once there is a receipt,
// validate it even when the ledger still contains only its header.
static bool st_resume_slot(StStore *s, int slot, const char *path) {
    if (!s->log.file || !s->frozen || s->epoch) return st_stop(s);
    if (!s->log.ledger.n) {
        if (slot < 0 || slot >= 8) return true;
        char marker[800];
        struct stat sb;
        snprintf(marker, sizeof marker, "%s.%d.mark", s->base, slot);
        if (stat(marker, &sb) && errno == ENOENT) return true;
    }
    return path && slot >= 0 && slot < 8 ? st_check_slot(s, slot, path) : st_stop(s);
}

// The player's own decision (`coop trade accept`, or the menu): this save has no receipt (made without the mod, or copied)
// and is taken as it is. Trades start again from here; nothing is added or removed. `before`: the ledger as this game knew it
// when it stopped after the pouch had been put right (the disk failed): what was still owed then stays owed.
static bool st_trust(StStore *s, const StLog *before) {
    if (!s->log.file || !s->frozen || s->epoch) return st_stop(s);
    s->log.n_owed = 0;
    if (before) {
        int32_t *delta = calloc(ST_MAX, sizeof *delta);
        bool ok = delta && st_reload_plan(&s->log.ledger, &before->ledger, delta);
        for (int i = 0; ok && i < before->n_owed; i++)
            ok = st_owe_add(&s->log.ledger, before->owed[i].tid, before->owed[i].d * before->owed[i].left, delta);
        ok = ok && st_owe(&s->log, delta);
        free(delta);
        if (!ok) return st_stop(s);
    }
    s->frozen = false;
    s->verified = true;
    return true;
}

static int st_record(StStore *s, const StTrade *t, int to, int64_t now) {
    if (!s->log.file) return -2;
    if (s->frozen) return -1;
    int rc = st_commit(&s->log, t, to, now);
    if (rc == -2) st_stop(s);
    return rc;
}
#endif
