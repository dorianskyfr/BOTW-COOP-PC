// Part of runtime/coop.c (included after seamless_progress.inc, same translation unit).
// BOTW Seamless Coop: each player's own Divine Beast rewards (gap G4 of MIGRATION_AUDIT.md).
//
// One victory frees a Divine Beast for everyone (Clear_Remains<X> is shared progress at any distance and kept in the
// journal for late and returning players). Each player still gets the beast's two rewards in their own game:
//   - the heart container the Blight leaves (MaxHartValue + 4 quarters, flag Get_HeartUtuwa_<X>);
//   - the Champion's ability (key item Obj_HeroSoul_<race>, flags IsGet_Obj_HeroSoul_<race> and the gift scene's
//     IsPlayed_DemoNNN_0, as the game itself does on load when the ability is missing: PauseMenuDataMgr's "add
//     missing champion powers", zeldaret/botw uiPauseMenuDataMgr.cpp).
// A player inside the beast at the victory picks up their own heart container (the heart's map flag stays each
// player's own: seamless_flag_private), and their own game gives the ability in its scene. A player who was elsewhere,
// disconnected, or loads an older save gets what they lack here, once, when calm (in the world, no scene, not saving,
// outside that beast). Nothing is given twice: the flags above say what this game already has.
// Data checked on BOTW-COOP-mod's real saves (rdn34: both players MaxHartValue 16 -> 20, Get_HeartUtuwa_Fire,
// IsGet_Obj_HeroSoul_Goron). Heart map hashes from its logs (Water, Fire, Wind; Naboris' not seen yet).
// SAVAGEWIND_COOP_SEAMLESS_REWARDS=0: off.
static const struct {
    const char *beast, *soul, *dlc_soul, *demo;
    uint32_t heart_hash;
} sr_tab[4] = {
    {"Water", "Obj_HeroSoul_Zora", "Obj_DLC_HeroSoul_Zora", "IsPlayed_Demo122_0", 3046120871u},
    {"Fire", "Obj_HeroSoul_Goron", "Obj_DLC_HeroSoul_Goron", "IsPlayed_Demo116_0", 2224435968u},
    {"Wind", "Obj_HeroSoul_Rito", "Obj_DLC_HeroSoul_Rito", "IsPlayed_Demo119_0", 2805247992u},
    {"Electric", "Obj_HeroSoul_Gerudo", "Obj_DLC_HeroSoul_Gerudo", "IsPlayed_Demo125_0", 0},
};
#define SR_SETTLE_NS 8000000000ull  // calm this long with the reward missing before it is given

static bool seamless_rewards_on(void) {
    static int on = -1;
    return seamless_prog_on() && sw_on_c(SEAMLESS_REWARDS, &on);
}

// A placed actor whose map flag stays each player's own (gate.inc named_seen): heart containers and stamina vessels,
// so a partner taking theirs does not make ours vanish (upstream shares everything inside a beast).
static bool own_flags_on(void);
static bool seamless_flag_private(const char *actor) {
    if (!strcmp(actor, "Weapon_Sword_070")) return own_flags_on();  // (the Master Sword: coop_ownflags.h)
    return seamless_rewards_on() &&
           (!strcmp(actor, "Obj_HeartUtuwa_A_01") || !strcmp(actor, "Obj_StaminaUtuwa_A_01"));
}

// A progress flag each game keeps to itself: the "N Divine Beasts freed" steps of the main quest. Each game sets the
// next one when a beast is freed there (or here, on catch-up), so one shared from a partner who freed another beast
// first made ours skip a step (live test s4-ruta-lib, 2026-12-21: J1's first liberation recorded as the 2nd).
#include "../coop_ownflags.h"
static bool own_flags_on(void) {
    static int on = -1;
    return sw_on_c(OWNFLAGS, &on);
}
static bool own_sword_item(const char *item) { return !strcmp(item, "Weapon_Sword_070") && own_flags_on(); }
static bool seamless_placed_own(const char *flag) { return own_sword_placed(flag) && own_flags_on(); }
static bool seamless_flag_own(const char *flag) {
    if (attempt_own_flag(flag)) return true;  // (seamless_attempts.inc)
    if (onehit_own_flag(flag)) return true;  // (seamless_onehit.inc)
    if (own_flags_on() && own_flag_name(flag)) return true;  // (the trial's end, a fairy awake: coop_ownflags.h)
    return seamless_rewards_on() && !strncmp(flag, "Find_4Relic_", 12) && strlen(flag) == 20 &&
           !strcmp(flag + 15, "Clear");  // (Find_4Relic_1stClear .. 4thClear)
}

