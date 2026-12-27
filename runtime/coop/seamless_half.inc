// Part of runtime/coop.c (included after seamless_castle.inc, same translation unit).
// BOTW Seamless Coop: a boss whose half-life scene never came does not stand still for the rest of the fight.
//
// Ganon and the Blights (also the castle's and the DLC's) share one rule in their AI programs: the hit that brings them to
// half their life is a "big damage, wait for the scene" action, and the AI starts that scene (Demo717_0, Demo712_<n>,
// Demo620_<n>) at that hit only. A copy that follows the partner's game passes half with its AI off: normally the partner's
// scene is shared and played here too. If it is not (the partner's boss died or the partner left just then, or each has
// their own story), our AI, back on, takes the next hit for that one and waits for a scene nobody starts: Ganon stood in
// Wait for 10 minutes, deaf to hits (2026-12-27, run s62: 4000 life with the four beasts in one game, 8000 in the other).
// So: a boss that passed half on this very copy, runs here, has had no such scene since and stands in the waiting
// animation for HALF_WAIT_NS gets the scene its AI program names, through the game's own event call. Nothing else is set.
// (When the AI takes that hit for a small one it goes on fighting, behind its barrier as in any second phase, run s63.)
// SAVAGEWIND_COOP_HALFSCENE=0: off. Test: tests/test_seamless_half.c.
#define HALF_WAIT_NS 6000000000ull
#define HALF_AGAIN_NS 15000000000ull
#define HALF_TRIES 3
#define HALF_RANGE 60.0f
static const struct { const char *kind, *flow, *entry, *wait; } half_scene[] = {
    {"Enemy_Ganon", "Demo717_0", "Demo717_0", "Wait"},
    {"Enemy_SiteBoss_Bow", "Demo712_0", "Demo712_0", "Wait"},
    {"Enemy_SiteBoss_Lsword", "Demo712_1", "Demo712_1", "Wait"},
    {"Enemy_SiteBoss_Sword", "Demo712_2", "Demo712_2", "Wait"},
    {"Enemy_SiteBoss_Spear", "Demo712_3", "Demo712_3", "Wait_Down"},
    {"Enemy_SiteBoss_Bow_Castle", "Demo712_0", "Demo712_0_Castle", "Wait"},
    {"Enemy_SiteBoss_Lsword_Castle", "Demo712_1", "Demo712_1_Castle", "Wait"},
    {"Enemy_SiteBoss_Sword_Castle", "Demo712_2", "Demo712_2_Castle", "Wait"},
    {"Enemy_SiteBoss_Spear_Castle", "Demo712_3", "Demo712_3_Castle", "Wait_Down"},
    {"Enemy_SiteBoss_Bow_R", "Demo620_1", "Demo620_1", "Wait"},
    {"Enemy_SiteBoss_Lsword_R", "Demo620_0", "Demo620_0", "Wait"},
    {"Enemy_SiteBoss_Sword_R", "Demo620_3", "Demo620_3", "Wait"},
    {"Enemy_SiteBoss_Spear_R", "Demo620_2", "Demo620_2", "Wait_Down"},
};
static struct HalfWatch {
    uint64_t actor, since, tried_ns;
    bool above, owed;  // seen above half on this copy; then at half or below, and no scene since
    bool seen;         // the scene ran here for this copy: never again
    int tries, kind;
} half_watch;
static int half_kind(const char *name) {
    for (int i = 0; i < (int)(sizeof half_scene / sizeof *half_scene); i++)
        if (!strcmp(name, half_scene[i].kind)) return i;
    return -1;
}
static bool half_is_scene(int k, const char *flow, const char *entry) {  // (a Blight's death is in the same flow: Die, Die_Castle)
    return !strcmp(flow, half_scene[k].flow) && !strncmp(entry, half_scene[k].flow, strlen(half_scene[k].flow));
}
// story.inc: a partner's scene our copy has had (theirs came late, by the rule below): a boss we fight does not play it twice.
static bool seamless_half_passed(const char *flow, const char *entry) {
    return half_watch.actor && half_watch.seen && half_is_scene(half_watch.kind, flow, entry);
}
// One frame of one boss. True: start its scene now. `scene`: that scene runs here.
static bool half_step(struct HalfWatch *w, uint64_t actor, int32_t life, int32_t full, bool ours, bool scene, bool busy,
                      bool waiting, uint64_t now) {
    if (w->actor != actor) {
        *w = (struct HalfWatch){.actor = actor, .kind = w->kind};
    }
    if (scene) w->seen = true;  // (a shared one can start before the partner's hits reach our copy: seen above half too)
    if (w->seen || life <= 0 || full <= 1) { w->owed = false; return false; }
    if (life * 2 > full) { w->above = true, w->owed = false, w->since = 0; return false; }
    if (w->above) w->above = false, w->owed = true, w->since = 0, w->tries = 0, w->tried_ns = 0;
    if (!w->owed || !ours || busy || !waiting) { w->since = 0; return false; }
    if (!w->since) w->since = now;
    if (now - w->since < HALF_WAIT_NS || w->tries >= HALF_TRIES || (w->tried_ns && now - w->tried_ns < HALF_AGAIN_NS)) return false;
    w->tries++, w->tried_ns = now;
    return true;
}
static void seamless_half_frame(Cpu *c) {
    static int on = -1;
    if (!sw_on_c(HALFSCENE, &on)) return;
    if (reload_guard()) { half_watch.actor = 0; return; }
    struct Enemy *e = NULL;
    int k = -1;
    for (int i = 0; i < enemy_count && !e; i++)
        if (enemies[i].actor && in_guest(enemies[i].actor) && (int32_t)LD32(enemies[i].actor + ENEMY_LIFE) > 0 &&
            (k = half_kind(enemies[i].name)) >= 0) e = &enemies[i];
    if (!e) return;  // (one such boss at a time; its copy is known by its actor)
    char flow[48] = "", entry[48] = "", as[64] = "";
    float to[3];
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    if (!in_guest(ev) || !text_at(LD64(ev + 0x68), flow, sizeof flow) || !text_at(LD64(ev + 0xc0), entry, sizeof entry)) flow[0] = 0;
    // (the scene moves our Link: not a player who lies down or is out of the fight)
    bool busy = in_guest(ev) || !local_in_world() || local_paused() || !downed_is_alive() ||
                actor_dist(e->actor, (const float *)(uintptr_t)(player_info_ptr() + 0x88), to) > HALF_RANGE;
    half_watch.kind = k;
    if (!busy) player_as_name(c, e->actor, as, sizeof as);
    // (ENEMYHP: the lower of both halves, so the game's own scene always comes first)
    int32_t full = e->raw > 1 && e->raw < e->base ? e->raw : e->base;
    if (!half_step(&half_watch, e->actor, (int32_t)LD32(e->actor + ENEMY_LIFE), full, !e->following,
                   half_is_scene(k, flow, entry), busy, !strcmp(as, half_scene[k].wait), plat_now_ns()))
        return;
    bool ok = event_start(c, LD64(player_info_ptr() + 0x60), half_scene[k].flow, half_scene[k].entry);
    LOG("[seamless] boss: %s waits for its half-life scene, which never came: %s (%s)\n", e->name, half_scene[k].entry,
        ok ? "started" : "refused");
}
