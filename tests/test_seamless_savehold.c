// A save that begins while a disk thread works on the trade ledger is held, not waited for (rc.5.1):
// runtime/coop/seamless_trade_runtime.inc (the real file), real threads, the real store in a temp folder. No game.
//   clang -O1 -Wall -Wno-unused-function -Iruntime tests/test_seamless_savehold.c runtime/update_crypto.c -lpthread
//     -o build/tests/test_seamless_savehold.exe
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define ST_SAVE_BYTES 16384
#include "coop/seamless_trade_store.h"

// ---- what the .inc takes from the rest of the runtime
#define LOG(...) printf(__VA_ARGS__)
#define HS_SLOTS 8
#define SEAMLESS_TRADE 1
#define DROPLEDGER 2
#define RT_ON_RESET(name) static void name(void)
static bool sw_on_c(int which, int *cache) { (void)which, (void)cache; return true; }
static uint64_t plat_now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
static void plat_sleep_until_ns(uint64_t at) {
    while (plat_now_ns() < at) usleep(1000);
}

#ifndef SAVEHOLD_RUNTIME
#define SAVEHOLD_RUNTIME "coop/seamless_trade_runtime.inc"
#endif
#include SAVEHOLD_RUNTIME

// (the ledger is always open here: never called)
static void st_open_start(bool create) { (void)create, printf("FAIL: st_open_start\n"), exit(1); }

// seamless_ground.inc's part: which notes the save took, and when
static int frames;
static uint32_t took[256];
static int took_n;
static uint64_t frame_generation;
static void sg_frame(StStore *s, SgNote *q, int *n, bool saved_now) {
    (void)s;
    frames++, frame_generation = st_generation;
    for (int i = 0; i < *n && took_n < 256; i++) took[took_n++] = q[i].id;
    if (!saved_now) printf("FAIL: not a save's frame\n"), exit(1);
    *n = 0;
}

