// Part of runtime/coop_net.c (included after CoopEvent; everything here runs with coop_net.c's `lock` held).
// BOTW Seamless Coop: the queues of the reliable events never lose one that matters.
//
// Before (2026-12-26, tests/test_coop_netload.c): 128 places per link, 8 events under way at a time. With delay and
// losses the queue filled up; an event the host passed on to a guest whose queue was full was lost although its
// sender had been told it had arrived (8 players, 40 ms, 3% loss: three quarters of them).
// Now the queue grows as needed. Effects that are over in a second are still refused past EVQ_SOFT, so they never delay
// the rest. EVQ_HARD bounds the memory: a player who is that far behind is let go (evq_full_player in coop_net.c) and
// comes back as a new session, which catches up from the journal, instead of staying with a hole nobody knows of.
// Up to EVQ_WINDOW events are under way at a time; each is sent again only when its answer is late (evq_pick), and
// the receiver keeps those that arrive before a missing one (EvHold). The packets are the same as before.
#pragma once
#define EVQ_SOFT 128     // events waiting on a link above which short-lived effects are refused
#ifndef EVQ_HARD
#define EVQ_HARD 8192    // events waiting on a link at most (1 MB)
#endif
#define EVQ_WINDOW 128   // events under way at most
#define EVQ_BURST 4      // event packets per link and send turn at most

typedef struct { uint64_t at; uint8_t tries; } EvSent;  // when an event was last sent, and how often (up to 255)
typedef struct {
    CoopEvent *base;  // (malloc) `cap` places; the events are base[head .. head + count)
    EvSent *sent;     // (outgoing queues) beside base
    int cap, head;
} EvStore;
typedef struct { CoopEvent e[EVQ_WINDOW]; bool used[EVQ_WINDOW]; } EvHold;

// Effects nobody misses a second later. Everything else counts as lasting: a new type is safe by default.
static bool evq_effect(uint16_t type) {
    switch (type & 0xff) {
    case COOP_EV_AREAFX: case COOP_EV_BEAM: case COOP_EV_ARROW_FLY: case COOP_EV_BULLET: case COOP_EV_CRITTER:
    case COOP_EV_FIRE: case COOP_EV_GRASSFIRE: case COOP_EV_LIGHTNING: case COOP_EV_DROPBOLT: case COOP_EV_TREE_LIVE:
    case COOP_EV_PING: case COOP_EV_VITALS:
    case 214: case 216: case 218:  // (Seamless SKY, DRAGON, HORSE: where things are now, told again all the time)
        return true;
    }
    return false;
}
// Room for one more event at the end; `*q` follows base + head. False: no memory, or `most` are waiting.
static bool evq_room(EvStore *s, CoopEvent **q, int count, int most, bool sending) {
    if (count >= most) return false;
    if (s->head + count < s->cap) return true;
    if (s->head > 0 && count <= s->cap / 2) {  // (the front half is free: move down, seldom enough to cost nothing)
        memmove(s->base, s->base + s->head, sizeof *s->base * (size_t)count);
        if (s->sent) memmove(s->sent, s->sent + s->head, sizeof *s->sent * (size_t)count);
    } else {
        int cap = s->cap ? s->cap * 2 : 64;
        CoopEvent *b = malloc(sizeof *b * (size_t)cap);
        EvSent *t = sending ? malloc(sizeof *t * (size_t)cap) : NULL;
        if (!b || (sending && !t)) { free(b), free(t); return false; }
        if (count) memcpy(b, s->base + s->head, sizeof *b * (size_t)count);
        if (count && t) memcpy(t, s->sent + s->head, sizeof *t * (size_t)count);
        free(s->base), free(s->sent);
        s->base = b, s->sent = t, s->cap = cap;
    }
    s->head = 0, *q = s->base;
    return true;
}
static void evq_drop(EvStore *s, CoopEvent **q, int *count, int n) {  // the n oldest are done
    s->head += n, *count -= n;
    if (!*count) {
        s->head = 0;
        if (s->cap > 1024) free(s->base), free(s->sent), s->base = NULL, s->sent = NULL, s->cap = 0;  // (a rush is over)
    }
    *q = s->base ? s->base + s->head : NULL;
}
static void evq_clear(EvStore *s, CoopEvent **q, int *count) { evq_drop(s, q, count, *count); }

// The next events to put into one packet: never sent, or without an answer for `rto_ns`. A short queue sends each event
// a second time on the next turn: a single lost packet then costs 50 ms, not a whole round trip.
static int evq_pick(EvStore *s, const CoopEvent *q, int count, CoopEvent *out, int most, uint64_t now, uint64_t rto_ns) {
    int n = 0, end = count < EVQ_WINDOW ? count : EVQ_WINDOW;
    for (int i = 0; i < end && n < most; i++) {
        EvSent *t = &s->sent[s->head + i];
        uint64_t wait = t->tries == 1 && count <= most ? 0 : t->tries > 4 ? rto_ns * 2 : rto_ns;
        if (t->tries && now - t->at < (wait ? wait : 1)) continue;
        t->at = now;
        if (t->tries < 255) t->tries++;
        out[n++] = q[i];
    }
    return n;
}
