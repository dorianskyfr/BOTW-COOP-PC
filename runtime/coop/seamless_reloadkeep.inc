// Part of runtime/coop.c (included by gate.inc before sk_frame, same translation unit).
// (BOTW Seamless Coop, EARLYKILLS) After a death, what was killed or taken since the save is so before the world is made.
//
// Real game of two players, 2026-12-28 (Expert, Great Plateau, 14 deaths of the host): the save loaded after a Game Over has
// its enemies alive. SESSIONKILLS put their flags on again only once the world was loaded, 2 to 6 s after the game had made
// them ("3 of 7 enemy flags were off here, set again"): they stood up in that game alone, were killed by enemies_frame.inc
// ("set up here now (life 72): it dies here too") and dropped their horns and weapons a second time. The same for items on
// the ground, made and then removed. So the flags are put on while the save loads, as soon as its own are in: the
// game then never makes them alive. One that is set up alive all the same is removed, without a death nor loot.
// SAVAGEWIND_COOP_EARLYKILLS=0: once the world is loaded only, as before.
static int earlykills_c = -1;
static struct { uint64_t next_ns, load_ns; int kills, taken; } rkeep;
static bool reload_keep_flag(Cpu *c, const char *flag) {
    if (gdt_get_bool(flag) != 0 || !gdt_set_bool(c, flag, true)) return false;
    gone_quiet(flag);
    return true;
}
static void reload_keep_frame(Cpu *c, uint64_t now) {
    if (!sw_on_c(EARLYKILLS, &earlykills_c)) return;
    if (local_in_world() || !reload_guard()) {
        if (rkeep.kills || rkeep.taken)
            LOG("[seamless] reload: %d enemies and %d items of the session put back as they were while the save loaded\n",
                rkeep.kills, rkeep.taken);
        rkeep.kills = rkeep.taken = 0, rkeep.next_ns = 0;
        return;
    }
    rkeep.load_ns = now;  // (still loading: every kill known now is older than the world to come)
    if (now < rkeep.next_ns || coop_save_busy()) return;
    rkeep.next_ns = now + 30000000ull;  // (looked at again: the save's own flags may come in after a first look)
    if (sk_on())
        for (int i = 0; i < sk_n; i++) rkeep.kills += reload_keep_flag(c, sk_list[i].flag);
    if (!revive.pending || !reloadsync_on()) return;  // (a save chosen from the menu: its items are its own)
    for (int i = 0; i < session_world_flag_n; i++)
        if (!session_world_flags[i].keys) rkeep.taken += reload_keep_flag(c, session_world_flags[i].flag);
}
// (enemies_frame.inc) This enemy, set up alive here, was dead before our world was loaded: it is not to die once more.
static bool reload_keep_ghost(uint32_t hash) {
    if (!rkeep.load_ns || !sw_on_c(EARLYKILLS, &earlykills_c)) return false;
    for (int i = 0; i < sk_n; i++)
        if (sk_list[i].hash == hash) return sk_list[i].at_ns < rkeep.load_ns;
    return false;
}
