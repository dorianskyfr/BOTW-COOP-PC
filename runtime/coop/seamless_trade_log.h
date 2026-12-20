// Seamless G6. One owner per binary update stream. The caller owns and closes the stream.
// Use a separate file per playthrough, mode and local identity. Never recreate a missing
// journal when a loaded save already references one.
#ifndef SEAMLESS_TRADE_LOG_H
#define SEAMLESS_TRADE_LOG_H
#include "seamless_trade.h"
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

typedef struct {
    char uid[ST_ID_LEN], play[ST_ID_LEN];
    int mode;
} StOwner;

typedef struct {
    StOwner owner;
    StLedger ledger;
    FILE *file;
    long end;
} StLog;

static bool st_sync(FILE *file) {
    if (fflush(file)) return false;
#ifdef _WIN32
    return _commit(_fileno(file)) == 0;
#else
    return fsync(fileno(file)) == 0;
#endif
}

static bool st_owned(const StOwner *owner, const StTrade *t) {
    return st_trade_ok(t) && !strcmp(owner->uid, t->role == ST_GIVER ? t->giver : t->receiver);
}

// Load all records and optionally reconstruct the precise prefix recorded for a slot.
// A damaged tail is never skipped: until repaired we cannot know who owns the item.
static bool st_open(StLog *log, FILE *file, const StOwner *owner, bool create, long offset, StLedger *saved) {
    char header[ST_LINE], line[ST_LINE];
    log->file = NULL;
    if (!file || !st_id_ok(owner->uid) || !st_id_ok(owner->play) || (owner->mode != 0 && owner->mode != 1))
        return false;
    snprintf(header, sizeof header, "G6-1\t%s\t%s\t%d\n", owner->uid, owner->play, owner->mode);
    if (create) {
        if (saved || fseek(file, 0, SEEK_END) || ftell(file) != 0 || fputs(header, file) == EOF || !st_sync(file))
            return false;
    }
    if (fseek(file, 0, SEEK_SET) || !fgets(line, sizeof line, file) || strcmp(line, header)) return false;
    log->owner = *owner;
    log->ledger.n = 0;
    bool found = !saved;
    for (;;) {
        log->end = ftell(file);
        if (log->end < 0) return false;
        if (saved && log->end == offset) {
            *saved = log->ledger;
            found = true;
        }
        if (!fgets(line, sizeof line, file)) break;
        StTrade t;
        if (!st_parse(line, &t) || !st_owned(owner, &t) || st_apply(&log->ledger, &t, t.state, t.time) != 1)
            return false;
    }
    if (!found || ferror(file) || fseek(file, 0, SEEK_END)) return false;
    log->file = file;
    return true;
}

// 1 persisted, 0 retry, -1 rejected, -2 storage failure (stop and reopen before retrying).
// No pouch action or acknowledgment may follow an uncertain write.
static int st_commit(StLog *log, const StTrade *t, int to, int64_t now) {
    if (!log->file) return -2;
    if (!st_owned(&log->owner, t)) return -1;
    int n = log->ledger.n, k = st_find(&log->ledger, t->tid);
    StTrade previous;
    if (k >= 0) previous = log->ledger.t[k];
    int moved = st_apply(&log->ledger, t, to, now);
    if (moved != 1) return moved;
    char line[ST_LINE];
    int len = st_format(&log->ledger.t[k < 0 ? n : k], line, sizeof line);
    FILE *f = log->file;
    if (len <= 0 || len >= ST_LINE || fseek(f, 0, SEEK_END) || ftell(f) != log->end ||
        fwrite(line, 1, (size_t)len, f) != (size_t)len || !st_sync(f) || ftell(f) != log->end + len) {
        log->ledger.n = n;
        if (k >= 0) log->ledger.t[k] = previous;
        log->file = NULL;
        return -2;
    }
    log->end += len;
    return 1;
}
#endif
