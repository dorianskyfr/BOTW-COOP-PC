// Part of runtime/coop.c (included after seamless_ending.inc, same translation unit).
// BOTW Seamless Coop: a Blight of the castle the players have beaten together is not fought again after a death.
//
// The Sanctum's flow (HyruleCastle, BossRoom0) fights again every Blight whose Divine Beast is not freed, one after the
// other. A player who dies there loads the save made before the first one. The beaten Blights fell again by themselves
// as soon as they came in (their damage is kept, BOSSKEEPHP), but each with both its scenes: with two players dying in
// turn, one was always watching scenes while the other fought alone (2026-12-26, run s18-chateau2).
// The flow passes a Blight whose castle scene was played and which is dead in the castle. Both flags are set here for a
// Blight whose shared life total is already spent in this session, only while BossRoom0 runs and before its scene.
// (That the flow passes on these two flags, and only once it runs, was found by upstream: castle_blight_skip, 0.7.1.)
// Alone, or for a Blight nobody has beaten: the game's own rule. SAVAGEWIND_COOP_CASTLERESUME=0: off.
static bool castle_blight_spent(const char *kind) {
    char name[40];
    snprintf(name, sizeof name, "Enemy_SiteBoss_%s_Castle", kind);
    for (int i = 0; i < enemy_count; i++) {
        const struct Enemy *e = &enemies[i];
        if (e->base <= 1 || strcmp(e->name, name)) continue;
        uint32_t r = coop_net_remote_damage(e->hash);
        return (int64_t)(e->own - e->own_base) + (r >= e->remote_base ? r - e->remote_base : r) >= (int64_t)e->base;
    }
    return false;
}
static void seamless_castle_frame(Cpu *c) {
    static int on = -1;
    if (!env_on("SAVAGEWIND_COOP_CASTLERESUME", &on) || reload_guard() || coop_net_players(5.0) < 2) return;
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    char flow[48], entry[48];
    if (!in_guest(ev) || !text_at(LD64(ev + 0x68), flow, sizeof flow) || !text_at(LD64(ev + 0xc0), entry, sizeof entry) ||
        strcmp(flow, "HyruleCastle") || strcmp(entry, "BossRoom0"))
        return;
    static const char *const nm[4] = {"Wind", "Fire", "Electric", "Water"};  // (their scenes: Demo141_0 to Demo141_3)
    static const char *const kind[4] = {"Bow", "Sword", "Lsword", "Spear"};
    for (int i = 0; i < 4; i++) {
        char flag[2][48];
        snprintf(flag[0], sizeof flag[0], "IsHyruleCastlePGanon%sDead", nm[i]);
        snprintf(flag[1], sizeof flag[1], "IsPlayed_Demo141_%d", i);
        if (gdt_get_bool(flag[0]) != 0 || gdt_get_bool(flag[1]) != 0 || !castle_blight_spent(kind[i])) continue;
        bool ok = true;
        for (int k = 0; k < 2; k++) {  // (as flags from a partner: not sent back)
            applied[applied_next].crc = crc_of(flag[k]), applied[applied_next].at_ns = plat_now_ns();
            applied_next = (applied_next + 1) % 64;
            ok = gdt_set_bool(c, flag[k], true) && ok;
        }
        LOG("[coop] castle: %sblight was beaten together already: not fought again (%s)\n", nm[i], ok ? "ok" : "failed");
    }
}
