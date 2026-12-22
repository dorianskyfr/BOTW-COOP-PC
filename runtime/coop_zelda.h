// (BOTW Seamless Coop, Sprint 8, ZELDACALL) Zelda's voice calls heard by every player: the decisions, without the game
// (runtime/coop/zelda.inc does the game side; tests/test_coop_zelda.c).
//
// One call = one id. A player "has heard" a call when its flag was already on the first time we saw their world (their
// save), when it came on during their own scene, or once we played it for them. Only a call announced by a player who
// just heard it is ever queued, so a reconnection never replays the old ones.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { ZC_FIRST_BEAST, ZC_FOUR_BEASTS, ZC_COUNT };
#define ZC_VER 1
#define ZC_RESEND_NS 20000000000ull    // the player who heard it repeats the announcement (lost message, short drop)
#define ZC_RESEND_FOR_NS 180000000000ull
#define ZC_EXPIRE_NS 900000000000ull   // never free for 15 minutes: too old to make sense
#define ZC_FREE_NS 2000000000ull       // free this long before a call starts (also the silence between two calls)

typedef struct ZcWire { uint8_t ver, id, pad[2]; } ZcWire;

typedef struct ZcCall {
    bool seen, flag, heard, pending;
    int8_t origin;
    uint64_t at_ns;               // when the announcement came
    uint64_t announce_ns, sent_ns;  // our own announcement: first and latest send (0: none)
} ZcCall;
typedef struct ZcState { ZcCall call[ZC_COUNT]; uint64_t free_since_ns; } ZcState;

static inline void zc_heard(ZcState *s, int id) { s->call[id].heard = true, s->call[id].pending = false; }

// Every frame in the world. `flag`: the game's own "already played" state; `own_scene`: a scene of ours that contains
// this call is running. True: our player has just heard it, tell the others.
static inline bool zc_watch(ZcState *s, int id, bool flag, bool own_scene, uint64_t now) {
    ZcCall *k = &s->call[id];
    if (!k->seen) {
        k->seen = true, k->flag = flag;
        if (flag) k->heard = true;  // (from the save)
        return false;
    }
    bool rose = flag && !k->flag;
    k->flag = flag;
    if (!rose || !own_scene) return false;  // (a flag shared by a partner: not heard here)
    bool first = !k->heard;
    zc_heard(s, id);
    if (first) k->announce_ns = now;
    return first;
}

// True when our announcement is due (first send, then the repeats).
static inline bool zc_send_due(ZcState *s, int id, uint64_t now) {
    ZcCall *k = &s->call[id];
    if (!k->announce_ns) return false;
    if (now - k->announce_ns > ZC_RESEND_FOR_NS) { k->announce_ns = k->sent_ns = 0; return false; }
    if (k->sent_ns && now - k->sent_ns < ZC_RESEND_NS) return false;
    k->sent_ns = now;
    return true;
}

// A partner's announcement. True: newly queued here. Anything malformed, heard or already queued changes nothing.
static inline bool zc_receive(ZcState *s, const void *data, int len, int origin, uint64_t now) {
    ZcWire w;
    if (len != (int)sizeof w || origin < 0) return false;
    memcpy(&w, data, sizeof w);
    if (w.ver != ZC_VER || w.id >= ZC_COUNT) return false;
    ZcCall *k = &s->call[w.id];
    if (k->heard || k->pending) return false;
    k->pending = true, k->origin = (int8_t)origin, k->at_ns = now;
    return true;
}

// (MOONBACK) The last blood moon this save lived, against the host's count: true when one was missed in this session.
static inline bool zc_moon_missed(uint64_t was_session, uint16_t was, uint64_t session, uint16_t serial) {
    uint16_t d = (uint16_t)(serial - was);
    return was_session == session && d && d < 0x8000;
}

// The call to start now, or -1. `free_now`: nothing else has our player's attention; `ready` (bits): the calls that fit
// our progress. Oldest first, one at a time.
static inline int zc_next(ZcState *s, bool free_now, uint32_t ready, uint64_t now) {
    if (!free_now) s->free_since_ns = 0;
    else if (!s->free_since_ns) s->free_since_ns = now;
    int best = -1;
    for (int i = 0; i < ZC_COUNT; i++) {
        ZcCall *k = &s->call[i];
        if (k->pending && now - k->at_ns > ZC_EXPIRE_NS) k->pending = false;
        if (!k->pending || !k->seen || !(ready >> i & 1)) continue;
        if (best < 0 || k->at_ns < s->call[best].at_ns) best = i;
    }
    return s->free_since_ns && now - s->free_since_ns >= ZC_FREE_NS ? best : -1;
}
