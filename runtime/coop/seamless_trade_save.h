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

static bool st_digests(FILE *save, FILE *journal, long end, uint8_t digest[64]) {
    return save && !fseek(save, 0, SEEK_END) && st_hash_stream(save, ftell(save), digest) &&
           st_hash_stream(journal, end, digest + 32);
}

// Marker format: decimal offset followed by LF and exactly two raw SHA-256 values.
static bool st_mark(const StLog *log, FILE *save, FILE *marker) {
    uint8_t digest[64];
    if (!log->file || !marker || !save || marker == log->file || marker == save ||
        fseek(marker, 0, SEEK_END) || ftell(marker) != 0 ||
        fseek(log->file, 0, SEEK_END) || ftell(log->file) != log->end ||
        !st_digests(save, log->file, log->end, digest)) return false;
    return fprintf(marker, "%ld\n", log->end) > 0 &&
           fwrite(digest, 1, sizeof digest, marker) == sizeof digest && st_sync(marker);
}

// Fail closed. The caller must not apply any delta on failure.
static bool st_restore(StLog *log, FILE *journal, const StOwner *owner, FILE *save, FILE *marker,
                       StLedger *scratch, int8_t delta[ST_MAX]) {
    char line[24], canonical[24];
    uint8_t stored[64], actual[64];
    log->file = NULL;
    if (!marker || !scratch || scratch == &log->ledger || fseek(marker, 0, SEEK_SET) ||
        !fgets(line, sizeof line, marker)) return false;
    long end = strtol(line, NULL, 10);
    snprintf(canonical, sizeof canonical, "%ld\n", end);
    if (end <= 0 || strcmp(line, canonical) || fread(stored, 1, sizeof stored, marker) != sizeof stored ||
        fgetc(marker) != EOF || ferror(marker) || !st_digests(save, journal, end, actual) ||
        memcmp(stored, actual, sizeof stored) || !st_open(log, journal, owner, false, end, scratch)) return false;
    if (st_reload_plan(&log->ledger, scratch, delta)) return true;
    log->file = NULL;
    return false;
}
#endif
