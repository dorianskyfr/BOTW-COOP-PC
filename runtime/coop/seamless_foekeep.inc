// Part of runtime/coop.c (included after enemies_frame.inc, same translation unit). (BOTW Seamless Coop, FOEKEEP)
// Found by the natural run of 2026-12-25 (Plateau, the Cryonis shrine): the small Guardian stood in 0.5 m of water. The
// guest ran it; the host's copy, its AI off and moved from outside, was judged drowned by the host's game (damage kind
// 0x15/0x20 at full life), dropped its loot and went away, while the guest's fought on and its shots still hurt here.
// The game's drowning test compares the water's height over the actor with a limit from its physics, and a copy we move
// does not keep those like a real one. So a copy that follows is never judged drowned here: the game that runs the enemy
// decides, and once it stops sending it, the copy has its own AI again and drowns by itself if it is really too deep.
// SAVAGEWIND_COOP_FOEKEEP=0: off.
#define A_DROWN_TEST 0x7000b8d520ull  // (damage test object: +0x18 its actor) -> bool, the damage in x1..x6
static GuestFn fk_drown_orig;
static void fk_drown_hook(Cpu *c) {
    uint64_t a = LD64(c->x[0] + 0x18);
    fk_drown_orig(c);
    if (!(c->x[0] & 1) || !a) return;
    for (int i = 0; i < enemy_count; i++) {
        struct Enemy *e = &enemies[i];
        if (e->actor != a) continue;
        if (!e->following || e->mine || e->last <= 0) return;
        c->x[0] = 0;
        static uint32_t told;
        if (told != e->hash) {
            told = e->hash;
            LOG("[seamless] foekeep: %s %u follows the other game's: not drowned here (water %.2f, at %.2f, life %d)\n",
                e->name, e->hash, *(const float *)(uintptr_t)(a + 0x6f0), *(const float *)(uintptr_t)(a + 0x3b4), e->last);
        }
        return;
    }
}
// The ground Guardians have a drowning of their own, outside that test (their update, f_70005972a8): deeper in the water
// (actor+0x6f4) than a limit for 300 frames counted at +0x17b8, their life is set to 0. A copy we move read a depth that
// was not its own and died alone after ten seconds, for everybody (rc.4.3 tests, Expert, the lake shore: 6 of 10 runs;
// caught with a watchpoint on its life). While a copy follows, the count stays at 0: the game that runs it decides.
#define A_GUARDIAN_UPDATE 0x70005972a8ull  // (actor)
#define GUARDIAN_SUNK 0x17b8
static GuestFn fk_guardian_orig;
static void fk_guardian_hook(Cpu *c) {
    uint64_t a = c->x[0];
    for (int i = 0; i < enemy_count; i++)
        if (enemies[i].actor == a) {
            if (enemies[i].following && !enemies[i].mine && enemies[i].last > 0) ST32(a + GUARDIAN_SUNK, 0);
            break;
        }
    fk_guardian_orig(c);
}
static void foekeep_hooks_init(void) {
    static int on = -1;
    if (!sw_on_c(FOEKEEP, &on)) return;
    if ((fk_drown_orig = dispatch_lookup(A_DROWN_TEST)))
        hle_override(A_DROWN_TEST, fk_drown_hook, "coop following enemy: drowning test");
    if ((fk_guardian_orig = dispatch_lookup(A_GUARDIAN_UPDATE)))
        hle_override(A_GUARDIAN_UPDATE, fk_guardian_hook, "coop following Guardian: its own drowning");
    LOG("[seamless] foekeep: drowning test %s, Guardians' own %s\n", fk_drown_orig ? "watched" : "not found",
        fk_guardian_orig ? "watched" : "not found");
}
