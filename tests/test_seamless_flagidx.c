// The remembered place of a flag (runtime/coop/seamless_flagidx.h) against looking through the whole list.
#include <stdio.h>
#include <stdlib.h>
#include "coop/seamless_flagidx.h"
#define N 5000
static uint32_t list[2][N];
static struct FlagIdx x;
static uint32_t slow(const uint32_t *l, uint32_t n, uint32_t crc) {
    for (uint32_t i = 0; i < n; i++)
        if (l[i] == crc) return i;
    return FI_ABSENT;
}
static int looked;
static uint32_t look(const uint32_t *l, uint32_t n, uint32_t crc) {  // (as gdt_get_bool)
    uint64_t id = (uint64_t)(uintptr_t)l;
    uint32_t at = fi_get(&x, crc, id, n);
    if (at == FI_ABSENT) return at;
    if (at != FI_NONE && l[at] == crc) return at;
    looked++;
    at = slow(l, n, crc);
    fi_put(&x, crc, at, id, n);
    return at;
}
int main(void) {
    int bad = 0;
    srand(7);
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < N; i++) list[k][i] = (uint32_t)rand() * 2654435761u ^ (uint32_t)rand();
    for (int i = 0; i < 300000; i++) {  // (two lists that take turns, growing: the answer is always the list's own)
        const uint32_t *l = list[i / 50000 & 1];
        uint32_t n = i % 50000 < 20000 ? N / 2 : N;
        uint32_t crc = rand() % 4 ? list[rand() & 1][rand() % N] : (uint32_t)rand() % 64;
        if (look(l, n, crc) != slow(l, n, crc)) bad++;
    }
    looked = 0;
    for (int i = 0; i < 1000; i++) bad += look(list[0], N, list[0][4321]) != 4321, bad += look(list[0], N, 5) != slow(list[0], N, 5);
    bad += looked > 3;  // (then remembered, also that the list has no such flag: that one empties what an older list left)
    fi_put(&x, 0, 0, 1, N);  // (crc 0, place 0)
    bad += fi_get(&x, 0, 1, N) != 0;
    // read whole once: every name is then known at once, and what it has not is still told apart
    bad += !fi_whole(&x, 77, N) || fi_whole(&x, 77, N);
    for (uint32_t i = 0; i < N; i++) fi_put(&x, list[1][i], i, 77, N);
    int miss = 0;
    for (uint32_t i = 0; i < N; i++) miss += fi_get(&x, list[1][i], 77, N) == FI_NONE;
    bad += miss > N / 20;
    fi_put(&x, 5, FI_ABSENT, 77, N);
    bad += fi_get(&x, 5, 77, N) != FI_ABSENT || fi_get(&x, list[1][N - 1], 77, N) != N - 1;
    printf("test_seamless_flagidx: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
