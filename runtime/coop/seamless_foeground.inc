// Part of runtime/coop.c (same translation unit), before enemies_frame.inc.
// (BOTW Seamless Coop, FOEGROUND) An enemy under the ground on one screen (real game of 2026-12-28).
//
// A copy that follows is moved by writing its body's position; its physics keeps the fall speed it gathers meanwhile. Given back
// to its own physics with that speed (a hand-over: 289 in that game) it can go through the ground at once; STALHEADFALL found
// this for loose skulls only. So the speed is cleared at every hand-over. And an enemy we run that is seen under a floor it stood
// on a moment ago is put back on that floor (three times at most, said in the log): not a correction of every frame.
// SAVAGEWIND_COOP_FOEGROUND=0: off.
#include "seamless_foeground.h"
static struct { uint32_t hash; FgSpot s; } fg_tab[64];
static bool looks_world_ray(Cpu *c, const float from[3], const float to[3], float hit_pos[3]);
static bool foeground_on(void) {
    static int on = -1;
    return sw_on_c(FOEGROUND, &on);
}
static uint64_t fg_rb(struct Enemy *e, uint64_t *body) {
    *body = enemy_body_kept(e);
    if (!in_guest(*body) || LD64(*body) != RIGID_BODY_VT) return 0;
    uint64_t rb = LD64(*body + 0x18);
    return in_guest(rb) && LD64(rb + 0x78) == *body && !(LD32(rb + 0x68) & 0x80000) ? rb : 0;
}
static void fg_settle(Cpu *c, struct Enemy *e, const char *why) {
    if (!foeground_on() || e->animal || !fg_kind(e->name) || !in_guest(e->actor) || (int32_t)LD32(e->actor + ENEMY_LIFE) <= 0) return;
    uint64_t body, rb = fg_rb(e, &body);
    float v[3];
    static const float zero[3] = {0, 0, 0};
    if (!rb || !rb_get_linvel(c, rb, v) || !(v[1] < -0.5f || v[1] > 0.5f)) return;
    rb_set_linvel(c, rb, zero);
    LOG("[seamless] foeground: %s %u: speed %.1f %.1f %.1f gathered while it followed, cleared (%s)\n", e->name, e->hash, v[0], v[1], v[2], why);
}
static void fg_frame(Cpu *c, struct Enemy *e, uint64_t now) {
    if (!foeground_on() || !e->mine || e->following || e->animal || e->last <= 0 || !fg_kind(e->name)) return;
    int k = -1, spare = (int)(e->hash % 64);
    for (int i = 0; i < 64; i++) {
        if (fg_tab[i].hash == e->hash) { k = i; break; }
        if (!fg_tab[i].hash) spare = i;
    }
    if (k < 0) k = spare, memset(&fg_tab[k], 0, sizeof fg_tab[k]), fg_tab[k].hash = e->hash;
    FgSpot *f = &fg_tab[k].s;
    if (now < f->next_ns) return;
    f->next_ns = now + FG_CHECK_NS;
    const float *m = (const float *)(uintptr_t)(e->actor + ACTOR_MTX);
    float feet[3] = {m[3], m[7], m[11]}, hit[3], hover[3];
    if (!isfinite(feet[0] + feet[1] + feet[2])) return;
    float top[3] = {feet[0], feet[1] + 0.7f, feet[2]}, low[3] = {feet[0], feet[1] - 0.6f, feet[2]};
    bool under = looks_world_ray(c, top, low, hit), over = false;
    if (f->ok && f->good[1] - feet[1] >= FG_DROP_M) {
        float from[3] = {feet[0], f->good[1] + 0.7f, feet[2]}, to[3] = {feet[0], feet[1] + 0.8f, feet[2]};
        over = looks_world_ray(c, from, to, hover) && f->good[1] - hover[1] < 1.5f;  // (about the floor it stood on)
    }
    int did = fg_step(f, feet, under, over);
    if (did == FG_GIVE_UP) LOG("[seamless] foeground: %s %u is under the ground again and again at %.1f %.1f %.1f: left alone\n", e->name, e->hash, feet[0], feet[1], feet[2]);
    if (did != FG_BACK) return;
    uint64_t body, rb = fg_rb(e, &body);
    if (!rb) return;
    float off = LDF32(body + 0x1a4) - feet[1], to[3] = {feet[0], hover[1] + (off > 0 && off < 4 ? off : 1.0f) + 0.1f, feet[2]};
    static const uint32_t pos_at[] = {0x1a0, 0x1b0, 0x1c0, 0x250};
    static const float zero[3] = {0, 0, 0};
    for (int i = 0; i < 4; i++) memcpy((void *)(uintptr_t)(body + pos_at[i]), to, 12);
    rb_set_linvel(c, rb, zero);
    LOG("[seamless] foeground: %s %u went through the ground (%.1f %.1f %.1f, it stood at height %.1f): put back on it\n", e->name, e->hash,
        feet[0], feet[1], feet[2], f->good[1]);
}
// (one reset per line number in this translation unit)
RT_ON_RESET(seamless_foeground_reset) { memset(fg_tab, 0, sizeof fg_tab); }
