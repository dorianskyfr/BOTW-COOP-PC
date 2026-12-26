// Datagrams with their runs of zeros packed (most of a state packet is empty places: 1464 bytes, right at what an
// internet path takes in one piece). Only sent to a player whose game said it reads them (CoopZipHello); the packet
// itself, its checks and the protocol are unchanged. No game code: tests/test_seamless_zip.c.
//   "SWZ1", u16 length of the packet, then: 0..127: that many + 1 bytes follow as they are; 128..255: 1..128 zeros
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define SZ_HEAD 6
#define SZ_MAGIC 0x315a5753u        // "SWZ1"
#define SZ_HELLO_MAGIC 0x485a5753u  // "SWZH"
#ifndef SZ_HELLO_REJOINS
#define SZ_HELLO_REJOINS 0x100u  // (in version) a second hello: it comes back by itself (seamless_rejoin.inc)
#endif
typedef struct { uint32_t magic, version; uint64_t session; } CoopZipHello;

// The packed packet in out (0: it would not be shorter, or does not fit).
static int sz_pack(const unsigned char *in, int len, unsigned char *out, int cap) {
    if (len <= SZ_HEAD || len > 0xffff) return 0;
    if (cap > len - 1) cap = len - 1;
    uint32_t magic = SZ_MAGIC;
    if (cap < SZ_HEAD) return 0;
    memcpy(out, &magic, 4);
    out[4] = (unsigned char)len, out[5] = (unsigned char)(len >> 8);
    int o = SZ_HEAD, i = 0;
    while (i < len) {
        int z = 0;
        while (i + z < len && z < 128 && !in[i + z]) z++;
        if (z >= 2 || (z && i + z == len)) {
            if (o >= cap) return 0;
            out[o++] = (unsigned char)(127 + z), i += z;
            continue;
        }
        int s = i, n = 0;  // (as they are, up to the next two zeros)
        while (i < len && n < 128 && !(!in[i] && (i + 1 == len || !in[i + 1]))) i++, n++;
        if (o + 1 + n > cap) return 0;
        out[o++] = (unsigned char)(n - 1);
        memcpy(out + o, in + s, (size_t)n), o += n;
    }
    return o;
}
static bool sz_is(const unsigned char *in, int n) {
    uint32_t magic;
    return n > SZ_HEAD && (memcpy(&magic, in, 4), magic == SZ_MAGIC);
}
// Its length, -1: not a whole packed packet.
static int sz_unpack(const unsigned char *in, int n, unsigned char *out, int cap) {
    if (!sz_is(in, n)) return -1;
    int len = in[4] | in[5] << 8, o = 0;
    if (len > cap) return -1;
    for (int i = SZ_HEAD; i < n;) {
        int c = in[i++], k = c < 128 ? c + 1 : c - 127;
        if (k > len - o) return -1;
        if (c < 128) {
            if (k > n - i) return -1;
            memcpy(out + o, in + i, (size_t)k), i += k;
        } else memset(out + o, 0, (size_t)k);
        o += k;
    }
    return o == len ? len : -1;
}
