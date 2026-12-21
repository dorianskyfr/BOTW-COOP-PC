// Seamless G6. File worker -> game thread rendezvous. No guest calls on the file worker.
#include "seamless_trade_store.h"
#include "seamless_trade_io.h"
static pthread_mutex_t st_lock = PTHREAD_MUTEX_INITIALIZER;
static StStore st_store;
static uint64_t st_generation;
static uint8_t st_written_hash[32];
static char st_paths[HS_SLOTS][1100];
static int st_loaded_slot = -1;
static bool st_enabled(void) {
    const char *v = getenv("SAVAGEWIND_COOP_SEAMLESS_TRADE");
    return v && !strcmp(v, "1");
}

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
                uc_sha256_init(&w->hash);
            }
            break;
        }
    }
    pthread_mutex_unlock(&st_lock);
}

void seamless_trade_closed(StWrite *w, bool ok) {
    pthread_mutex_lock(&st_lock);
    if (w->epoch && w->epoch == st_store.epoch &&
        st_closed(&st_store, w->epoch, w->slot, ok && !w->bad && w->bytes == ST_SAVE_BYTES))
        uc_sha256_final(&w->hash, st_written_hash);
    pthread_mutex_unlock(&st_lock);
}

static void st_game_begin(void) {
    pthread_mutex_lock(&st_lock);
    if (st_store.log.file) st_begin_save(&st_store, ++st_generation);
    pthread_mutex_unlock(&st_lock);
}

static void st_game_finish(int slot) {
    pthread_mutex_lock(&st_lock);
    if (st_store.epoch) {
        bool ok = slot >= 0 && slot < HS_SLOTS && st_store.closed && st_store.slot == slot;
        if (!ok || !st_publish(&st_store, slot, st_paths[slot], st_written_hash)) {
            st_stop(&st_store);
            LOG("[seamless] G6 stopped: unverified save close (slot %d)\n", slot);
        } else LOG("[seamless] G6: published slot %d at journal offset %ld\n", slot, st_store.log.end);
    }
    pthread_mutex_unlock(&st_lock);
}

static void st_game_load(int slot) {
    pthread_mutex_lock(&st_lock);
    st_loaded_slot = slot;
    st_shutdown(&st_store);
    pthread_mutex_unlock(&st_lock);
}
RT_ON_RESET(seamless_trade_reset) { st_game_load(-1); }