static const char *step = "start";
static uint64_t step_ns;  // (when it began: a slow disk and a wait for ever read apart)
static void at(const char *s) { step = s, step_ns = plat_now_ns(); }
#define CHECK(x)                                                                      \
    do {                                                                              \
        if (!(x)) {                                                                   \
            printf("FAIL %s:%d (%s): %s\n", __FILE__, __LINE__, step, #x);            \
            exit(1);                                                                  \
        }                                                                             \
    } while (0)

static void *watchdog(void *p) {
    sleep(9);
    printf("FAIL timeout (9 s) in %s, %llu ms in that step: something waits for ever, or the disk is very slow\n", step,
           (unsigned long long)((plat_now_ns() - step_ns) / 1000000ull));
    fflush(stdout);
    _exit(2);
    return p;
}

static void nap(int ms) { plat_sleep_until_ns(plat_now_ns() + (uint64_t)ms * 1000000ull); }
static int get(int *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void set(int *p, int v) { __atomic_store_n(p, v, __ATOMIC_RELEASE); }

static void note(uint32_t id) { sg_q[sg_n++] = (SgNote){.id = id}; }

static void settle(void) {  // the disk is done, and so is what the last thread did before it let the ledger go
    st_disk_wait();
    pthread_mutex_lock(&st_lock);
    pthread_mutex_unlock(&st_lock);
}

// A disk thread that ends when told to. lock_first: it has the ledger already; else it is counted but has not got it yet.
typedef struct { pthread_t t; bool lock_first; int in, go, done; } Work;
static void *work_run(void *p) {
    Work *w = p;
    if (w->lock_first) pthread_mutex_lock(&st_lock);
    set(&w->in, 1);
    while (!get(&w->go)) nap(1);
    if (!w->lock_first) pthread_mutex_lock(&st_lock);
    st_work_done();
    set(&w->done, 1);
    return NULL;
}
static void work_start(Work *w, bool lock_first) {
    *w = (Work){.lock_first = lock_first};
    __atomic_add_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);  // (before the thread runs, as the runtime does)
    CHECK(!pthread_create(&w->t, NULL, work_run, w));
    while (!get(&w->in)) nap(1);
}
static void work_end(Work *w) {
    set(&w->go, 1);
    pthread_join(w->t, NULL);
}

// the game's file thread
typedef struct { pthread_t t; StWrite w; int done; } Open;
static void *open_run(void *p) {
    Open *o = p;
    seamless_trade_open(&o->w, st_paths[0]);
    set(&o->done, 1);
    return NULL;
}

static void write_save(StWrite *w, int fill) {  // what the file thread does after its open
    static uint8_t data[ST_SAVE_BYTES];
    memset(data, fill, sizeof data);
    CHECK(w->epoch && w->epoch == st_store.epoch);
    FILE *f = fopen(st_paths[w->slot], "wb");
    CHECK(f);
    st_write_ahead(w, data, 0, sizeof data);
    size_t n = fwrite(data, 1, sizeof data, f);
    CHECK(!fclose(f));
    st_write_chunk(w, data, 0, sizeof data, (int64_t)n);
    seamless_trade_closed(w, true);
}

static void forget(void) {  // the begun save writes nothing: as before it
    st_game_drop();
    CHECK(!st_store.epoch && !st_store.failed && !st_store.frozen);
    frames = took_n = 0, sg_n = 0;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_t dog;
    pthread_create(&dog, NULL, watchdog, NULL);

    char dir[600], journal[700];
    const char *tmp = getenv("TEMP");
    snprintf(dir, sizeof dir, "%s/savehold-%d-%llu", tmp ? tmp : "/tmp", (int)getpid(), (unsigned long long)plat_now_ns());
#ifdef _WIN32
    CHECK(!mkdir(dir));
#else
    CHECK(!mkdir(dir, 0700));
#endif
    snprintf(journal, sizeof journal, "%s/ledger", dir);
    for (int i = 0; i < HS_SLOTS; i++) snprintf(st_paths[i], sizeof st_paths[i], "%s/slot%d.sav", dir, i);
    StOwner owner = {"0123456789abcdef0123456789abcdef", "11111111111111111111111111111111", 0};
    CHECK(st_acquire(&st_store, journal, &owner, true));

    at("f: nothing busy");
    uint64_t gen = st_generation;
    st_game_begin();  // (a fresh profile: frozen until its first save)
    CHECK(st_store.epoch == gen + 1 && st_generation == gen + 1 && !st_save_waits && !sg_held_n);
    Open o = {0};
    open_run(&o);
    write_save(&o.w, 1);
    st_game_finish(0);
    settle();
    CHECK(!st_store.epoch && !st_store.frozen && !st_store.failed);
    frames = took_n = 0;
    note(1);
    gen = st_generation;
    st_game_begin();
    CHECK(st_store.epoch == gen + 1 && frames == 1 && took_n == 1 && took[0] == 1 && !sg_n && !st_save_waits);

    at("a: a save right after another, the disk 500 ms");
    Open first = {0};
    open_run(&first);
    write_save(&first.w, 2);
    frames = took_n = 0;
    st_slow_ms = 500;
    st_game_finish(0);
    nap(30);  // (the thread has the ledger and sleeps)
    note(10);
    gen = st_generation;
    uint64_t t0 = plat_now_ns();
    st_game_begin();
    uint64_t ms = (plat_now_ns() - t0) / 1000000ull;
    printf("st_game_begin while busy: %llu ms\n", (unsigned long long)ms);
    CHECK(ms < 50);
    CHECK(get(&st_disk) == 1 && st_save_waits && !frames && st_generation == gen && sg_held_n == 1 && !sg_n);
    note(11);
    Open held = {0};
    CHECK(!pthread_create(&held.t, NULL, open_run, &held));
    nap(100);
    CHECK(!get(&held.done));
    pthread_join(held.t, NULL);
    CHECK((plat_now_ns() - t0) / 1000000ull >= 350);
    st_slow_ms = 0;
    settle();
    CHECK(!st_save_waits && st_generation == gen + 1 && st_store.epoch == gen + 1 && held.w.epoch == gen + 1);
    CHECK(frames == 1 && took_n == 1 && took[0] == 10 && frame_generation == gen);
    CHECK(sg_n == 1 && sg_q[0].id == 11 && !sg_held_n);
    write_save(&held.w, 3);  // the held save goes through to the end
    st_game_finish(0);
    settle();
    CHECK(!st_store.epoch && !st_store.failed && !st_store.frozen);
    frames = took_n = 0, sg_n = 0;

    at("b: held notes and later ones");
    Work w, w2;
    work_start(&w, true);
    note(20), note(21);
    gen = st_generation;
    st_game_begin();
    CHECK(st_save_waits && !st_store.epoch && !frames);
    note(22);
    work_end(&w);
    CHECK(!st_save_waits && !st_disk && st_generation == gen + 1 && st_store.epoch == gen + 1);
    CHECK(frames == 1 && took_n == 2 && took[0] == 20 && took[1] == 21 && sg_n == 1 && sg_q[0].id == 22);
    forget();

    at("c: the file's open waits for the held save (disk thread not yet on the ledger)");
    for (int lock_first = 0; lock_first < 2; lock_first++) {
        work_start(&w, lock_first);
        gen = st_generation;
        st_game_begin();
        Open c = {0};
        CHECK(!pthread_create(&c.t, NULL, open_run, &c));
        nap(100);
        CHECK(!get(&c.done));
        work_end(&w);
        pthread_join(c.t, NULL);
        CHECK(c.done && c.w.epoch == gen + 1 && c.w.slot == 0 && st_store.opened);
        st_store.opened = false;  // (this one writes nothing)
        forget();
    }

    at("d: the game begins every save twice");
    work_start(&w, true);
    note(40);
    gen = st_generation;
    st_game_begin();
    st_game_begin();
    CHECK(st_save_waits && st_generation == gen && sg_held_n == 1);
    work_end(&w);
    CHECK(!st_save_waits && st_generation == gen + 1 && st_store.epoch == gen + 1);
    CHECK(frames == 1 && took_n == 1 && took[0] == 40 && !sg_n && !sg_held_n);
    forget();

    at("e: two disk works, the last one begins the save");
    for (int second_ends_first = 0; second_ends_first < 2; second_ends_first++) {
        work_start(&w, false);
        work_start(&w2, false);
        note(50);
        gen = st_generation;
        st_game_begin();
        work_end(second_ends_first ? &w2 : &w);
        CHECK(get(&st_disk) == 1 && st_save_waits && !st_store.epoch && st_generation == gen && !frames);
        work_end(second_ends_first ? &w : &w2);
        CHECK(!st_disk && !st_save_waits && st_generation == gen + 1 && st_store.epoch == gen + 1);
        CHECK(frames == 1 && took_n == 1 && took[0] == 50);
        forget();
    }

    at("g: a ledger that takes nothing yet (waits for its first save): the notes are not lost");
    work_start(&w, true);
    note(60);
    st_game_begin();
    st_store.frozen = true;
    work_end(&w);
    CHECK(!frames && !st_save_waits && sg_held_n == 1 && sg_held[0].id == 60);
    st_game_drop();
    st_store.frozen = false;
    note(61);
    st_game_begin();  // (the next one writes them, the older first)
    CHECK(frames == 2 && took_n == 2 && took[0] == 60 && took[1] == 61 && !sg_n && !sg_held_n);
    forget();

    at("h: more notes than can be set aside");
    for (int i = 0; i < 100; i++) note(100 + i);
    work_start(&w, true);
    st_game_begin();
    for (int i = 0; i < 100; i++) note(200 + i);
    st_game_begin();
    CHECK(sg_held_n == 128 && sg_n == 72 && sg_held[127].id == 227 && sg_q[0].id == 228);
    work_end(&w);
    CHECK(took_n == 128 && !sg_held_n && sg_n == 72);
    forget();

    at("end");
    st_shutdown(&st_store);
    char path[800];
    static const char *const tail[] = {"", ".tmp", ".next"};
    for (int i = 0; i < HS_SLOTS; i++) {
        remove(st_paths[i]);
        for (int k = 0; k < 3; k++) snprintf(path, sizeof path, "%s.%d.mark%s", journal, i, tail[k]), remove(path);
    }
    remove(journal);
    rmdir(dir);
    printf("savehold: ok\n");
    return 0;
}
