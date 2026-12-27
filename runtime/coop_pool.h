// The reserve of life an enemy gets back in Expert (Master) mode, one for all players (BOTW Seamless Coop,
// runtime/coop/seamless_pool.inc). Rules only: no game access, tested by tests/test_seamless_pool.c.
//
// The game does not raise the life of an enemy left alone: it fills a reserve beside it (up to 0.3 of its full life), and
// a hit empties that reserve before it touches the life. Each game had its own: what one player took off it was still
// there for the others. Now the game that runs the enemy has the real one: the others show it, and tell what they took.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define POOL_REPEAT_NS 1000000000ull  // a wounded enemy's reserve is told again this often (who comes late)
#define POOL_STALE_NS 12000000000ull  // no news for this long: the copy's own game fills it
#define POOL_HOLD_NS 1000000000ull    // after our own hit: the runner's older value is not shown
#define POOL_WRITE 1                  // the game's reserve is to be written
#define POOL_WAIT 2                   // the game's wait before it fills again starts again
#define POOL_WIRE_VER 1
#define POOL_WIRE_N 14
enum { POOL_VALUE = 1, POOL_TAKEN = 2 };

typedef struct {
    bool known;                         // last is the reserve of the present actor
    int32_t last;                       // as we last saw or wrote it
    int32_t owed;                       // taken off it by our player's hits on a copy, not told yet
    int32_t take;                       // taken by the others' hits, not taken off ours yet
    int32_t told, rx;                   // the runner's value last told, last heard
    uint64_t told_ns, rx_ns, hit_ns;
} PoolSide;
typedef struct { uint32_t hash; uint16_t amount; uint8_t kind, pad; } PoolItem;
typedef struct { uint8_t ver, n, pad[2]; PoolItem item[POOL_WIRE_N]; } PoolWire;
#define POOL_WIRE_LEN(n) ((int)(4 + (n) * (int)sizeof(PoolItem)))

// One frame of one enemy that lives here. pool: the game's reserve, changed when POOL_WRITE is returned. ours: a drop is our
// player's doing (not a burn or a knock-down the copy takes with the runner's: that one counts there).
static inline int pool_step(PoolSide *s, int32_t *pool, int32_t most, bool mine, bool ours, uint64_t now) {
    int r = 0;
    if (s->known && *pool < s->last && !mine) {
        if (ours) s->owed += s->last - *pool, s->hit_ns = now;
        else *pool = s->last, r = POOL_WRITE;
    }
    if (mine) {
        if (s->take > 0 && *pool > 0) {
            *pool = *pool > s->take ? *pool - s->take : 0;
            r = POOL_WRITE | POOL_WAIT;
        }
        s->rx_ns = 0;
    } else if (s->rx_ns && now - s->rx_ns < POOL_STALE_NS && (!s->hit_ns || now - s->hit_ns > POOL_HOLD_NS)) {
        int32_t v = s->rx > most ? most : s->rx;
        if (*pool != v) *pool = v, r = POOL_WRITE;
    }
    s->take = 0;
    s->last = *pool, s->known = true;
    return r;
}
// The runner's value is to be told: it changed, or it is time to repeat it.
static inline bool pool_tell(const PoolSide *s, bool wounded, uint64_t now) {
    if (!s->known) return false;
    if (s->last != s->told) return true;
    return (wounded || s->last > 0) && now - s->told_ns > POOL_REPEAT_NS;
}
static inline bool pool_wire_ok(const PoolWire *w, int len) {
    if (len < POOL_WIRE_LEN(1) || w->ver != POOL_WIRE_VER || !w->n || w->n > POOL_WIRE_N || len != POOL_WIRE_LEN(w->n)) return false;
    for (int i = 0; i < w->n; i++)
        if (!w->item[i].hash || (w->item[i].kind != POOL_VALUE && w->item[i].kind != POOL_TAKEN)) return false;
    return true;
}
static inline void pool_hear(PoolSide *s, const PoolItem *i, bool mine, uint64_t now) {
    if (i->kind == POOL_TAKEN) {
        if (mine) s->take += i->amount;
    } else if (!mine) {
        s->rx = i->amount, s->rx_ns = now;
    }
}
