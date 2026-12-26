// Part of runtime/coop.c (included after seamless_ending.inc, same translation unit).
// BOTW Seamless Coop: a Blight of the castle the players have beaten together is not fought again after a death.
//
// The Sanctum's flow (HyruleCastle, BossRoom0) fights again every Blight whose Divine Beast is not freed, one after the
// other. A player who dies there loads the save made before the first one. The beaten Blights fell again by themselves
// as soon as they came in (their damage is kept, BOSSKEEPHP), but each with both its scenes: with two players dying in
// turn, one was always watching scenes while the other fought alone (2026-12-26, run s18-chateau2).
// The flow passes a Blight whose castle scene was played and which is dead in the castle. Both flags are set here for a
// Blight whose shared life total is already spent in this session, only while BossRoom0 runs and it does not stand here.
// (That the flow passes on these two flags, and only once it runs, was found by upstream: castle_blight_skip, 0.7.1.)
// Alone, or for a Blight nobody has beaten: the game's own rule. SAVAGEWIND_COOP_CASTLERESUME=0: off.
static bool castle_blight_spent(const char *kind) {
    char name[40];
    snprintf(name, sizeof name, "Enemy_SiteBoss_%s_Castle", kind);
    for (int i = 0; i < enemy_count; i++) {
        const struct Enemy *e = &enemies[i];
        if (e->base <= 1 || strcmp(e->name, name)) continue;
        uint32_t r = coop_net_remote_damage(e->hash);
        if (e->actor) return false;  // (it stands here: it falls by itself)
        return (int64_t)(e->own - e->own_base) + (r >= e->remote_base ? r - e->remote_base : r) >= (int64_t)e->base;
    }
    return false;
}
static const char *const sc_beast[4] = {"Wind", "Fire", "Electric", "Water"};  // (their scenes: Demo141_0 to Demo141_3)
static const char *const sc_kind[4] = {"Bow", "Lsword", "Sword", "Spear"};  // (the greatsword is Fireblight, the sword Thunderblight)
static bool sc_half[4];  // our own fight went past that Blight's half-life scene (Demo712_<i>, entry Demo712_<i>_Castle)

// story.inc: the scene of a Blight that is over, or past its half, here. A player who came back after a death goes through
// it again in their own game; it pulled the one fighting the next Blight out of the fight (s19-fusion1).
static bool seamless_castle_passed(const char *flow, const char *entry) {
    static int on = -1;
    int i = strncmp(flow, "Demo712_", 8) ? -1 : flow[8] - '0';
    if (i < 0 || i > 3 || flow[9] || !sw_on_c(CASTLERESUME, &on)) return false;
    char dead[48];
    snprintf(dead, sizeof dead, "IsHyruleCastlePGanon%sDead", sc_beast[i]);
    if (!strcmp(entry, "Die_Castle")) return gdt_get_bool(dead) == 1;
    size_t n = strlen(entry);
    return n > 7 && !strcmp(entry + n - 7, "_Castle") && (sc_half[i] || gdt_get_bool(dead) == 1);
}
static void seamless_castle_frame(Cpu *c) {
    static int on = -1;
    if (reload_guard()) memset(sc_half, 0, sizeof sc_half);  // (a save is loaded: the room starts again)
    if (!sw_on_c(CASTLERESUME, &on) || reload_guard() || !coop_net_players(5.0)) return;
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    char flow[48], entry[48];
    if (!in_guest(ev) || !text_at(LD64(ev + 0x68), flow, sizeof flow) || !text_at(LD64(ev + 0xc0), entry, sizeof entry)) return;
    if (!strncmp(flow, "Demo712_", 8) && flow[8] >= '0' && flow[8] <= '3' && !flow[9] && strcmp(entry, "Die_Castle") && strstr(entry, "_Castle"))
        sc_half[flow[8] - '0'] = true;
    if (strcmp(flow, "HyruleCastle") || strcmp(entry, "BossRoom0")) return;
    for (int i = 0; i < 4; i++) {
        char flag[2][48];
        snprintf(flag[0], sizeof flag[0], "IsHyruleCastlePGanon%sDead", sc_beast[i]);
        snprintf(flag[1], sizeof flag[1], "IsPlayed_Demo141_%d", i);
        // (the scene's flag alone may have come from the partner: only the Blight standing here says its fight has begun)
        if (gdt_get_bool(flag[0]) != 0 || !castle_blight_spent(sc_kind[i])) continue;
        bool ok = true;
        for (int k = 0; k < 2; k++) {  // (as flags from a partner: not sent back)
            applied_add(flag[k]);
            ok = gdt_set_bool(c, flag[k], true) && ok;
        }
        LOG("[coop] castle: %sblight was beaten together already: not fought again (%s)\n", sc_beast[i], ok ? "ok" : "failed");
    }
}
