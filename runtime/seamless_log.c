// BOTW Seamless Coop: a busy disk no longer stops the game.
//
// 2026-12-24, two games on a PC whose SATA drive was saturated by other programs: 15 to 45 s without a frame. The hang
// watch showed the game's main thread inside WriteFile, for a line of the log. Ordinary lines (LOG) now go to a queue in
// memory and one thread writes them. A full queue drops lines and says how many; it never waits. Crash reports are still
// written straight to the file by whoever crashes, after what was queued (seamless_log_drain).
#include "seamless_log.h"
#include "rt.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define QUEUE (4u << 20)

static size_t to_file(const char *p, size_t n) { return fwrite(p, 1, n, stderr); }
size_t (*seamless_log_write)(const char *p, size_t n) = to_file;

static char *q;
static size_t head, used;  // the oldest byte, how many wait (the part being written included)
static unsigned long long dropped;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;

static void put(const char *p, size_t n) {  // (lock held, room checked)
    size_t at = (head + used) % QUEUE, first = n < QUEUE - at ? n : QUEUE - at;
    memcpy(q + at, p, first);
    memcpy(q, p + first, n - first);
    used += n;
}
void (*seamless_log_tap)(const char *line, size_t n);  // (runtime/coop_diag.c: the diagnostic journal reads along)
static bool sink(const char *p, size_t n) {
    if (seamless_log_tap) seamless_log_tap(p, n);
    pthread_mutex_lock(&lock);
    if (dropped && QUEUE - used >= n + 128) {
        char s[96];
        int k = snprintf(s, sizeof s, "[log] the disk was too slow: %llu lines left out here\n", dropped);
        put(s, (size_t)k);
        dropped = 0;
    }
    if (dropped || QUEUE - used < n) dropped++;
    else put(p, n);
    pthread_cond_signal(&more);
    pthread_mutex_unlock(&lock);
    return true;
}
static void *writer(void *arg) {
    (void)arg;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!used) pthread_cond_wait(&more, &lock);
        size_t n = used < QUEUE - head ? used : QUEUE - head;
        if (n > 65536) n = 65536;
        const char *p = q + head;
        pthread_mutex_unlock(&lock);
        seamless_log_write(p, n);  // (these bytes stay ours until `used` says otherwise)
        pthread_mutex_lock(&lock);
        head = (head + n) % QUEUE, used -= n;
    }
    return NULL;
}
void seamless_log_start(void) {
    const char *e = getenv("SAVAGEWIND_LOG_THREAD");
    if (q || (e && !strcmp(e, "0"))) return;
    q = malloc(QUEUE);
    pthread_t t;
    if (!q) return;
    if (pthread_create(&t, NULL, writer, NULL)) { free(q), q = NULL; return; }
    pthread_detach(t);
    rt_log_sink = sink;
}
bool seamless_log_drain(unsigned ms) {
    if (!rt_log_sink) return true;
    for (unsigned i = 0;; i++) {
        if (!pthread_mutex_trylock(&lock)) {  // (never waits on it: the thread that crashed may hold it)
            bool empty = !used;
            pthread_mutex_unlock(&lock);
            if (empty) return true;
        }
        if (i >= ms) return false;
        struct timespec ts = {0, 1000000};
        nanosleep(&ts, NULL);
    }
}
