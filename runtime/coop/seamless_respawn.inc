// Part of runtime/coop.c (same translation unit), after tpbuddy.inc.
// (BOTW Seamless Coop, RESPAWNFADE) After a Game Over: one arrival, not two.
//
// Real game of 2026-12-28: the save's world appeared, the player walked for 2 to 4 seconds, and only then was put next to the
// partner; when the partner was climbing or in the air that jump could come up to 30 s later. Now, when we are about to be moved
// (revive_frame, gate.inc), the screen stays dark from the first frame of the loaded world until Link stands on ground that is
// really there. Once the screen is lit, nothing moves Link any more: a partner who cannot be joined within some seconds
// (another area, loading, in the air) is not joined, "teleport to partner" stays the player's choice.
// SAVAGEWIND_COOP_RESPAWNFADE=0: as before.
#include "seamless_respawn.h"
bool control_tp_busy(void);  // (control_tp.c)
static bool last_event_flow(char flow[48]);  // (story.inc)
static struct { SrFade f; bool away, loading; uint64_t away_ns, load_ns; } srf;
static bool respawn_fade_on(void) {
    static int on = -1;
    return sw_on_c(RESPAWNFADE, &on);
}
// (gate.inc) How long after the arrival we may still be put next to the partner: once the world has been shown, no more.
static uint64_t respawn_join_ns(void) { return !respawn_fade_on() ? 30000000000ull : srf.f.dark ? SR_WAIT_NS : SR_LIT_NS; }
// Would revive_frame move us? (its own conditions, but not "standing on the ground": that one is waited for)
static bool srf_will_move(void) {
    if (!revive.pending || !revive_on()) return false;
    char area[96];
    uint32_t here = local_area(area, sizeof area);
    int mode = respawn_mode();
    if (mode == COOP_RESPAWN_SAVE) return false;
    if (mode == COOP_RESPAWN_DEATH) return last_safe_valid && last_safe_area == here;
    uint32_t w = coop_net_players(2.0);
    static int near_c = -1;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (!(w & (1u << p)) || p == coop_net_my_id()) continue;
        CoopState rs;
        double age = 99;
        coop_net_view(p);
        bool ok = coop_net_get_remote(&rs, &age) && age < 2.0 && (rs.flags & COOP_FLAG_IN_WORLD) && rs.area == here;
        coop_net_view(-1);
        if (!ok) continue;
        if (!sw_on_c(REVIVENEAR, &near_c)) return true;
        if (last_safe_valid && last_safe_area == here && dist3(rs.pos, last_safe_pos) <= REVIVE_NEAR_M) return true;
    }
    return false;
}
void rt_link_safe_until(uint64_t until_ns);  // (assists.c)
static void respawn_fade_frame(Cpu *c, uint64_t now) {
    if (!respawn_fade_on()) return;
    bool loading = LD32(RELOAD_SCENE_ST) != 0;
    if (loading && !srf.loading) srf.load_ns = now;
    srf.loading = loading;
    if (sr_died_again(srf.away ? srf.away_ns : 0, revive.died_ns, downed_is_alive())) {
        // (B11: the end of the dark screen took this second death for the first one's: its load was then sent to everyone as
        // one the host had chosen, and the session's kills were forgotten)
        LOG("[seamless] respawn: our player died again %s: that death counts\n", srf.f.dark ? "behind the dark screen" : "on arrival");
        revive.pending = true, revive.since_ns = 0;
        if (srf.f.dark) tp_cover_stop(now);
        srf.away = false, srf.f = (SrFade){0};
        return;
    }
    bool in = local_in_world();
    if (!revive.pending && !srf.f.dark) { srf.away = false; return; }
    if (!srf.away && sr_world_gone(revive.pending, loading, srf.load_ns, revive.died_ns)) srf.away = true, srf.away_ns = srf.load_ns;  // (what comes next is the save's)
    if (!srf.away) return;
    // (the save's world already shows while the game's own arrival scene runs, two seconds before local_in_world)
    char flow[48] = "";
    if (!in && player_info_ptr() && last_event_flow(flow) && !strncmp(flow, "Demo025_", 8)) in = true;
    bool will = in && !srf.f.dark && srf_will_move();
    if (srf.f.dark && revive.pending) will = srf_will_move();
    bool stands = false;
    if (srf.f.dark && !revive.pending && in) {
        uint64_t pi = player_info_ptr();
        float me[3], floor[3];
        if (pi) memcpy(me, (const void *)(uintptr_t)(pi + 0x88), 12);
        stands = pi && !control_tp_busy() && revive_ground_anim(local_anim_now) && revive_floor_at(c, me, floor);
    }
    // (nothing can be seen or done yet: nothing hurts Link until the screen is back, and a moment after it)
    if (srf.f.dark) rt_link_safe_until(now + SR_LIT_NS);
    switch (sr_fade_step(&srf.f, now, revive.pending, will, stands)) {
    case SR_DARK:
        tp_cover_start(now);
        if (__atomic_load_n(&tp_cover_from, __ATOMIC_ACQUIRE)) __atomic_store_n(&tp_cover_from, now - TP_COVER_IN_NS, __ATOMIC_RELEASE);
        LOG("[seamless] respawn: the screen stays dark until we are in place\n");
        break;
    case SR_LIGHT:
        LOG("[seamless] respawn: in place after %.1f s: the screen comes back%s\n", (double)(now - srf.f.since) / 1e9,
            revive.pending ? "; the partner cannot be joined: staying here" : stands ? "" : " (no solid ground seen under us)");
        revive.pending = false, srf.away = false;
        srf.f = (SrFade){0};
        tp_cover_stop(now);
        break;
    case SR_KEEP: break;
    }
}
RT_ON_RESET(seamless_respawn_reset) { memset(&srf, 0, sizeof srf); }
