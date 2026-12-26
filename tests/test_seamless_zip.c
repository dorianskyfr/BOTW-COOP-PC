// Packed datagrams (runtime/coop/seamless_zip.h): back exactly as they were, never larger, and nothing written outside
// whatever arrives.
#include <stdio.h>
#include <stdlib.h>
#include "coop/seamless_zip.h"
static int fails;
#define CHECK(c) do { if (!(c)) { if (fails++ < 10) printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
static unsigned r32(void) { static unsigned s = 12345; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
int main(void) {
    unsigned char in[1500], z[1500], out[1504];
    for (int t = 0; t < 200000; t++) {
        int len = 1 + (int)(r32() % 1472), full = (int)(r32() % 101);
        for (int i = 0; i < len;) {  // (runs of zeros and of anything)
            int run = 1 + (int)(r32() % 200);
            bool zero = (int)(r32() % 100) >= full;
            for (; run-- && i < len; i++) in[i] = zero ? 0 : (unsigned char)r32();
        }
        int n = sz_pack(in, len, z, sizeof z);
        CHECK(n < len);
        if (!n) continue;
        memset(out, 0xaa, sizeof out);
        CHECK(sz_unpack(z, n, out, len) == len && !memcmp(in, out, (size_t)len) && out[len] == 0xaa);
        CHECK(sz_unpack(z, n, out, len - 1) == -1);  // (no room)
        CHECK(sz_unpack(z, n - 1, out, 1472) == -1 || n - 1 <= SZ_HEAD);
        for (int k = 0; k < 4; k++) z[SZ_HEAD + r32() % (unsigned)(n - SZ_HEAD)] = (unsigned char)r32();  // (damaged)
        out[1472] = 0x55;
        int d = sz_unpack(z, n, out, 1472);
        CHECK(d <= 1472 && out[1472] == 0x55);
    }
    memset(in, 0, sizeof in);
    CHECK(sz_pack(in, 1464, z, sizeof z) == SZ_HEAD + 12);
    printf("test_seamless_zip: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
