// Seamless: proof of a complete, sequential game_data.sav write on one descriptor.
#ifndef SEAMLESS_TRADE_IO_H
#define SEAMLESS_TRADE_IO_H
#include <stdbool.h>
#include <stdint.h>
#include "../update_crypto.h"
#define ST_SAVE_BYTES 1027248 // verified 1.9.0 profile format; other sizes fail closed
typedef struct {
    uint64_t epoch;
    int slot;
    int64_t bytes;
    bool bad;
    UcSha256 hash;
} StWrite;

void seamless_trade_open(StWrite *w, const char *path);
void seamless_trade_closed(StWrite *w, bool ok);

static inline void st_write_chunk(StWrite *w, const void *buf, int64_t off, int64_t size, int64_t written) {
    if (!w->epoch || w->bad) return;
    if (off != w->bytes || size <= 0 || size > ST_SAVE_BYTES - off || written != size) {
        w->bad = true;
        return;
    }
    uc_sha256_update(&w->hash, buf, (size_t)size);
    w->bytes += size;
}
#endif
