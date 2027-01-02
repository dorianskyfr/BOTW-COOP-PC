// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// (BOTW Seamless Coop, SAFEBACK, register N7) Real game of 2026-12-31: 17 deaths in 16 minutes next to one Lynel. Two causes:
// - after a Game Over Link was put next to the partner, who was fighting it (revive_frame asks sb_choose first now);
// - the autosave after a reward was asked for in the middle of that fight, and written as Link died: every Game Over then
//   loaded a place some metres from the Lynel, 8 times the same save (it waits now until no enemy is near: nothing is lost,
//   the reward is in the journal).
// Shrines and Divine Beasts: as before. SAVAGEWIND_COOP_SAFEBACK=0: off.
#include "seamless_safeback.h"
#define SB_KNOWN 48
#define SB_KNOWN_M 250.0f  // (REVIVENEAR puts us back beside a partner up to 150 m from where we died)
static struct {
    uint64_t back_ns;
    bool again, waits, noted;
    int n;  // the enemies around when we died: after the reload the game makes them anew a moment after Link is up (tests of
    struct { uint32_t hash; bool fights; char name[64]; } known[SB_KNOWN];  // 2027-01-02: 0.5 s), the partner's game says where they are
} sback;
static bool safeback_on(void) {
    static int on = -1;
    return sw_on_c(SAFEBACK, &on) && !smallkey_area();
}
static bool sb_enemy(const struct Enemy *e) {
    return e->hash && e->actor && !e->animal && e->last > 0 && enemy_alive(e) && (int32_t)LD32(e->actor + ENEMY_LIFE) > 0;
}
static bool sb_fights(Cpu *c, const struct Enemy *e, char as[64], uint64_t now) {
    enemy_as_name(c, e->actor, as, 64);
    // (a copy may not be set up here yet while the other game's fights: what that one shows counts)
    return battle_as(as) || alert_as(as) || (e->following && (battle_as(e->playing) || alert_as(e->playing))) ||
           (e->fight_ns && now - e->fight_ns < 5000000000ull);
}
// (revive_frame, each frame until our return; no death: the next one, after a partner picked us up, makes a list of its own)
static void sb_died(Cpu *c, uint64_t now) {
    float p[3];
    if (!revive.pending) { sback.noted = false; return; }
    if (sback.noted || !safeback_on() || !player_pos(p)) return;  // (once per death: they are gone as soon as it loads)
    sback.noted = true, sback.n = 0;
    for (int i = 0; i < enemy_count && sback.n < SB_KNOWN; i++) {
        const struct Enemy *e = &enemies[i];
        if (!sb_enemy(e) || enemy_dormant(e)) continue;
        const float *m = (const float *)(uintptr_t)(e->actor + ACTOR_MTX);
        float q[3] = {m[3], m[7], m[11]};
        if (!(dist3(q, p) < SB_KNOWN_M)) continue;
        char as[64];
        sback.known[sback.n].hash = e->hash, sback.known[sback.n].fights = sb_fights(c, e, as, now);
        snprintf(sback.known[sback.n++].name, sizeof sback.known[0].name, "%s", e->name);
    }
}
// The nearest enemy that makes this place dangerous (its name; NULL: none), from the table of shared enemies. back: we
// are being put back after a death (the partner may take a while to be joined): the list of then counts.
static const char *sb_foe_near(Cpu *c, const float at[3], uint64_t now, float *dist, bool back) {
    const char *best = NULL;
    for (int i = 0; i < enemy_count; i++) {
        const struct Enemy *e = &enemies[i];
        if (!sb_enemy(e)) continue;
        const float *m = (const float *)(uintptr_t)(e->actor + ACTOR_MTX);
        float p[3] = {m[3], m[7], m[11]}, d = dist3(p, at);
        if (!(d < SB_FIGHT_M) || (best && d >= *dist)) continue;
        char as[64];
        bool fights = sb_fights(c, e, as, now);
        if (sb_foe(d, !enemy_dormant(e) && !asleep_as(as), fights)) best = e->name, *dist = d;
    }
    for (int i = 0; (back || now - sback.back_ns < 5000000000ull) && i < sback.n; i++) {
        float p[3], rot[4];
        double age = 99;
        char as[64] = "";
        if (!coop_net_remote_enemy_pos(sback.known[i].hash, p, rot, &age, as, sizeof as) || age > 2.0 || strstr(as, "Dead")) continue;
        float d = dist3(p, at);
        if ((best && d >= *dist) || !sb_foe(d, as[0] && !asleep_as(as), sback.known[i].fights || battle_as(as) || alert_as(as))) continue;
        best = sback.known[i].name, *dist = d;
    }
    return best;
}
// (revive_frame) Link is up again after a Game Over.
static void sb_back(uint64_t now) { sback.again = sb_again(sback.back_ns, revive.died_ns), sback.back_ns = now, sback.noted = false; }
// (revive_frame) About to be put next to the partner: true: no, we stay where the save put us.
static bool sb_stay(Cpu *c, const float there[3], const float here[3], float d, uint64_t now) {
    if (!safeback_on()) return false;
    float dt = 0, dh = 0;
    const char *t = sb_foe_near(c, there, now, &dt, true), *h = sb_foe_near(c, here, now, &dh, true);
    int w = sb_choose(t != NULL, h != NULL, sback.again);
    char foe[2][80] = {"none", "none"};
    if (t) snprintf(foe[0], sizeof foe[0], "%s at %.0f m", t, dt);
    if (h) snprintf(foe[1], sizeof foe[1], "%s at %.0f m", h, dh);
    LOG("[seamless] safeback: %s (%.0f m between the two; enemy near the other player: %s; near the save point: %s%s)\n",
        w == SB_PARTNER ? "next to the other player" : "staying at the save point", d, foe[0], foe[1],
        sback.again ? "; died again soon after the last return" : "");
    return w != SB_PARTNER;
}
// (seamless_given.inc) The autosave after a reward keeps where we are: not beside an enemy.
static bool sb_save_waits(Cpu *c, uint64_t now) {
    float p[3], d = 0;
    const char *e = safeback_on() && player_pos(p) ? sb_foe_near(c, p, now, &d, false) : NULL;
    if (e && !sback.waits) LOG("[seamless] safeback: the autosave waits (%s at %.0f m)\n", e, d);
    return sback.waits = e != NULL;
}
RT_ON_RESET(seamless_safeback_reset) { memset(&sback, 0, sizeof sback); }