// The Divine Beasts' heart containers this save has (0..4; -1: not readable).
static int sr_beast_hearts(void) {
    int n = 0;
    for (int b = 0; b < 4; b++) {
        char heart[40];
        snprintf(heart, sizeof heart, "Get_HeartUtuwa_%s", sr_tab[b].beast);
        int on = gdt_get_bool(heart);
        if (on < 0) return -1;
        n += on == 1;
    }
    return n;
}

// (OWNFLAGS) Saves that took such a flag from a partner before: put right once a second, out of any scene.
static void own_flags_frame(Cpu *c, uint64_t now) {
    static uint64_t next_ns;
    if (now < next_ns || !own_flags_on() || !sj_calm() || !sj_restore_checked()) return;
    next_ns = now + 1000000000ull;
    int on[4];
    for (int i = 0; i < 4; i++) {
        char f[24];
        snprintf(f, sizeof f, "RevivalGreatFairy%d", i + 1);
        on[i] = gdt_get_bool(f);
    }
    int32_t have = 0, want;
    if (gdt_get_s32("FairyRevivalNum", &have) && (want = own_fairies(on, have)) != have)
        LOG("[seamless] great fairies: %d counted, %d awake: set (%s)\n", (int)have, (int)want,
            gdt_set_s32(c, "FairyRevivalNum", want) ? "ok" : "failed");
    if (own_trial_not_ours(gdt_get_bool("100enemy_Finish"), gdt_get_bool("100enemy_Clear_Senior")))
        LOG("[seamless] Trial of the Sword: over here by a partner's flag only: ours to win again (%s)\n",
            gdt_set_bool(c, "100enemy_Finish", false) ? "ok" : "failed");
    static int sword_n;
    sword_n = own_sword_lost(gdt_get_bool(OWN_SWORD_PLACED), gdt_get_bool("IsGet_Weapon_Sword_070"),
                             pouch_count_of("Weapon_Sword_070")) ? sword_n + 1 : 0;
    if (sword_n >= 3 && !(sword_n = 0))
        LOG("[seamless] Master Sword: gone from its pedestal, never pulled here: back in (%s)\n",
            gdt_set_bool(c, OWN_SWORD_PLACED, false) ? "ok" : "failed");
    static int assault_n;  // (the same answer three times in a row: never between two flags of one scene)
    int to = own_assault(gdt_get_bool("Water_Relic_Step2"), gdt_get_bool("Water_Relic_BattleTime"),
                         gdt_get_bool("Water_Relic_Step4"), gdt_get_bool("Clear_RemainsWater"));
    assault_n = to < 0 ? 0 : assault_n + 1;
    if (assault_n < 3) return;
    assault_n = 0;
    LOG("[seamless] Ruta's assault: begun %s here: %s (%s)\n", to ? "and won, not" : "elsewhere only,",
        to ? "set" : "Sidon waits on the dock again", gdt_set_bool(c, "Water_Relic_Step2", to != 0) ? "ok" : "failed");
}

