// Seamless G6. Bind the state of a completed save to a specific journal prefix.
// Detects accidental rollback or replacement, not intentional tampering.
// The caller supplies independent binary streams, freezes trades while saving,
// and publishes the new marker atomically only after the save is closed.
#ifndef SEAMLESS_TRADE_SAVE_H
#define SEAMLESS_TRADE_SAVE_H

#include "seamless_trade_log.h"
#include "../update_crypto.h"

static bool st_hash_stream(FILE *f, long bytes, uint8_t digest[32]) {
    uint8_t buf[4096];
    UcSha256 hash;
    if (!f || fseek(f, 0, SEEK_SET) || bytes <= 0) return false;
    uc_sha256_init(&hash);
    while (bytes) {
        size_t n = bytes > (long)sizeof buf ? sizeof buf : (size_t)bytes;
        if (fread(buf, 1, n, f) != n) return false;
        uc_sha256_update(&hash, buf, n);
        bytes -= (long)n;
    }
    uc_sha256_final(&hash, digest);
    return !ferror(f);
}

// Marker format: decimal offset followed by LF, two raw SHA-256 values (save, ledger up to the offset), then one line per change
// still owed to that save: the trade's id, + or -, and how many units are left when it is not the whole of it.
static bool st_mark_hash(const StLog *log, const uint8_t save[32], FILE *marker) {
    uint8_t ledger[32];
    if (!log->file || !marker || marker == log->file || fseek(marker, 0, SEEK_END) || ftell(marker) != 0 ||
        !st_sync(log->file) || fseek(log->file, 0, SEEK_END) || ftell(log->file) != log->end || !st_hash_stream(log->file, log->end, ledger))
        return false;
    if (fprintf(marker, "%ld\n", log->end) <= 0 || fwrite(save, 1, 32, marker) != 32 || fwrite(ledger, 1, 32, marker) != 32)
        return false;
    for (int i = 0; i < log->n_owed; i++) {
        const StOwed *o = &log->owed[i];
        int k = st_find(&log->ledger, o->tid);
        if (k < 0 || o->left < 1 || o->left > log->ledger.t[k].count) return false;
        char left[16] = "";
        if (o->left != log->ledger.t[k].count) snprintf(left, sizeof left, "%d", (int)o->left);
        if (fprintf(marker, "%s%c%s\n", o->tid, o->d > 0 ? '+' : '-', left) < 34) return false;
    }
    return st_sync(marker);
}
static bool st_mark(const StLog *log, FILE *save, FILE *marker) {
    uint8_t digest[32];
    return save && marker != save && !fseek(save, 0, SEEK_END) && st_hash_stream(save, ftell(save), digest) &&
           st_mark_hash(log, digest, marker);
}

// Fail closed. The caller must not apply any delta on failure.
static bool st_restore(StLog *log, FILE *journal, const StOwner *owner, FILE *save, FILE *marker,
                       StLedger *scratch, int32_t delta[ST_MAX]) {
    char line[24], canonical[24];
    uint8_t stored[64], actual[64];
    log->file = NULL;
    if (!marker || !scratch || scratch == &log->ledger || fseek(marker, 0, SEEK_SET) ||
        !fgets(line, sizeof line, marker)) return false;
    long end = strtol(line, NULL, 10);
    snprintf(canonical, sizeof canonical, "%ld\n", end);
    if (end <= 0 || strcmp(line, canonical) || fread(stored, 1, sizeof stored, marker) != sizeof stored) return false;
    long rows = ftell(marker);
    if (rows < 0 || !save || fseek(save, 0, SEEK_END) || !st_hash_stream(save, ftell(save), actual) ||
        !st_hash_stream(journal, end, actual + 32) || memcmp(stored, actual, sizeof stored) ||
        !st_open(log, journal, owner, false, end, scratch)) return false;
    bool ok = st_reload_plan(&log->ledger, scratch, delta) && !fseek(marker, rows, SEEK_SET);
    for (char row[48]; ok && fgets(row, sizeof row, marker);) {
        char sign = strlen(row) >= 34 ? row[32] : 0, back[48];
        ok = sign == '+' || sign == '-';
        if (!ok) break;
        row[32] = 0;
        int k = st_find(&log->ledger, row);
        int32_t left = k < 0 ? 0 : row[33] == '\n' ? log->ledger.t[k].count : (int32_t)strtol(row + 33, NULL, 10);
        snprintf(back, sizeof back, "%d\n", (int)left);
        ok = left >= 1 && (row[33] == '\n' || !strcmp(back, row + 33)) &&
             st_owe_add(&log->ledger, row, sign == '+' ? left : -left, delta);
    }
    ok = ok && !ferror(marker);
    if (ok) log->covered = end;
    else log->file = NULL;
    return ok;
}
#endif
