// Part of runtime/coop.c (same translation unit).
// (BOTW Seamless Coop, GUARDLEGS) A Guardian loses the same legs in every game.
//
// Seen in play, then measured with two games (2026-12-31): a Stalker's six legs are actors of their own (Guardian_A_Leg, life
// 100 each), which the enemy sync does not know: a leg one player cut off stayed on in the other game. The Guardian keeps
// links to them in a list in a fixed order (+0x1518 count, +0x1520 {unit, id} each). Each game tells the harm it did to each
// leg and which ones are off; the others take the harm off their own leg's life, and at 0 their game breaks it by itself, with
// its own flying leg, its own sound and its own spoils. A Skywatcher's propellers are held the same way.
// Only while the Guardian stands here and there: one set up again (after a load, a blood moon) has its legs back, and takes
// over what the others still see. SAVAGEWIND_COOP_GUARDLEGS=0: off.
#include "../coop_guard_legs.h"
#define COOP_EV_SEAMLESS_LEGS 219
#define GUARD_LEGS_N 0x1518
#define GUARD_LEGS 0x1520
#define GL_MAX 24
#define GL_NEAR_M 120.0f  // further than this the game may put a leg away by itself
#define GL_AGAIN_NS 2000000000ull   // told again this often while a leg is hurt or off
#define GL_SETTLE_NS 1500000000ull  // a Guardian just set up here: its legs are left alone this long
_Static_assert(sizeof(CoopLegTag) == 24 && sizeof(CoopLegTag) <= COOP_EVENT_DATA, "leg tag");
static struct GuardLegs { uint32_t hash, id; uint64_t actor, since_ns, told_ns; bool tell; int echo, ahead; uint64_t echo_ns, lent_ns; int32_t was[COOP_LEGS]; CoopLegs s; } gl[GL_MAX];
static bool guardlegs_on(void) {
    static int on = -1;
    return sw_on_c(GUARDLEGS, &on);
}
static bool gl_name(const char *n) { return !strncmp(n, "Enemy_Guardian_A", 16) || !strncmp(n, "Enemy_Guardian_C", 16); }
static uint64_t gl_leg(uint64_t foe, int k) {  // 0: that leg is not there
    uint64_t list = LD64(foe + GUARD_LEGS), unit = in_guest(list) ? LD64(list + 0x10ull * (unsigned)k) : 0;
    uint32_t id = unit ? LD32(list + 0x10ull * (unsigned)k + 8) : 0;
    if (!in_guest(unit) || !id || LD32(unit + UNIT_ID) != id) return 0;
    uint64_t a = LD64(unit + UNIT_ACTOR);
    if (!in_guest(a) || LD32(a + PROC_ID) != id || LD8(a + PROC_STATE) == 3) return 0;
    const char *n = (const char *)(uintptr_t)(a + 0x1c);
    return !strncmp(n, "Guardian_A_Leg", 14) || !strncmp(n, "Guardian_C_Propeller", 20) ? a : 0;
}
// Beyond ~200 m the game puts it to sleep: life 1, new legs of life 1. Nothing is read from nor written to one like that.
static bool gl_awake(uint64_t foe) { return (int32_t)LD32(foe + ENEMY_LIFE) > 1; }
static struct GuardLegs *gl_of(uint32_t hash) {
    for (int i = 0; i < GL_MAX; i++) if (gl[i].actor && gl[i].hash == hash) return &gl[i];
    return NULL;
}
#define GL_LENT_NS 1500000000ull  // a shown shot flies and bursts well within this
// (beams.inc) A partner's shot is shown here, at somebody else than us: its burst is not to hurt its own Guardian.
static void guardlegs_shot(uint32_t hash) {
    struct GuardLegs *g = guardlegs_on() ? gl_of(hash) : NULL;
    if (!g || !gl_awake(g->actor)) return;
    for (int k = 0; k < g->s.n; k++) {
        uint64_t a = gl_leg(g->actor, k);
        int32_t life = a ? (int32_t)LD32(a + ENEMY_LIFE) : 0;
        if (life <= 0 || coop_legs_lent(life)) continue;
        if (coop_legs_see(&g->s, k, true, true, life)) g->tell = true;
        g->was[k] = life;
        ST32(a + ENEMY_LIFE, (uint32_t)(life + COOP_LEGS_LENT));
    }
    g->lent_ns = plat_now_ns();
}
static void gl_take_back(struct GuardLegs *g, uint64_t now, bool all) {
    if (!g->lent_ns) return;
    bool over = all || now - g->lent_ns > GL_LENT_NS, ours = our_attack_ns && now - our_attack_ns < GL_LENT_NS;
    for (int k = 0; k < g->s.n; k++) {
        uint64_t a = gl_leg(g->actor, k);
        int32_t life = a ? (int32_t)LD32(a + ENEMY_LIFE) : 0;
        if (!coop_legs_lent(life)) continue;  // (a partner's word was written meanwhile, or it is gone)
        bool hurt = life < g->was[k] + COOP_LEGS_LENT;
        if (!over && !(hurt && ours)) continue;
        ST32(a + ENEMY_LIFE, (uint32_t)coop_legs_real(life, g->was[k], ours));
        if (hurt) LOG("[seamless] legs: leg %d of Guardian %u hurt while a partner's shot was shown: %s\n", k, g->hash,
                      ours ? "by us, kept" : "by that shot, given back");
    }
    if (over) g->lent_ns = 0;
}
static void guardlegs_ev(const uint8_t *data, int len, int origin) {
    CoopLegTag t;
    if (len != (int)sizeof t || origin < 0 || origin >= COOP_MAX_PLAYERS || origin == coop_net_my_id() || !guardlegs_on()) return;
    memcpy(&t, data, sizeof t);
    struct GuardLegs *g = coop_leg_tag_ok(&t) ? gl_of(t.hash) : NULL;
    if (!g || plat_now_ns() - g->since_ns < GL_SETTLE_NS) return;  // (not here, or only just: it is told again)
    for (int k = 0; k < g->s.n; k++) {  // (a blow of ours in this very frame is counted first: it is not to be written over)
        uint64_t a = gl_leg(g->actor, k);
        if (a && coop_legs_see(&g->s, k, true, true, (int32_t)LD32(a + ENEMY_LIFE))) g->tell = true;
    }
    int32_t life[COOP_LEGS];
    uint8_t set = coop_legs_take(&g->s, origin, &t, life);
    for (int k = 0; k < g->s.n; k++) {
        uint64_t a = set >> k & 1 ? gl_leg(g->actor, k) : 0;
        if (!a) continue;
        ST32(a + ENEMY_LIFE, (uint32_t)life[k]);
        if (!life[k]) {
            // (a body so low would die of this leg here, though the partner's hit, told already, left it that: its cost ahead)
            int32_t body = (int32_t)LD32(g->actor + ENEMY_LIFE);
            struct Enemy *e = NULL;
            for (int i = 0; i < enemy_count && !e; i++) if (enemies[i].actor == g->actor) e = &enemies[i];
            if (e && body > 0 && body <= COOP_LEGS_BODY * (g->echo + 1)) {
                ST32(g->actor + ENEMY_LIFE, (uint32_t)(body + COOP_LEGS_BODY));
                e->last += COOP_LEGS_BODY, g->ahead++;
            } else g->echo++;
            g->echo_ns = plat_now_ns();
        }
        LOG("[seamless] legs: player %d hurt leg %d of Guardian %u: %s (life %d)\n", origin, k, g->hash, life[k] ? "hurt here too" :
            "it breaks here too", life[k]);
    }
}
// (enemies_frame.inc) Its body's life fell from was to life: what of it is not a blow of ours, but a partner's broken leg.
static int32_t guardlegs_echo(uint32_t hash, uint64_t foe, int32_t *last, int32_t life, uint64_t now) {
    struct GuardLegs *g = gl_of(hash);
    if (!g || !(g->echo || g->ahead) || g->actor != foe) return 0;
    if (now - g->echo_ns > 2000000000ull) { g->echo = g->ahead = 0; return 0; }
    for (; g->ahead && *last - life >= COOP_LEGS_BODY; g->ahead--) *last -= COOP_LEGS_BODY;
    int32_t was = *last;
    int32_t back = coop_legs_echo(&g->echo, was, life);
    if (back > 0) {
        ST32(foe + ENEMY_LIFE, (uint32_t)(life + back));
        LOG("[seamless] legs: Guardian %u: life %d -> %d is the leg a partner broke, counted already: %d given back\n", hash, was, life, back);
    }
    return back;
}
static void guardlegs_frame(uint64_t now) {
    if (!guardlegs_on() || !coop_net_on() || !local_in_world()) return;
    float me[3];
    if (!player_pos(me)) return;
    static uint32_t players;
    uint32_t here = coop_net_players(5.0);
    bool more = here & ~players;
    players = here;
    for (int i = 0; i < GL_MAX; i++) {  // (gone, dead or made again: forgotten)
        struct GuardLegs *g = &gl[i];
        if (!g->actor) continue;
        const struct Enemy *e = NULL;
        for (int k = 0; k < enemy_count && !e; k++) if (enemies[k].hash == g->hash) e = &enemies[k];
        if (!e || e->actor != g->actor || e->unit_id != g->id || !enemy_alive(e) || !gl_awake(g->actor)) {
            if (e && e->actor == g->actor) gl_take_back(g, now, true);
            memset(g, 0, sizeof *g);
        } else gl_take_back(g, now, false);
    }
    for (int i = 0; i < enemy_count; i++) {
        const struct Enemy *e = &enemies[i];
        if (!e->hash || !e->actor || !gl_name(e->name) || !enemy_alive(e) || !gl_awake(e->actor)) continue;
        uint32_t n = LD32(e->actor + GUARD_LEGS_N);
        if (n < 1 || n > COOP_LEGS) continue;
        struct GuardLegs *g = gl_of(e->hash);
        for (int k = 0; k < GL_MAX && !g; k++)
            if (!gl[k].actor) g = &gl[k], *g = (struct GuardLegs){.hash = e->hash, .id = e->unit_id, .actor = e->actor, .since_ns = now};
        if (!g) return;
        g->s.n = (uint8_t)n;
        float at[3];
        bool near = actor_dist(e->actor, me, at) < GL_NEAR_M;
        for (int k = 0; k < (int)n; k++) {
            uint64_t a = gl_leg(e->actor, k);
            if (!coop_legs_see(&g->s, k, a != 0, near, a ? (int32_t)LD32(a + ENEMY_LIFE) : 0)) continue;
            g->tell = true;
            if (g->s.off >> k & 1) LOG("[seamless] legs: leg %d of Guardian %u broke here: the others' breaks too\n", k, g->hash);
        }
        bool any = g->s.off;
        for (int k = 0; k < (int)n; k++) any |= g->s.own[k] != 0;
        if (!here || !any || !(g->tell || more || now - g->told_ns > GL_AGAIN_NS) || now - g->told_ns < 100000000ull) continue;
        CoopLegTag t = {.hash = g->hash, .n = g->s.n, .off = g->s.off};
        memcpy(t.own, g->s.own, sizeof t.own);
        if (coop_net_send_event(COOP_EV_SEAMLESS_LEGS, &t, sizeof t)) g->tell = false, g->told_ns = now;
    }
}
RT_ON_RESET(seamless_guardlegs_reset) { memset(gl, 0, sizeof gl); }
