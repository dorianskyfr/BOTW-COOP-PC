// The log's queue (runtime/seamless_log.c): a stopped disk never stops the caller, nothing is lost or mixed up.
// clang -std=gnu11 -march=haswell -Wall -Iruntime tests/test_seamless_log.c runtime/seamless_log.c -o build/tl.exe -lpthread
#include "seamless_log.h"
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdatomic.h>
uint64_t rt_log_bytes;
void rt_log_capped(void) {}
static atomic_bool stopped = true;
static char *got;
static size_t len;
static void ms(int n) { struct timespec t = {n / 1000, n % 1000 * 1000000L}; nanosleep(&t, NULL); }
static size_t slow(const char *p, size_t n) {
    while (atomic_load(&stopped)) ms(1);
    memcpy(got + len, p, n), len += n, got[len] = 0;
    return n;
}
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    got = calloc(1, 32u << 20);
    seamless_log_write = slow;
    seamless_log_start();
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 20000; i++) LOG("line %d\n", i);
    clock_gettime(CLOCK_MONOTONIC, &b);
    double took = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
    OK(took < 1.0);                  // (the disk is stopped all this time)
    OK(!seamless_log_drain(20));
    atomic_store(&stopped, false);
    OK(seamless_log_drain(5000));
    char *p = got;
    for (int i = 0; i < 20000; i++) {
        char w[32];
        int n = snprintf(w, sizeof w, "line %d\n", i);
        OK(!strncmp(p, w, (size_t)n));
        p += n;
    }
    OK(!*p);
    // more than the queue holds: whole lines are left out, and their number is said
    atomic_store(&stopped, true);
    char big[1000];
    memset(big, 'x', sizeof big - 2), big[998] = '\n', big[999] = 0;
    len = 0;
    for (int i = 0; i < 6000; i++) LOG("%s", big);
    atomic_store(&stopped, false);
    OK(seamless_log_drain(5000));
    LOG("after\n");
    OK(seamless_log_drain(5000));
    char *say = strstr(got, "[log] the disk was too slow: ");
    OK(say && atoi(say + 29) > 0 && strstr(say, "after\n"));
    int whole = 0;
    for (p = got; p < say; p += 999) { OK(p[998] == '\n'); whole++; }
    OK(whole + atoi(say + 29) == 6000);
    printf("log queue ok (%.0f ms for 20000 lines, disk stopped)\n", took * 1000);
    return 0;
}
