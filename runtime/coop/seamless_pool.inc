// Expert (Master) mode: the reserve of life an enemy gets back is one for all players (rules: runtime/coop_pool.h).
//
// Found in the game's code and seen in two games on 2026-12-27: Enemy +0x13c0 -> the reserve's object (FUN_70010cbbf8 fills
// it, FUN_70010cbda4 takes a hit off it before the life; the enemy's vtable +0x440 gives it, only in Expert).
// SAVAGEWIND_COOP_POOLSYNC=0: off. Test: tests/test_seamless_pool.c.
#define COOP_EV_SEAMLESS_POOL 210
#define ENEMY_POOL 0x13c0
#define A_ENEMY_POOL_GET 0x700057d6ccull  // vtable +0x440
#define POOL_VT 0x440
#define POOL_NOW 0x18    // the reserve (int)
#define POOL_MOST 0x1c   // the most it holds (int)
#define POOL_PAUSE 0x2c  // frames after a hit before it fills (float); +0 and +4: the frames left
#define POOL_FLAGS 0x30  // bit 0: in use, bit 1: filling
#define POOL_SEND_NS 100000000ull

static bool pool_on(void) {
    static int on = -1;
    return sw_on_c(POOLSYNC, &on) && coop_net_on();
}
static uint64_t pool_of(const struct Enemy *e) {
    if (e->animal || stal_body_name(e->name) || stal_head_name(e->name)) return 0;
    uint64_t vt = LD64(e->actor);
    if (!in_guest(vt) || LD64(vt + POOL_VT) != A_ENEMY_POOL_GET) return 0;
    uint64_t p = LD64(e->actor + ENEMY_POOL);
    if (!in_guest(p) || !(LD8(p + POOL_FLAGS) & 1)) return 0;
    int32_t most = (int32_t)LD32(p + POOL_MOST), v = (int32_t)LD32(p + POOL_NOW);
    return most > 0 && most <= 60000 && v >= 0 && v <= most ? p : 0;
}
static void pool_wait(uint64_t p) {
    uint32_t pause = LD32(p + POOL_PAUSE);
    ST32(p, pause), ST32(p + 4, pause);
    ST8(p + POOL_FLAGS, LD8(p + POOL_FLAGS) & ~2);
}
// The enemy's reserve this frame, once who runs it is known.
static void pool_enemy(struct Enemy *e, int32_t life, bool ours, uint64_t now) {
    if (!pool_on()) return;
    uint64_t p = life > 0 ? pool_of(e) : 0;
    uint32_t id = LD32(e->actor + PROC_ID);
    if (!p || e->pool_actor != e->actor || e->pool_id != id) {  // (a new copy of it, or dead: nothing of before counts)
        int32_t rx = e->pool.rx;
        uint64_t rx_ns = e->pool_actor ? 0 : e->pool.rx_ns;  // (told while it was not here yet)
        e->pool = (PoolSide){.rx = rx, .rx_ns = rx_ns};
        e->pool_actor = p ? e->actor : 0, e->pool_id = id;
        if (!p) return;
    }
    int32_t v = (int32_t)LD32(p + POOL_NOW), was = v;
    int32_t owed = e->pool.owed, take = e->pool.take;
    int r = pool_step(&e->pool, &v, (int32_t)LD32(p + POOL_MOST), e->mine, ours, now);
    if (r & POOL_WRITE) ST32(p + POOL_NOW, (uint32_t)v);
    if (r & POOL_WAIT) {  // (as FUN_70010cbbc4 does after a hit)
        pool_wait(p);
        LOG("[coop] enemy %s %u: another player took %d off its reserve: %d -> %d\n", e->name, e->hash, take, was, v);
    }
    if (e->pool.owed != owed)
        LOG("[coop] enemy %s %u: our player took %d off its reserve (%d left): told\n", e->name, e->hash, e->pool.owed - owed, v);
}
// Another player's hit reached the life: for them the reserve was empty. It is not to stop that hit here.
static void pool_spent(struct Enemy *e) {
    uint64_t p = pool_on() ? pool_of(e) : 0;
    if (!p || !LD32(p + POOL_NOW)) return;
    ST32(p + POOL_NOW, 0);
    pool_wait(p);
    e->pool.last = 0, e->pool.take = 0;
}
static void pool_ev(const uint8_t *data, int len, int origin) {
    PoolWire w;
    if (!pool_on() || len < POOL_WIRE_LEN(1) || len > (int)sizeof w || origin < 0) return;
    memset(&w, 0, sizeof w);
    memcpy(&w, data, (size_t)len);
    if (!pool_wire_ok(&w, len)) return;
    for (int i = 0; i < w.n; i++)
        for (int k = 0; k < enemy_count; k++)
            if (enemies[k].hash == w.item[i].hash) {
                if (enemies[k].actor) pool_hear(&enemies[k].pool, &w.item[i], enemies[k].mine, plat_now_ns());
                break;
            }
}
static void pool_send(uint64_t now) {
    static uint64_t send_ns;
    if (!pool_on()) return;
    PoolWire w = {.ver = POOL_WIRE_VER};
    int from[POOL_WIRE_N];
    for (int i = 0; i < enemy_count && w.n < POOL_WIRE_N; i++)  // (what our hits took: at once, never lost)
        if (enemies[i].pool.owed > 0) {
            int32_t o = enemies[i].pool.owed;
            from[w.n] = i, w.item[w.n++] = (PoolItem){enemies[i].hash, (uint16_t)(o > 65535 ? 65535 : o), POOL_TAKEN, 0};
        }
    bool slow = now >= send_ns;
    static int at;  // (more than fit: the next ones first the next time)
    int start = at;
    for (int k = 0; slow && k < enemy_count && w.n < POOL_WIRE_N; k++) {
        int i = (start + k) % enemy_count;
        const struct Enemy *e = &enemies[i];
        at = (i + 1) % enemy_count;
        if (e->actor && e->mine && e->pool_actor == e->actor && pool_tell(&e->pool, e->last > 0 && e->last < e->base, now))
            from[w.n] = i, w.item[w.n++] = (PoolItem){e->hash, (uint16_t)e->pool.last, POOL_VALUE, 0};
    }
    if (slow) send_ns = now + POOL_SEND_NS;
    if (!w.n || !coop_net_send_event(COOP_EV_SEAMLESS_POOL, &w, POOL_WIRE_LEN(w.n))) return;
    for (int i = 0; i < w.n; i++) {
        PoolSide *s = &enemies[from[i]].pool;
        if (w.item[i].kind == POOL_TAKEN) s->owed -= w.item[i].amount;
        else s->told = w.item[i].amount, s->told_ns = now;
    }
}
