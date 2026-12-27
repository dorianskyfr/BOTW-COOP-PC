// Seamless FEETSYNC: one assault on Vah Naboris, not one each.
//
// Two games, 2026-12-27: both players surf beside their own Riju, meet the beast at the same place, and each one's bomb
// arrows only counted at home: the guest had put out three feet while the host's four still glowed. The feet are actors
// the beast makes (no map id), so the shared enemies never saw them. Each knows which foot it is (its AI's root object
// +0x2b8: 0..3 = front left, front right, back left, back right, the order of the game's own counters
// Electric_Relic_WeakPointLife_FL/FR/BL/BR) and has 2 life, written back to that counter by the foot itself. So while
// the battle runs a game tells its four lives when one changes and every FEET_SEND_NS, and a foot that has more here
// comes down to the same: the game puts it out itself, and ends the battle itself when all four are.
// A player who starts the battle again meets the feet as the other player left them.
// SAVAGEWIND_COOP_FEETSYNC=0: off. Test: tests/test_seamless_feet.c.
#include "../coop_feet.h"
#define COOP_EV_SEAMLESS_FEET 208
#define FEET_SEND_NS 1000000000ull
#define FEET_AI_INDEX 0x2b8

static const char *const feet_counter[FEET_N] = {"Electric_Relic_WeakPointLife_FL", "Electric_Relic_WeakPointLife_FR",
                                                 "Electric_Relic_WeakPointLife_BL", "Electric_Relic_WeakPointLife_BR"};
static struct Foot { uint64_t actor, unit, found_ns; uint32_t unit_id; bool settled; } feet[FEET_N];

static bool feet_on(void) {
    static int on = -1;
    return sw_on_c(FEETSYNC, &on) && coop_net_on() && coop_net_shared_story() != 0;
}
static bool foot_name(const char *n) { return !strcmp(n, "RemainsElectric_WeakPoint"); }
static bool foot_here(const struct Foot *f) {
    return in_guest(f->actor) && in_guest(f->unit) && LD32(f->unit + UNIT_ID) == f->unit_id &&
           LD64(f->unit + UNIT_ACTOR) == f->actor && LD8(f->actor + PROC_STATE) != 3;
}
// *life: only of a foot that is here and settled (feet_settled)
static bool foot_ready(int i, uint64_t now, int32_t *life) {
    int32_t n = -1;
    *life = 0;
    if (!foot_here(&feet[i])) return false;
    *life = (int32_t)LD32(feet[i].actor + ENEMY_LIFE);
    if (!feet[i].settled) feet[i].settled = gdt_get_s32(feet_counter[i], &n) && feet_settled(feet[i].found_ns, now, *life, n);
    return feet[i].settled;
}
static void foot_found(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)c, (void)name;
    uint64_t ai = LD64(a + 0x558);
    uint32_t i = in_guest(ai) ? LD32(ai + FEET_AI_INDEX) : FEET_N;
    if (i < FEET_N && (feet[i].actor != a || !foot_here(&feet[i])))
        feet[i] = (struct Foot){a, LD64(a + PROC_UNIT), *(const uint64_t *)ctx, LD32(a + PROC_ID), false};
}
static bool feet_battle(void) { return local_in_world() && !reload_guard() && gdt_get_bool("Electric_Relic_Battle") == 1; }
static void feet_ev(const uint8_t *data, int len, int origin) {
    FeetWire w;
    if (!feet_on() || len != (int)sizeof w || !feet_battle()) return;
    memcpy(&w, data, sizeof w);
    if (!feet_wire_ok(&w, len)) return;
    for (int i = 0; i < FEET_N; i++) {
        int32_t life;
        bool here = foot_ready(i, plat_now_ns(), &life);  // (not yet: told again in a second)
        int to = feet_lower(&w, i, here, life);
        if (to < 0) continue;
        LOG("[coop] feet: player %d hit Naboris's foot %d: life %d -> %d here too\n", origin, i, life, to);
        ST32(feet[i].actor + ENEMY_LIFE, (uint32_t)to);
    }
}
static void feet_frame(Cpu *c, uint64_t now) {
    static uint64_t look_ns, scan_ns, send_ns;
    static FeetWire told;
    if (now < look_ns) return;
    look_ns = now + 100000000ull;
    if (!feet_on() || !feet_battle()) {
        memset(feet, 0, sizeof feet), memset(&told, 0, sizeof told);
        return;
    }
    bool here[FEET_N], all = true;
    int32_t life[FEET_N];
    for (int i = 0; i < FEET_N; i++) all &= foot_here(&feet[i]);
    if (!all && now >= scan_ns) {
        scan_ns = now + 1000000000ull;
        walk_actors(c, foot_name, foot_found, &now);
    }
    for (int i = 0; i < FEET_N; i++) here[i] = foot_ready(i, now, &life[i]);
    FeetWire w;
    if (!feet_pack(here, life, &w)) return;
    bool changed = memcmp(&w, &told, sizeof w) != 0;
    if (!changed && now < send_ns) return;
    if (changed) LOG("[coop] feet: Naboris's feet here: %d %d %d %d\n", w.life[0], w.life[1], w.life[2], w.life[3]);
    if (coop_net_send_event(COOP_EV_SEAMLESS_FEET, &w, sizeof w)) told = w;
    send_ns = now + FEET_SEND_NS;
}
