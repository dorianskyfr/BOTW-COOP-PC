// Fixed decor that breaks and was not shared (BOTW Seamless Coop, 2026-12-25, free co-op test at the Bokoblin camp of
// the Plateau): the wooden palisade one player broke stayed whole for the other. The names are the map's own actors
// that have a life and never move; trees, signs, lookouts and wooden scaffolds are trees.inc's, everything that rolls,
// floats or swings is a shared physics object. SAVAGEWIND_COOP_BREAKMORE=0: off. Tested by
// tests/test_seamless_breaknames.c.
#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static inline bool breakmore_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("SAVAGEWIND_COOP_BREAKMORE");
        on = !(e && !strcmp(e, "0"));
    }
    return on;
}
static inline bool breakmore_name(const char *n) {
    static const char *const names[] = {
        "Obj_ShieldFenceWood_", "Obj_DLC_ShieldFenceSnow_", "FldObj_FenceWoodDamage_", "FldObj_PileLogs_",
        "FldObj_DamageRock_", "FldObj_DamagePlant_", "FldObj_BirdNest_", "FldObj_HangedLamp_", "FldObj_RockZoraRelief_",
        "FldObj_ScaffoldIronDeathMT_", "FldObj_EnemyLookoutDeathMT_", "FldObj_SkullRockDeathMT_",
        "FldObj_StageWoodStanchion_", "TwnObj_HyruleCastleObject_Stanchion_",
        "TwnObj_HyruleCastleObject_Wallcrack_Before_", "DgnObj_PillarCrack_"};
    size_t l = strlen(n);
    if (l > 6 && (!strcmp(n + l - 6, "_Trunk") || !strcmp(n + l - 6, "_Stump"))) return false;  // (the pieces)
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (!strncmp(n, names[i], strlen(names[i]))) return true;
    return false;
}
