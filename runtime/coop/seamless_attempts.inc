// Seamless ATTEMPTS: a quest's running try is nobody else's business until it is won (rules: ../coop_attempts.h).
// SAVAGEWIND_COOP_ATTEMPTS=0: off (these steps are shared like any other).
static bool attempts_on(void) {
    static int on = -1;
    return sw_on_c(ATTEMPTS, &on);
}
static bool attempt_own_flag(const char *f) { return attempt_own(f) && attempts_on(); }
// A try is running: the game forbids the map's travel meanwhile. (Not SaveProhibition alone: with "Host saves for everyone" it
// is on all the time for a guest, and tells nothing.)
static bool attempt_running(void) { return gdt_get_bool("WarpProhibition") != 0 || save_forbidden_by_game(); }
static struct { __typeof__(acq) a; uint64_t calm_ns; } attempt_kept[2];
// gate.inc acq_send: this flag and what came with it, ready to go. True: kept here for now.
static bool attempt_keep(void) {
    if (!attempt_result(acq.w.flag) || !attempts_on() || !attempt_running()) return false;
    int k = 0;
    while (k < 1 && attempt_kept[k].a.open && strcmp(attempt_kept[k].a.w.flag, acq.w.flag)) k++;
    attempt_kept[k].a = acq, attempt_kept[k].a.open = true, attempt_kept[k].calm_ns = 0;
    LOG("[seamless] try: %s is on, the try is running: sent once it is won\n", acq.w.flag);
    return true;
}
static void attempts_forget(void) { attempt_kept[0].a.open = attempt_kept[1].a.open = false; }  // (another save is loading)
static void attempts_frame(Cpu *c, uint64_t now) {
    if (!attempts_on() || !local_in_world()) return;
    bool running = attempt_running() || !sj_calm() || !sj_restore_checked();
    for (int k = 0; k < 2; k++) {
        if (!attempt_kept[k].a.open) continue;
        if (running) attempt_kept[k].calm_ns = 0;
        else if (!attempt_kept[k].calm_ns) attempt_kept[k].calm_ns = now;
        AttemptDue due = attempt_due(running, gdt_get_bool(attempt_kept[k].a.w.flag),
                                     attempt_kept[k].calm_ns ? now - attempt_kept[k].calm_ns : 0);
        if (due == ATTEMPT_WAIT || (due == ATTEMPT_SEND && acq.open)) continue;  // (another one is being gathered)
        attempt_kept[k].a.open = false;
        LOG("[seamless] try: %s %s\n", attempt_kept[k].a.w.flag, due == ATTEMPT_SEND ? "won: sent now" : "taken back by the game: nothing sent");
        if (due == ATTEMPT_SEND) acq = attempt_kept[k].a, acq.open = true, acq_send();
    }
    static uint64_t next_ns;
    static int stuck;
    if (now < next_ns) return;
    next_ns = now + 1000000000ull;
    stuck = !running && attempt_race_stuck(gdt_get_bool("SunazarashiRace_Step2"), gdt_get_bool("SunazarashiRace_IfGetOff"),
                                           gdt_get_bool("SunazarashiRace_Step3"), gdt_get_bool("SunazarashiRace_Finish")) ? stuck + 1 : 0;
    if (stuck < 5) return;
    stuck = 0;
    LOG("[seamless] try: the seal race was \"running\" here with nobody in it: can be started again (%s)\n",
        gdt_set_bool(c, "SunazarashiRace_Step2", false) ? "ok" : "failed");
}
