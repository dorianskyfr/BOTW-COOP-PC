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
        for (int i = 0; i < 8; ++i) {
            char marker[800];
            struct stat sb;
            snprintf(marker, sizeof marker, "%s.%d.mark", path, i);
            if (!stat(marker, &sb) || errno != ENOENT) return st_stop(s);
            strcat(marker, ".tmp");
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

static bool st_begin_save(StStore *s, uint64_t epoch) {
    if (!s->log.file || s->epoch || !epoch || (s->frozen && s->log.ledger.n)) return st_stop(s);
    s->frozen = true;
    s->closed = false;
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

static bool st_publish(StStore *s, int slot, const char *path, const uint8_t expected[32]) {
    if (!s->log.file || !s->epoch || !s->closed || slot != s->slot || s->prefix != s->log.end)
        return st_stop(s);
    char marker[800], tmp[832];
    snprintf(marker, sizeof marker, "%s.%d.mark", s->base, slot);
    snprintf(tmp, sizeof tmp, "%s.tmp", marker);
    FILE *save = fopen(path, "rb");
    if (!save) return st_stop(s);
    uint8_t actual[32];
    if (!expected || fseek(save, 0, SEEK_END) || ftell(save) != ST_SAVE_BYTES ||
        !st_hash_stream(save, ST_SAVE_BYTES, actual) || memcmp(actual, expected, 32)) {
        fclose(save);
        return st_stop(s);
    }
    FILE *out = fopen(tmp, "w+b");
    char line[24];
    bool ok = out && st_mark(&s->log, save, out) && !fseek(out, 0, SEEK_SET) && fgets(line, sizeof line, out) &&
              fread(actual, 1, 32, out) == 32 && !memcmp(actual, expected, 32);
    if (out && fclose(out)) ok = false;
    if (fclose(save)) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExA(tmp, marker, 1 | 8) != 0; // replace existing, write through
#else
    if (ok) ok = rename(tmp, marker) == 0;
    if (ok) {
        char *slash = strrchr(tmp, '/');
        if (slash) *slash = 0;
        int dir = open(slash ? (*tmp ? tmp : "/") : ".", O_RDONLY | O_DIRECTORY);
        ok = dir >= 0 && fsync(dir) == 0;
        if (dir >= 0) close(dir);
    }
#endif
    if (!ok) return st_stop(s);
    s->epoch = 0;
    s->closed = s->frozen = false;
    return true;
}

static bool st_check_slot(StStore *s, int slot, const char *path) {
    if (!s->log.file || s->epoch || slot < 0 || slot >= 8) return st_stop(s);
    char marker[800];
    snprintf(marker, sizeof marker, "%s.%d.mark", s->base, slot);
    FILE *save = fopen(path, "rb"), *in = fopen(marker, "rb");
    StLedger scratch = {0};
    int8_t *delta = calloc(ST_MAX, 1);
    StOwner owner = s->log.owner;
    bool ok = save && in && delta && st_restore(&s->log, s->stream, &owner, save, in, &scratch, delta);
    // The save predates (or outlives) some trades: the game thread applies what it lacks (seamless_trade_give.inc).
    s->log.n_owed = 0;
    for (int i = 0; ok && i < s->log.ledger.n; i++) {
        if (!delta[i]) continue;
        ok = s->log.n_owed < ST_OWED_MAX;
        if (!ok) break;
        StOwed *o = &s->log.owed[s->log.n_owed++];
        strcpy(o->tid, s->log.ledger.t[i].tid), o->d = delta[i];
    }
    free(delta);
    st_free(&scratch);
    if (save) fclose(save);
    if (in) fclose(in);
    if (!ok) return st_stop(s);
    s->frozen = false;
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

// The player's own decision (`coop trade accept`): this save has no receipt (made without the mod, or copied) and is taken
// as it is. Trades start again from here; nothing is added or removed.
static bool st_trust(StStore *s) {
    if (!s->log.file || !s->frozen || s->epoch) return st_stop(s);
    s->log.n_owed = 0;
    s->frozen = false;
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
