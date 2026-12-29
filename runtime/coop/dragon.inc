// Part of runtime/coop.c (included there, same translation unit).
// (DRAGONSYNC, 2026-12-26, GitHub #182: cross-arrival dragon sync)
// BOTW's three sky dragons (0 = Dinraal/Fire, 1 = Naydra/Ice, 2 = Farosh/Electric) are global MapObjects stored at
// map_mgr + 0x2a8030..0x2a8040 (map_mgr = *( *(0x7001d66468) + 0x1f0 )), parked at y = -500 until scheduled.
// When one player's game has a dragon active (y >= 0), it sends COOP_EV_DRAGON with its current position; a partner
// arriving in the area whose dragons are all parked (y < 0) wakes their own MapObject + _Far twin at that spot
// (matching FUN_7100b16e8c) so both games fly the real dragon together. SAVAGEWIND_COOP_DRAGONSYNC=0: off.

#define A_DRAGON_WORLD_MGR   0x7001d66468ull
#define DRAGON_MAP_MGR_OFF   0x1f0ull
#define DRAGON_OBJ_BASE      0x2a8030ull
#define DRAGON_MTX_OFF       0x2a8048ull
#define A_DRAGON_MTX_LOCK    0x7000eaff08ull
#define A_DRAGON_MTX_UNLOCK  0x7000eaff18ull
#define A_DRAGON_FAR_TWIN    0x70010a7198ull
#define DRAGON_POS_OFF       0x5cull
#define DRAGON_WAKE_MASK     0xffeffb7bu
#define DRAGON_SYNC_MAX_DIST 2500.0f

static const char *const dragon_names[3] = {"Enemy_Dragon_Fire", "Enemy_Dragon_Ice", "Enemy_Dragon_Electric"};
static const char *const dragon_far_names[3] = {"Enemy_Dragon_Fire_Far", "Enemy_Dragon_Ice_Far", "Enemy_Dragon_Electric_Far"};

#include "seamless_dragon.h"  // (Seamless)
#define COOP_EV_SEAMLESS_DRAGON 216
typedef struct {  // (Seamless, DRAGONPHASE) the place of the sender's live dragon on its path
    uint32_t kind, path;      // path: the path's own number in the map data
    float t, age_s;           // t: the point's number and how far to the next one; age_s: how long it has flown there
    float at[3], dir[3];
} SeamlessDragonEv;
static struct {
    SeamlessDragonEv far_e[3];  // the leading one told to us, by kind
    uint64_t far_ns[3], live_ns[3], since_ns[3], set_ns[3], sent_ns[3];
    int far_id[3];
} dragon_phase;

static struct {
    uint64_t last_send_ns[3];
    uint64_t last_wake_ns[3];
    struct {
        bool valid;
        float pos[3];
        uint64_t seen_ns;
    } remote[3];
    struct {
        int pending;  // 1 = status, 2 = wake
        int kind;
        float pos[3];
    } dev;
} dragon_st;

static struct { uint64_t actor[3][2], unit[3][2], scan_ns; uint32_t id[3][2]; } dragon_seen;  // (dragon_scan)
RT_ON_RESET(coop_dragon_reset) {
    memset(&dragon_st, 0, sizeof dragon_st);
    memset(&dragon_phase, 0, sizeof dragon_phase);
    memset(&dragon_seen, 0, sizeof dragon_seen);
}

static bool dragonsync_on(void) {
    static int on = -1;
    return sw_on_c(DRAGONSYNC, &on);
}

static uint64_t dragon_map_mgr(void) {
    uint64_t slot = in_guest(A_DRAGON_WORLD_MGR) ? LD64(A_DRAGON_WORLD_MGR) : 0;
    uint64_t wm = in_guest(slot) ? LD64(slot) : 0;
    if (!in_guest(wm)) return 0;
    uint64_t mm = LD64(wm + DRAGON_MAP_MGR_OFF);
    return in_guest(mm) && in_guest(mm + DRAGON_MTX_OFF + 0x40) ? mm : 0;
}

static uint64_t dragon_far_twin(Cpu *c, uint64_t near_obj) {
    if (!in_guest(near_obj)) return 0;
    Cpu saved = *c;
    c->x[0] = near_obj;
    guest_call(c, A_DRAGON_FAR_TWIN);
    uint64_t far_obj = c->x[0];
    *c = saved;
    return in_guest(far_obj) ? far_obj : 0;
}

