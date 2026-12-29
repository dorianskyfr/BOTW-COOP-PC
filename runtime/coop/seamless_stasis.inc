// Part of runtime/coop.c (included by objects.inc, same translation unit).
// (BOTW Seamless Coop, STASISPUSH) A partner's blows on what our Stasis holds, and one holder when both lock it.
//
// Measured on 2026-12-29 (two games, the ball of Dungeon009): the host's lock, five blows of the guest. In the guest's game
// the ball left at 7.5 m/s, went 2 m and was put back where the host had it; in the host's game it never moved. Now the
// throw the guest's game gives its copy goes to the holder, whose copy gets it too and takes everybody's along. The holder
// stays the same from the lock to the end of the flight. SAVAGEWIND_COOP_STASISPUSH=0: as before.
#include "seamless_stasis.h"
#define COOP_EV_SEAMLESS_PUSH 213
#define SZ_LOOK_NS 700000000ull   // how long after the lock's end our own throw may come
#define SZ_FLY_NS 450000000ull    // how long our copy flies by itself: the holder's answer is on its way
#define SZ_LATE_NS 2000000000ull  // a push that comes later than this after the lock's end is not taken
static bool stasispush_on(void) {
    static int on = -1;
    return sw_on_c(STASISPUSH, &on);
}
static bool stasisend_on(void) {  // SAVAGEWIND_COOP_STASISEND=0: a gear or seesaw let go of thaws at the partner's 1.5 s later
    static int on = -1;
    return sw_on_c(STASISEND, &on);
}
static void rb_fix(Cpu *c, uint64_t rb, bool fixed);
static bool sz_arrow(float out[3]);  // (stasisfx.inc: the arrow our game draws for the blows stored here)
static struct { SzPush p; uint64_t at_ns; } sz_in[8];

static void push_ev(const uint8_t *data, int len) {
    SzPush p;
    if (len != (int)sizeof p) return;
    memcpy(&p, data, sizeof p);
    if (!sz_push_ok(&p)) return;
    int at = 0;
    for (int i = 0; i < 8; i++) {
        if (!sz_in[i].at_ns) { at = i; break; }
        if (sz_in[i].at_ns < sz_in[at].at_ns) at = i;
    }
    sz_in[at].p = p, sz_in[at].at_ns = plat_now_ns();
}
// The holder: what the partners' blows add.
static void sz_take(Cpu *c, struct Obj *o, uint64_t now) {
    for (int i = 0; i < 8; i++) {
        if (!sz_in[i].at_ns) continue;
        if (now - sz_in[i].at_ns > SZ_LATE_NS) { sz_in[i].at_ns = 0; continue; }
        if (sz_in[i].p.hash != o->hash || o->owner != 1 || o->stasis) continue;  // (still held: at its end)
        float v[3];
        if (o->kick_ns && now - o->kick_ns < SZ_LATE_NS && rb_get_linvel(c, o->rb, v)) {
            for (int k = 0; k < 3; k++) v[k] += sz_in[i].p.vel[k];
            if (LD32(o->rb + 0x68) & 0x80000) rb_fix(c, o->rb, false);
            rb_set_linvel(c, o->rb, v);
            o->moved_ns = now;
            LOG("[seamless] stasis: %s %u: a partner's blows push it too (%.1f %.1f %.1f): now %.1f %.1f %.1f\n", o->name, o->hash,
                sz_in[i].p.vel[0], sz_in[i].p.vel[1], sz_in[i].p.vel[2], v[0], v[1], v[2]);
        }
        sz_in[i].at_ns = 0;
    }
}
// Who struck a copy: the throw of our game, once the holder's lock ended. True: our copy flies by itself for now.
static bool sz_struck(Cpu *c, struct Obj *o, uint64_t now) {
    if (o->fly_ns && now < o->fly_ns) return true;
    if (!o->struck || !o->kick_ns) return false;
    float v[3], push[3];
    if (now - o->kick_ns > SZ_LOOK_NS || !rb_get_linvel(c, o->rb, v)) { o->struck = false; return false; }
    bool thrown = sz_push(o->was_vel, v, o->arrow, push);
    memcpy(o->was_vel, v, sizeof v);
    if (!thrown) return false;
    o->struck = false;
    SzPush p = {.hash = o->hash};
    memcpy(p.vel, push, sizeof push);
    bool sent = coop_net_send_event(COOP_EV_SEAMLESS_PUSH, &p, sizeof p);
    LOG("[seamless] stasis: %s %u: our blows threw it (%.1f %.1f %.1f): %s\n", o->name, o->hash, push[0], push[1], push[2],
        sent ? "told to who holds it" : "NOT sent");
    if (sent) o->fly_ns = now + SZ_FLY_NS;
    return sent;
}
