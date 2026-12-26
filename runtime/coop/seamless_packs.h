// BOTW Seamless Coop: which actor packs the mod's files hold, remembered. Tests: tests/test_seamless_packs.c.
//
// Asked for every piece of clothing of every partner in every frame, on the game's main thread, and each time a file was
// opened to know: 1.0 ms per frame with 7 partners (profile of 2026-12-26), and as long as a busy disk takes. The files do
// not change while the game runs: a pack that is there stays known; one that is missing is looked for again after 5 s.
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define SP_SLOTS 1024   // (power of two; a session meets a few dozen names)
#define SP_NAME 61      // (the file name takes 60 characters of the actor's)
#define SP_AGAIN_NS 5000000000ull
typedef struct {
    pthread_mutex_t lock;  // (several of the game's threads ask)
    struct { char name[SP_NAME]; bool have; uint64_t at; } slot[SP_SLOTS];
    int n;
} SpCache;
static bool sp_have(SpCache *c, const char *actor, uint64_t now, bool (*on_disk)(const char *)) {
    size_t len = strnlen(actor, SP_NAME - 1);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) h = (h ^ (uint8_t)actor[i]) * 16777619u;
    pthread_mutex_lock(&c->lock);
    uint32_t k = h % SP_SLOTS;
    while (c->slot[k].name[0] && (strncmp(c->slot[k].name, actor, len) || c->slot[k].name[len])) k = (k + 1) % SP_SLOTS;
    bool known = c->slot[k].name[0] && (c->slot[k].have || now - c->slot[k].at < SP_AGAIN_NS), have = c->slot[k].have;
    pthread_mutex_unlock(&c->lock);
    if (known || !len) return known && have;
    have = on_disk(actor);  // (not under the lock)
    pthread_mutex_lock(&c->lock);
    k = h % SP_SLOTS;
    while (c->slot[k].name[0] && (strncmp(c->slot[k].name, actor, len) || c->slot[k].name[len])) k = (k + 1) % SP_SLOTS;
    if (c->slot[k].name[0] || c->n < SP_SLOTS / 2) {  // (full: asked on the disk, as before)
        if (!c->slot[k].name[0]) c->n++, memcpy(c->slot[k].name, actor, len), c->slot[k].name[len] = 0;
        c->slot[k].have = have, c->slot[k].at = now;
    }
    pthread_mutex_unlock(&c->lock);
    return have;
}
