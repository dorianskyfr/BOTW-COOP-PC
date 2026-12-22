// Part of runtime/coop.c (included after seamless_rewards.inc, same translation unit).
// BOTW Seamless Coop: the collective victory (gap G5 of MIGRATION_AUDIT.md).
//
// Upstream (castle.inc) runs the castle's three flow entries in every game whose player is near enough: BossRoom0,
// GanonDead, BeastGanonDead (the Dark Beast's death: Demo147_0, the ending Demo148_0, the credits, the save star
// GameClear and the return to the title screen). A player too far away "did not take part": their game never ends.
// In Seamless Coop one victory is everyone's:
//   - a player connected but far away when the Dark Beast falls runs the same entry, through upstream's own catch-up
//     (castle_catch_up: the game's own HyruleCastle flow, started once calm; nothing set by hand), unless their save
//     has its star already;
//   - the victory is a journal entry (IsPlayed_Demo147_0, the Dark Beast's death scene): a player who was
//     disconnected, or who loads an older save of the same playthrough, gets the same catch-up when they come back.
// Never forced: life, the bosses and GameClear stay the game's own; a game whose Ganon is already gone does nothing.
// SAVAGEWIND_COOP_SEAMLESS_ENDING=0: off (upstream's rule).
#define SE_VICTORY "IsPlayed_Demo147_0"

static bool seamless_ending_on(void) {
    static int on = -1;
    return seamless_prog_on() && castle_on() && env_on("SAVAGEWIND_COOP_SEAMLESS_ENDING", &on);
}

// castle.inc castle_missed: a castle entry the partner ran while we were too far away still counts here.
static bool seamless_ending_far(const char *entry) {
    return seamless_ending_on() && gdt_get_bool("GameClear") != 1 && !strcmp(entry, "BeastGanonDead");
}

// (s9-ganon3) A partner catching up on the ending next to us: a save that has its star and is not at the Dark Beast now
// stays where it is (it was pulled out of a new fight with Ganon, into the credits again).
static bool seamless_ending_not_ours(const char *entry) {
    return seamless_ending_on() && !strcmp(entry, "BeastGanonDead") && gdt_get_bool("GameClear") == 1 &&
           gdt_get_bool("LastBossGanonBeastGenerateFlag") != 1;
}

// A journal entry that is not a flag to set but the victory to catch up (seamless_progress.inc sj_pending_frame).
static bool seamless_ending_entry(const char *flag) { return !strcmp(flag, SE_VICTORY); }
static void seamless_ending_owed(const char *why) {
    if (!seamless_ending_on()) return;
    if (gdt_get_bool("IsGanonLiving") == 0) {
        LOG("[seamless] victory (%s): Ganon is already gone here\n", why);
        return;
    }
    castle_missed("HyruleCastle", "BeastGanonDead", why);
}

// (s9-ganon3) Ganon dead here without his death scene: a player who comes back once the others have beaten him meets a
// Ganon who dies during his own entrance, and stays in an empty room. The game's own GanonDead entry (his death, then the
// Dark Beast's field) is then started like any castle scene missed. Its flags stay the game's own.
static void se_ganon_frame(uint64_t now) {
    static uint64_t since;
    bool dead = false;
    if (!castle_owed.entry[0] && local_in_world() && !event_running() && !reload_guard() &&
        gdt_get_bool("LastBossIncompleteGanonGenerateFlag") == 1 && gdt_get_bool("IsPlayed_Demo145_0") == 0 &&
        gdt_get_bool("LastBossGanonBeastGenerateFlag") == 0 && gdt_get_bool("IsGanonLiving") == 1) {
        const float *me = (const float *)(uintptr_t)(player_info_ptr() + 0x88);
        float p[3];
        for (int i = 0; i < enemy_count && !dead; i++) {
            const struct Enemy *e = &enemies[i];
            dead = e->actor && e->base > 1 && !strcmp(e->name, "Enemy_Ganon") &&
                   (int32_t)LD32(e->actor + ENEMY_LIFE) <= 0 && actor_dist(e->actor, me, p) < 100.0f;
        }
    }
    if (!dead) { since = 0; return; }
    if (!since) since = now;
    if (now - since < 8000000000ull) return;  // (his own scene starts within a few seconds)
    since = 0;
    castle_missed("HyruleCastle", "GanonDead", "Ganon died here without his scene");
}

// Our own victory: into the journal, and to every partner (a far one runs the ending too).
static void se_frame(uint64_t now) {
    static uint64_t next_ns;
    if (!seamless_ending_on() || now < next_ns || !local_in_world() || !sj_restore_checked()) return;
    next_ns = now + 1000000000ull;
    se_ganon_frame(now);
    if (gdt_get_bool(SE_VICTORY) != 1 || sj_find(&sj, SE_VICTORY, sj_crc) >= 0) return;
    if (sj_record(SJ_KIND_FLAG, SE_VICTORY, NULL, 0, coop_net_my_id()) < 0) return;
    SjWireEntry w = {SJ_KIND_FLAG, 0, 0, 0, {0}, {0}};
    snprintf(w.flag, sizeof w.flag, "%s", SE_VICTORY);
    sj_who_pack(w.who, sid.uid);
    bool sent = coop_net_send_event(COOP_EV_SEAMLESS_ENTRY, &w, sizeof w);
    LOG("[seamless] victory: the Dark Beast fell here: journal%s\n", sent ? ", sent to the partners" : "");
}
