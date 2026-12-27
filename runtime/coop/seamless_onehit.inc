// Seamless ONEHIT: the one-hit challenge of the Champions' Ballad stays each player's own (rules: ../coop_onehit.h).
// SAVAGEWIND_COOP_ONEHIT=0: off (its steps are shared like any other quest's).
static bool onehit_on(void) {
    static int on = -1;
    return sw_on_c(ONEHIT, &on);
}
static bool onehit_own_flag(const char *f) { return onehit_flag(f) && onehit_on(); }
static bool onehit_own_item(const char *item) { return onehit_sword(item) && onehit_on(); }
static bool onehit_own_scene(const char *flow) { return onehit_scene(flow) && onehit_on(); }
static bool onehit_altar(const char *flow) { return !strcmp(flow, "FldObj_DLC_BlowSwordBase_A") && onehit_on(); }
// A partner's end waits until our own challenge is over or left.
static bool onehit_waits(const char *flag) {
    return !strncmp(flag, "BalladOfHeroes_", 15) && onehit_on() &&
           onehit_holds(flag, gdt_get_bool("BalladOfHeroes_Step02"), gdt_get_bool("BalladOfHeroes_Step03"));
}
static void onehit_frame(Cpu *c, uint64_t now) {
    static uint64_t next_ns;
    static OneHitDue last;
    static int same;  // (the same answer three times in a row: never between two flags of one scene)
    if (now < next_ns || !onehit_on()) return;
    next_ns = now + 1000000000ull;
    if (!sj_calm() || !sj_restore_checked()) { same = 0; return; }
    bool sword = pouch_count_of("Weapon_Sword_502") != 0 || pouch_count_of("Weapon_Sword_503") != 0;  // (not readable: ours)
    OneHitDue due = onehit_due(gdt_get_bool("BalladOfHeroes_Step02"), gdt_get_bool("BalladOfHeroes_Step03"),
                               gdt_get_bool("BalladOfHeroes_Retire"), gdt_get_bool("Ichigeki_Sword_Appear"), sword);
    same = due == last ? same + 1 : 1, last = due;
    if (due == ONEHIT_OK || same < 3) return;
    same = 0;
    bool ok = true;
    if (due != ONEHIT_SWORD_BACK) {  // (what the game itself writes when the challenge is left, or won)
        for (int i = 0; i < ONEHIT_STEPS; i++) {
            int on = gdt_get_bool(onehit_steps[i]), want = due == ONEHIT_OVER;
            if (on >= 0 && on != want) ok &= gdt_set_bool(c, onehit_steps[i], want);
        }
        static const char *const off[] = {"HeroSoulProhibition", "BloodyMoonProhibition"};
        for (int i = 0; i < 2; i++)
            if (gdt_get_bool(off[i]) == 1) ok &= gdt_set_bool(c, off[i], false);
    }
    ok &= gdt_set_bool(c, "Ichigeki_Sword_Appear", due != ONEHIT_OVER && gdt_get_bool("BalladOfHeroes_Retire") == 1);
    LOG("[seamless] one-hit challenge: %s (%s)\n",
        due == ONEHIT_OVER ? "won by a partner, over here too" : due == ONEHIT_NOT_OURS
            ? "begun by a partner only: not ours, the sword is on its altar" : "the sword is on its altar here too",
        ok ? "ok" : "failed");
}
