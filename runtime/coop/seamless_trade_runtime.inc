// Seamless G6. File worker -> game thread rendezvous. No guest calls on the file worker.
#include "seamless_trade_store.h"
#include "seamless_trade_io.h"
static pthread_mutex_t st_lock = PTHREAD_MUTEX_INITIALIZER;
static StStore st_store;
// (real game of 2027-01-01, N1: 759 ms and 283 ms of a still picture right after an autosave) The ledger's receipt is read
// back, hashed and written through to the disk. That is done on threads of their own, under st_lock: while one works, what runs
// every frame passes its turn (st_enter) instead of waiting for the disk, and what must come after it waits (st_disk_wait).
static int st_disk;  // (atomic) threads at work
static int st_slow_ms;  // (dev: `coop sv slow <ms>`, a disk this slow)
static bool st_enter(void) {  // false: busy, this frame does without
    if (__atomic_load_n(&st_disk, __ATOMIC_ACQUIRE)) return false;
    return !pthread_mutex_trylock(&st_lock);  // (a thread may have begun just now)
}
static void st_disk_wait(void) {
    while (__atomic_load_n(&st_disk, __ATOMIC_ACQUIRE)) plat_sleep_until_ns(plat_now_ns() + 1000000ull);
}
static uint64_t st_generation;
static uint8_t st_written_hash[32];
static char st_paths[HS_SLOTS][1100];
static int st_loaded_slot = -1;
static bool st_none;               // this playthrough never had a ledger (looked once per load, co-op off)
static bool st_accept;             // `coop trade accept`, or the menu: for the save being played only
static StLog st_before;            // `accept`: the ledger as we knew it, when the pouch had been put right with it
static bool st_early;              // opened by a save, before G7 had looked at the loaded one
static void st_open_profile(bool create);  // (seamless_progress.inc)
static uint32_t st_load_gen;       // loads so far
static bool st_gifts_on(void) {
    static int on = -1;
    return sw_on_c(SEAMLESS_TRADE, &on);
}
static bool sg_on(void) {  // (DROPLEDGER, seamless_ground.inc: things left on the ground, in the same ledger)
    static int on = -1;
    return sw_on_c(DROPLEDGER, &on);
}
static void sg_frame(StStore *s, bool saved_now);  // (seamless_ground.inc)
static bool st_enabled(void) { return st_gifts_on() || sg_on(); }

void seamless_trade_open(StWrite *w, const char *path) {
    if (!st_enabled()) return;
    pthread_mutex_lock(&st_lock);
    if (st_store.log.file) {
        for (int i = 0; i < HS_SLOTS; ++i) {
            if (strcmp(path, st_paths[i])) continue;
            if (!st_store.epoch || st_store.closed) st_stop(&st_store);
            else {
                w->epoch = st_store.epoch;
                w->slot = i;
                st_store.opened = true;
                uc_sha256_init(&w->hash);
            }
            break;
        }
    }
    pthread_mutex_unlock(&st_lock);
}

void seamless_trade_ready(StWrite *w, const uint8_t hash[32]) {
    __atomic_add_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);
    pthread_mutex_lock(&st_lock);
    if (!st_prepare(&st_store, w->epoch, w->slot, hash)) LOG("[seamless] G6: receipt of slot %d not written ahead\n", w->slot);
    pthread_mutex_unlock(&st_lock);
    __atomic_sub_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);
}

void seamless_trade_closed(StWrite *w, bool ok) {
    pthread_mutex_lock(&st_lock);
    if (w->epoch && w->epoch == st_store.epoch &&
        st_closed(&st_store, w->epoch, w->slot, ok && !w->bad && w->bytes == ST_SAVE_BYTES))
        uc_sha256_final(&w->hash, st_written_hash);
    pthread_mutex_unlock(&st_lock);
}

static void st_game_begin(void) {
    st_disk_wait();
    pthread_mutex_lock(&st_lock);
    // (a save made before the ledger is open, on arrival or without co-op, needs its receipt too)
    if (st_enabled() && !st_store.stream && !st_store.failed && !st_none) st_open_profile(false);
    if (st_store.log.file && !st_store.frozen && !st_store.epoch) sg_frame(&st_store, true);  // (what was just picked up or dropped, before the save)
    if (st_store.log.file) st_begin_save(&st_store, ++st_generation);
    pthread_mutex_unlock(&st_lock);
}
static void st_game_drop(void) {  // the save that was asked wrote nothing
    st_disk_wait();
    pthread_mutex_lock(&st_lock);
    st_drop(&st_store);
    pthread_mutex_unlock(&st_lock);
}

static void *st_finish_run(void *p) {
    int slot = (int)(intptr_t)p, slow = __atomic_load_n(&st_slow_ms, __ATOMIC_RELAXED);
    pthread_mutex_lock(&st_lock);
    if (slow) plat_sleep_until_ns(plat_now_ns() + (uint64_t)slow * 1000000ull);
    if (st_store.epoch) {
        bool ok = slot >= 0 && slot < HS_SLOTS && st_store.closed && st_store.slot == slot;
        if (!ok || !st_publish(&st_store, slot, st_paths[slot], st_written_hash)) {
            st_stop(&st_store);
            LOG("[seamless] G6 stopped: unverified save close (slot %d)\n", slot);
        } else LOG("[seamless] G6: published slot %d at journal offset %ld\n", slot, st_store.log.end);
    }
    pthread_mutex_unlock(&st_lock);
    __atomic_sub_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);
    return NULL;
}
static void st_game_finish(int slot) {
    pthread_t t;
    __atomic_add_fetch(&st_disk, 1, __ATOMIC_ACQ_REL);  // (before the thread runs: the ledger stays closed until it is done)
    if (pthread_create(&t, NULL, st_finish_run, (void *)(intptr_t)slot)) st_finish_run((void *)(intptr_t)slot);
    else pthread_detach(t);
}

static void st_game_load(int slot) {
    st_disk_wait();
    pthread_mutex_lock(&st_lock);
    st_loaded_slot = slot, st_load_gen++;
    st_none = st_accept = false;
    st_shutdown(&st_store);
    st_free(&st_before.ledger);
    pthread_mutex_unlock(&st_lock);
}
RT_ON_RESET(seamless_trade_reset) { st_game_load(-1); }