static void dragon_mtx_lock(Cpu *c, uint64_t mtx, bool lock_it) {
    Cpu saved = *c;
    c->x[0] = mtx;
    guest_call(c, lock_it ? A_DRAGON_MTX_LOCK : A_DRAGON_MTX_UNLOCK);
    *c = saved;
}

static bool dragon_obj_active(uint64_t obj, float out_pos[3]) {
    if (!in_guest(obj)) return false;
    float x = LDF32(obj + DRAGON_POS_OFF);
    float y = LDF32(obj + DRAGON_POS_OFF + 4);
    float z = LDF32(obj + DRAGON_POS_OFF + 8);
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) || y < 0.0f) return false;
    if (out_pos) out_pos[0] = x, out_pos[1] = y, out_pos[2] = z;
    return true;
}

// (Seamless) The live dragon actors, near and _Far, by kind: one walk of the actor list for the six names, 4 times a second (the
// walk was made up to 9 times a frame with no dragon about). In between, one that went away is seen by its unit.
static uint64_t dragon_seen_one(int kind, int is_far) {
    uint64_t a = dragon_seen.actor[kind][is_far], u = dragon_seen.unit[kind][is_far];
    return a && in_guest(a) && in_guest(a + ACTOR_MTX + 0x30) && in_guest(u) && LD32(u + UNIT_ID) == dragon_seen.id[kind][is_far] &&
                   LD64(u + UNIT_ACTOR) == a && LD8(a + PROC_STATE) != 3 ? a : 0;
}
static void dragon_scan(void) {
    uint64_t now = plat_now_ns();
    if (dragon_seen.scan_ns && now - dragon_seen.scan_ns < 250000000ull) return;
    memset(&dragon_seen, 0, sizeof dragon_seen);
    dragon_seen.scan_ns = now;
    uint64_t pinfo = player_info_ptr(), pa = pinfo ? LD64(pinfo + 0x60) : 0;
    uint64_t start = in_guest(pa) ? LD64(pa + PROC_UNIT) : 0;
    if (!in_guest(start)) return;
    uint64_t u = start, unit_vt = LD64(start);
    for (unsigned step = 0; step < 16384; step++) {
        uint64_t next = LD64(u + UNIT_NODE + 8);
        uint64_t a = LD64(u) == unit_vt ? LD64(u + UNIT_ACTOR) : 0;
        if (in_guest(a) && in_guest(a + ACTOR_MTX + 0x30) && LD32(u + UNIT_ID) == LD32(a + PROC_ID) && LD8(a + PROC_STATE) != 3) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (!strncmp(nm, "Enemy_Dragon_", 13))
                for (int k = 0; k < 3; k++)
                    for (int f = 0; f < 2; f++)
                        if (!dragon_seen.actor[k][f] && !strcmp(nm, f ? dragon_far_names[k] : dragon_names[k]))
                            dragon_seen.actor[k][f] = a, dragon_seen.unit[k][f] = u, dragon_seen.id[k][f] = LD32(u + UNIT_ID);
        }
        if (!in_guest(next)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
}
static uint64_t dragon_path_ai(uint64_t actor, uint64_t *path);
// The one that flies its path, the near one first; else whichever is there (seen 2026-12-29: a near one that stayed where it was
// made while the _Far one flew on).
static uint64_t dragon_actor(int kind) {
    uint64_t path;
    dragon_scan();
    uint64_t a = dragon_seen_one(kind, 0), b = dragon_seen_one(kind, 1);
    if (a && b && !dragon_path_ai(a, &path) && dragon_path_ai(b, &path)) return b;
    return a ? a : b;
}
// Where the live flying dragon is.
static bool dragon_live_actor_pos(int kind, float out_pos[3]) {
    uint64_t first = dragon_actor(kind);
    for (int f = -1; f < 2; f++) {
        uint64_t a = f < 0 ? first : dragon_seen_one(kind, f);
        if (!a) continue;
        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
        if (!isfinite(m[3]) || !isfinite(m[7]) || !isfinite(m[11]) || m[7] < 0.0f) continue;
        out_pos[0] = m[3], out_pos[1] = m[7], out_pos[2] = m[11];
        return true;
    }
    return false;
}

static void dragon_write_pos(uint64_t obj, const float pos[3]) {
    *(float *)(uintptr_t)(obj + DRAGON_POS_OFF) = pos[0];
    *(float *)(uintptr_t)(obj + DRAGON_POS_OFF + 4) = pos[1];
    *(float *)(uintptr_t)(obj + DRAGON_POS_OFF + 8) = pos[2];
    ST32(obj, LD32(obj) & DRAGON_WAKE_MASK);
}

// Wake dragon `kind` (0..2) at `pos` using BOTW's own MapObject wake sequence (FUN_7100b16e8c).
// Only wakes when ALL 3 local dragons (and their _Far twins) are currently parked (y < 0).
static bool dragon_wake_local(Cpu *c, int kind, const float pos[3], const char *why) {
    if (kind < 0 || kind > 2) return false;
    uint64_t mm = dragon_map_mgr();
    if (!mm) return false;
    uint64_t mtx = mm + DRAGON_MTX_OFF;
    dragon_mtx_lock(c, mtx, true);
    bool any_active = false;
    for (int k = 0; k < 3; k++) {
        uint64_t o = LD64(mm + DRAGON_OBJ_BASE + (uint64_t)k * 8);
        uint64_t f = dragon_far_twin(c, o);
        if (dragon_obj_active(o, NULL) || dragon_obj_active(f, NULL)) { any_active = true; break; }
    }
    uint64_t target = LD64(mm + DRAGON_OBJ_BASE + (uint64_t)kind * 8);
    bool woke = false;
    if (!any_active && in_guest(target)) {
        dragon_write_pos(target, pos);
        uint64_t far_obj = dragon_far_twin(c, target);
        if (in_guest(far_obj)) dragon_write_pos(far_obj, pos);
        woke = true;
    }
    dragon_mtx_lock(c, mtx, false);
    if (woke) {
        LOG("[coop] dragon: woke %s at %.1f %.1f %.1f (%s) (DRAGONSYNC)\n",
            dragon_names[kind], pos[0], pos[1], pos[2], why);
    }
    return woke;
}

static void dragon_ev(const void *data, int len) {
    if (!dragonsync_on() || len != (int)sizeof(CoopDragonEv)) return;
    CoopDragonEv e;
    memcpy(&e, data, sizeof e);
    if (e.kind > 2) return;
    if (!isfinite(e.pos[0]) || !isfinite(e.pos[1]) || !isfinite(e.pos[2])) return;
    if (e.pos[1] < 0.0f || e.pos[1] > 5000.0f || fabsf(e.pos[0]) > 10000.0f || fabsf(e.pos[2]) > 10000.0f) return;
    dragon_st.remote[e.kind].valid = true;
    memcpy(dragon_st.remote[e.kind].pos, e.pos, 12);
    dragon_st.remote[e.kind].seen_ns = plat_now_ns();
}

// (Seamless, DRAGONPHASE; seen 2026-12-29 at Lake Hylia) Each game stops its dragon where it is as soon as its own Link is far,
// and goes on from there when he is back: a late player saw the dragon hundreds of metres from where the other fought it, for
// good (both follow the same path at the same speed). While ours is not flying here, its place in the map follows the
// partner's dragon that is; ours starts from there. Only a dragon that really flies is told, not the place where one waits.
// SAVAGEWIND_COOP_DRAGONPHASE=0: off.
static bool dragonphase_on(void) {
    static int on = -1;
    return sw_on_c(DRAGONPHASE, &on);
}
static void dragon_follow(Cpu *c, uint64_t mm, const float me[3], uint64_t now) {
    for (int k = 0; k < 3; k++) {
        float at[3];
        const float *to = dragon_st.remote[k].pos;
        if (!dragon_st.remote[k].valid || now - dragon_st.remote[k].seen_ns > 1500000000ull ||
            dist3(me, to) > DRAGON_SYNC_MAX_DIST || dragon_live_actor_pos(k, at)) continue;
        uint64_t mtx = mm + DRAGON_MTX_OFF, o = LD64(mm + DRAGON_OBJ_BASE + (uint64_t)k * 8);
        if (!in_guest(o)) continue;
        dragon_mtx_lock(c, mtx, true);
        uint64_t f = dragon_far_twin(c, o);
        dragon_write_pos(o, to);
        if (in_guest(f)) dragon_write_pos(f, to);
        dragon_mtx_lock(c, mtx, false);
        if (now - dragon_st.last_wake_ns[k] > 10000000000ull)
            LOG("[seamless] dragon: %s placed where the partner's flies, %.0f m from us\n", dragon_names[k], dist3(me, to));
        dragon_st.last_wake_ns[k] = now;
    }
}

static bool dragon_put(Cpu *c, int kind, const float pos[3]) {
    uint64_t a = dragon_actor(kind), rb = actor_rb(a);
    if (!rb) return false;
    float m[12];
    memcpy(m, (const void *)(uintptr_t)(a + ACTOR_MTX), 48);
    m[3] = pos[0], m[7] = pos[1], m[11] = pos[2];
    rb_set_transform(c, rb, m);
    return true;
}

// (Seamless, DRAGONPHASE) The action that carries a dragon along its path (read in game, 2026-12-29): the first of the actor's
// list; +0x40 a place of the path {float at[3], dir[3], t; int 0; path *}, +0x68 the next one. The path: +0xc its number in the
// map data, +0x18 how many points.
#define DRAGON_PATH_AI_VT 0x7001c50530ull
#define DRAGON_PATH_VT 0x7001d1d440ull
static uint64_t dragon_path_ai(uint64_t actor, uint64_t *path) {
    uint64_t man = in_guest(actor) && in_guest(actor + 0x560) ? LD64(actor + 0x558) : 0;
    if (!in_guest(man) || !in_guest(man + 0x88)) return 0;
    uint32_t n = LD32(man + 0x78);
    uint64_t list = LD64(man + 0x80);
    for (uint32_t i = 0; i < n && i < 64 && in_guest(list + (uint64_t)i * 8 + 8); i++) {
        uint64_t ai = LD64(list + (uint64_t)i * 8);
        if (!in_guest(ai) || !in_guest(ai + 0x90) || LD64(ai) != DRAGON_PATH_AI_VT || LD64(ai + 8) != actor) continue;
        uint64_t p = LD64(ai + 0x60);
        if (!in_guest(p) || !in_guest(p + 0x20) || LD64(p) != DRAGON_PATH_VT || LD64(ai + 0x88) != p) return 0;
        *path = p;
        return ai;
    }
    return 0;
}
// A path of the field by its number (every path of the field is loaded, in each game): *(world + 0x208) + 0x10 holds the list
// of the 80 squares {u32 count, u32 room, list *}, each square the same list of its paths.
static uint64_t dragon_path_by_number(uint32_t number) {
    uint64_t slot = in_guest(A_DRAGON_WORLD_MGR) ? LD64(A_DRAGON_WORLD_MGR) : 0;
    uint64_t wm = in_guest(slot) ? LD64(slot) : 0;
    uint64_t mgr = in_guest(wm) && in_guest(wm + 0x210) ? LD64(wm + 0x208) : 0;
    uint64_t sq = in_guest(mgr) && in_guest(mgr + 0x18) ? LD64(mgr + 0x10) : 0;
    if (!in_guest(sq) || !in_guest(sq + 0x10) || !number) return 0;
    uint32_t n = LD32(sq);
    uint64_t list = LD64(sq + 8);
    for (uint32_t i = 0; i < n && i < 128 && in_guest(list + (uint64_t)i * 8 + 8); i++) {
        uint64_t u = LD64(list + (uint64_t)i * 8);
        if (!in_guest(u) || !in_guest(u + 0x10)) continue;
        uint32_t m = LD32(u);
        uint64_t pl = LD64(u + 8);
        for (uint32_t j = 0; j < m && j < 128 && in_guest(pl + (uint64_t)j * 8 + 8); j++) {
            uint64_t q = LD64(pl + (uint64_t)j * 8);
            if (in_guest(q) && in_guest(q + 0x20) && LD64(q) == DRAGON_PATH_VT && LD32(q + 0xc) == number) return q;
        }
    }
    return 0;
}
static void sdragon_ev(const uint8_t *data, int len, int origin) {
    SeamlessDragonEv e;
    if (!dragonphase_on() || len != (int)sizeof e) return;
    memcpy(&e, data, sizeof e);
    if (e.kind > 2 || !isfinite(e.t) || !isfinite(e.age_s) || e.age_s < 0.0f) return;
    for (int q = 0; q < 3; q++)
        if (!isfinite(e.at[q]) || fabsf(e.at[q]) > 10000.0f || !isfinite(e.dir[q]) || fabsf(e.dir[q]) > 1.01f) return;
    uint64_t now = plat_now_ns();
    int k = (int)e.kind;
    // (three players or more: the one that leads the others)
    if (dragon_phase.far_ns[k] && now - dragon_phase.far_ns[k] < 2000000000ull && dragon_phase.far_id[k] != origin &&
        !sd_leads(e.age_s, origin, dragon_phase.far_e[k].age_s, dragon_phase.far_id[k])) return;
    dragon_phase.far_e[k] = e, dragon_phase.far_ns[k] = now, dragon_phase.far_id[k] = origin;
}
static void dragon_phase_frame(Cpu *c, const float me[3], uint64_t now) {
    for (int k = 0; k < 3; k++) {
        uint64_t path = 0, a = dragon_actor(k), ai = dragon_path_ai(a, &path);
        if (!ai) continue;
        if (now - dragon_phase.live_ns[k] > 3000000000ull) dragon_phase.since_ns[k] = now;
        dragon_phase.live_ns[k] = now;
        float age = (float)((now - dragon_phase.since_ns[k]) / 1e9), at[3];
        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
        at[0] = m[3], at[1] = m[7], at[2] = m[11];
        const SeamlessDragonEv *e = &dragon_phase.far_e[k];
        if (dragon_phase.far_ns[k] && now - dragon_phase.far_ns[k] < 700000000ull &&
            sd_leads(e->age_s, dragon_phase.far_id[k], age, coop_net_my_id())) {
            float dm = dist3(me, at), dt = dist3(me, e->at), off = dist3(at, e->at);
            float since = dragon_phase.set_ns[k] ? (float)((now - dragon_phase.set_ns[k]) / 1e9) : 1e6f;
            uint64_t to = sd_align(off, age, dm < dt ? dm : dt, since) ? dragon_path_by_number(e->path) : 0;
            if (to && sd_place_ok(e->t, LD32(to + 0x18)) && dragon_put(c, k, e->at)) {
                for (int i = 0; i < 2; i++) {
                    float *f = (float *)(uintptr_t)(ai + 0x40 + (uint64_t)i * 0x28);
                    memcpy(f, e->at, 12), memcpy(f + 3, e->dir, 12);
                    f[6] = e->t;
                    ST64(ai + 0x60 + (uint64_t)i * 0x28, to);
                }
                dragon_phase.set_ns[k] = now;
                LOG("[seamless] dragon: %s set where player %d's flies (%.0f m from its place; path %08x, point %.2f; ours was on %08x)\n",
                    dragon_names[k], dragon_phase.far_id[k] + 1, off, e->path, e->t, LD32(path + 0xc));
                continue;
            }
        }
        if (now - dragon_phase.sent_ns[k] < 500000000ull) continue;
        dragon_phase.sent_ns[k] = now;
        const float *f = (const float *)(uintptr_t)(ai + 0x40);
        SeamlessDragonEv o = {.kind = (uint32_t)k, .path = LD32(path + 0xc), .t = f[6], .age_s = age};
        if (!sd_place_ok(f[6], LD32(path + 0x18)) || LD32(ai + 0x5c)) continue;
        memcpy(o.at, f, 12), memcpy(o.dir, f + 3, 12);
        coop_net_send_event(COOP_EV_SEAMLESS_DRAGON, &o, (int)sizeof o);
    }
}

static void dragon_dev_frame(Cpu *c) {
    int p = __atomic_exchange_n(&dragon_st.dev.pending, 0, __ATOMIC_ACQ_REL);
    if (!p) return;
    if (p == 1) {
        uint64_t mm = dragon_map_mgr();
        LOG("[coop] dragon status: map_mgr=%llx\n", (unsigned long long)mm);
        if (mm) {
            for (int k = 0; k < 3; k++) {
                uint64_t o = LD64(mm + DRAGON_OBJ_BASE + (uint64_t)k * 8);
                uint64_t f = dragon_far_twin(c, o);
                float op[3] = {0, -999, 0}, fp[3] = {0, -999, 0}, ap[3] = {0, -999, 0};
                if (in_guest(o)) op[0] = LDF32(o + DRAGON_POS_OFF), op[1] = LDF32(o + DRAGON_POS_OFF + 4), op[2] = LDF32(o + DRAGON_POS_OFF + 8);
                if (in_guest(f)) fp[0] = LDF32(f + DRAGON_POS_OFF), fp[1] = LDF32(f + DRAGON_POS_OFF + 4), fp[2] = LDF32(f + DRAGON_POS_OFF + 8);
                bool live = dragon_live_actor_pos(k, ap);
                LOG("[coop] dragon %d (%s): obj=%llx (%.1f %.1f %.1f fl=%x) far=%llx (%.1f %.1f %.1f fl=%x) live=%d (%.1f %.1f %.1f)\n",
                    k, dragon_names[k], (unsigned long long)o, op[0], op[1], op[2], in_guest(o) ? LD32(o) : 0u,
                    (unsigned long long)f, fp[0], fp[1], fp[2], in_guest(f) ? LD32(f) : 0u,
                    live, ap[0], ap[1], ap[2]);
            }
        }
    } else if (p == 3) {
        LOG("[coop] dragon: dev put %s\n", dragon_put(c, dragon_st.dev.kind, dragon_st.dev.pos) ? "done" : "refused");
    } else if (p == 2) {
        bool ok = dragon_wake_local(c, dragon_st.dev.kind, dragon_st.dev.pos, "dev");
        if (!ok) LOG("[coop] dragon: dev wake failed (another dragon already active or map_mgr missing)\n");
    }
}

static void dragon_frame(Cpu *c) {
    if (!c || !local_in_world()) return;
    dragon_dev_frame(c);
    if (!dragonsync_on() || !coop_net_on() || reload_guard()) return;
    uint64_t now = plat_now_ns();
    uint64_t mm = dragon_map_mgr();
    if (!mm) return;
    char area[64];
    local_area(area, sizeof area);
    if (strncmp(area, "MainField", 9)) return;  // (dragons live in MainField only)

    // 1. Broadcast any locally active dragon every 2 s
    bool local_any = false;
    for (int k = 0; k < 3; k++) {
        uint64_t o = LD64(mm + DRAGON_OBJ_BASE + (uint64_t)k * 8);
        uint64_t f = dragonphase_on() ? 0 : dragon_far_twin(c, o);
        float pos[3];
        bool act = dragonphase_on() ? dragon_live_actor_pos(k, pos) :  // (Seamless)
                   dragon_obj_active(o, pos) || dragon_obj_active(f, pos) || dragon_live_actor_pos(k, pos);
        if (!act) continue;
        local_any = true;
        if (now - dragon_st.last_send_ns[k] >= (dragonphase_on() ? 500000000ull : 2000000000ull)) {
            CoopDragonEv ev = {.kind = (uint32_t)k, .pos = {pos[0], pos[1], pos[2]}};
            coop_net_send_event(COOP_EV_DRAGON, &ev, (int)sizeof ev);
            dragon_st.last_send_ns[k] = now;
        }
    }
    if (dragonphase_on()) {  // (Seamless)
        uint64_t pi = player_info_ptr();
        if (!in_guest(pi + 0x94)) return;
        dragon_follow(c, mm, (const float *)(uintptr_t)(pi + 0x88), now);
        dragon_phase_frame(c, (const float *)(uintptr_t)(pi + 0x88), now);
        return;
    }
    if (local_any) return;

    // 2. If no dragon is active here, wake one that a partner has active nearby
    uint64_t pinfo = player_info_ptr();
    if (!in_guest(pinfo + 0x94)) return;
    float me[3] = {LDF32(pinfo + 0x88), LDF32(pinfo + 0x8c), LDF32(pinfo + 0x90)};
    for (int k = 0; k < 3; k++) {
        if (!dragon_st.remote[k].valid || now - dragon_st.remote[k].seen_ns > 5000000000ull) continue;
        if (now - dragon_st.last_wake_ns[k] < 30000000000ull) continue;
        if (dist3(me, dragon_st.remote[k].pos) > DRAGON_SYNC_MAX_DIST) continue;
        if (dragon_wake_local(c, k, dragon_st.remote[k].pos, "partner")) {
            dragon_st.last_wake_ns[k] = now;
            break;
        }
    }
}
