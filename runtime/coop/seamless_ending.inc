// Part of runtime/coop.c (included after seamless_rewards.inc, same translation unit).
// BOTW Seamless Coop: the collective victory (gap G5 of MIGRATION_AUDIT.md).
//
// Upstream (castle.inc) runs the castle's three flow entries in every game whose player is near enough: BossRoom0,
// GanonDead, BeastGanonDead (the Dark Beast's death: Demo147_0, the ending Demo148_0, the credits, the save star
// GameClear and the return to the title screen). A player too far away "did not take part": their game never ends.
// In Seamless Coop one victory is everyone's:
//   - a player connected but far away when the Dark Beast falls runs the same entry, through upstream's own catch-up
//     (castle_catch_up: the game's own HyruleCastle flow, started once calm; nothing set by hand);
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
    return seamless_ending_on() && !strcmp(entry, "BeastGanonDead");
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

// Our own victory: into the journal, and to every partner (a far one runs the ending too).
static void se_frame(uint64_t now) {
    static uint64_t next_ns;
    if (!seamless_ending_on() || now < next_ns || !local_in_world() || !sj_restore_checked()) return;
    next_ns = now + 1000000000ull;
    if (gdt_get_bool(SE_VICTORY) != 1 || sj_find(&sj, SE_VICTORY, sj_crc) >= 0) return;
    if (sj_record(SJ_KIND_FLAG, SE_VICTORY, NULL, 0, coop_net_my_id()) < 0) return;
    SjWireEntry w = {SJ_KIND_FLAG, 0, 0, 0, {0}, {0}};
    snprintf(w.flag, sizeof w.flag, "%s", SE_VICTORY);
    sj_who_pack(w.who, sid.uid);
    bool sent = coop_net_send_event(COOP_EV_SEAMLESS_ENTRY, &w, sizeof w);
    LOG("[seamless] victory: the Dark Beast fell here: journal%s\n", sent ? ", sent to the partners" : "");
}