static int32_t sr_check_max;  // a heart container given: the max hearts expected at the next look (0: none)
static void sr_frame(Cpu *c, uint64_t now) {
    static uint64_t next_ns, missing_since[4][2];
    if (!seamless_rewards_on() || now < next_ns) return;
    next_ns = now + 1000000000ull;
    if (sr_check_max) {
        int32_t m = 0;
        gdt_get_s32("MaxHartValue", &m);
        LOG("[seamless] reward: max hearts now %d quarters (%s)\n", (int)m, m == sr_check_max ? "as expected" : "NOT as expected");
        sr_check_max = 0;
    }
    if (!sj_calm() || !sj_restore_checked() || now - last_local.placed_since_ns < 5000000000ull) {
        memset(missing_since, 0, sizeof missing_since);  // (calm time only counts in one piece)
        return;
    }
    int here = beast_here();
    const char *inside = here >= 0 ? beast_tab[here].name : "";
    int cleared = 0;
    bool soul_given = false;
    for (int b = 0; b < 4; b++) {
        char clear[40], heart[40];
        snprintf(clear, sizeof clear, "Clear_Remains%s", sr_tab[b].beast);
        if (gdt_get_bool(clear) != 1) {
            missing_since[b][0] = missing_since[b][1] = 0;
            continue;
        }
        cleared++;
        // the Champion's ability
        int32_t soul = pouch_count_of(sr_tab[b].soul), dlc = pouch_count_of(sr_tab[b].dlc_soul);
        if (soul == 0 && dlc <= 0) {
            if (!missing_since[b][0]) missing_since[b][0] = now;
            else if (now - missing_since[b][0] >= SR_SETTLE_NS) {
                give_shared_item(c, sr_tab[b].soul, 1);
                char got[48];
                snprintf(got, sizeof got, "IsGet_%s", sr_tab[b].soul);
                if (gdt_get_bool(got) == 0) gdt_set_bool(c, got, true);
                if (gdt_get_bool(sr_tab[b].demo) == 0) gdt_set_bool(c, sr_tab[b].demo, true);
                int32_t after = pouch_count_of(sr_tab[b].soul);
                LOG("[seamless] reward: %s freed, our Champion's ability %s %s (pouch %d -> %d)\n", sr_tab[b].beast,
                    sr_tab[b].soul, after > 0 ? "given" : "could NOT be given", (int)soul, (int)after);
                soul_given = after > 0;
                missing_since[b][0] = 0;
            }
        } else missing_since[b][0] = 0;
        // the heart container (never inside that beast: its own may still lie there for us)
        snprintf(heart, sizeof heart, "Get_HeartUtuwa_%s", sr_tab[b].beast);
        if (gdt_get_bool(heart) == 0 && strcmp(inside, sr_tab[b].beast)) {
            if (!missing_since[b][1]) missing_since[b][1] = now;
            else if (now - missing_since[b][1] >= SR_SETTLE_NS) {
                int32_t max = 0;
                gdt_get_s32("MaxHartValue", &max);
                bool ok = max >= 12 && max + 4 <= 120 && sinv_apply_hearts(c, max + 4);
                if (ok || max + 4 > 120) {  // (at the cap: the container counts as had, as the game does)
                    gdt_set_bool(c, heart, true);
                    if (sr_tab[b].heart_hash) {
                        char obj[80];
                        snprintf(obj, sizeof obj, "MainFieldDungeon_Obj_HeartUtuwa_A_01_%u", sr_tab[b].heart_hash);
                        if (gdt_get_bool(obj) == 0) gdt_set_bool(c, obj, true);
                    }
                }
                // (the flag store's read side catches up at the frame's end: the value is read back next second)
                LOG("[seamless] reward: %s freed, our heart container %s (max hearts %d -> %d quarters)\n",
                    sr_tab[b].beast, ok ? "given" : max + 4 > 120 ? "not given: hearts at the cap" : "could NOT be given",
                    (int)max, (int)(ok ? max + 4 : max));
                if (ok) sr_check_max = max + 4;
                missing_since[b][1] = 0;
            }
        } else missing_since[b][1] = 0;
    }
    // (as the game's load fix after a missing ability: the "N beasts freed" step of the main quest)
    if (soul_given && cleared >= 1 && cleared <= 4) {
        static const char *const nth[4] = {"Find_4Relic_1stClear", "Find_4Relic_2ndClear", "Find_4Relic_3rdClear",
                                           "Find_4Relic_4thClear"};
        for (int k = 0; k < cleared; k++)
            if (gdt_get_bool(nth[k]) == 0) {
                gdt_set_bool(c, nth[k], true);
                LOG("[seamless] reward: %s set (%d Divine Beasts freed here)\n", nth[k], cleared);
            }
    }
}
