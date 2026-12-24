// The fixed breakable decor shared by runtime/coop_breaknames.h, and what must stay with its own system.
#include "coop_breaknames.h"
#include <stdio.h>
int main(void) {
    static const char *const yes[] = {"Obj_ShieldFenceWood_A_M_01", "Obj_ShieldFenceWood_A_M_03", "Obj_DLC_ShieldFenceSnow_A_M_01",
                                      "FldObj_FenceWoodDamage_A_01_NearEnemy", "FldObj_PileLogs_A_01", "DgnObj_PillarCrack_A",
                                      "TwnObj_HyruleCastleObject_Wallcrack_Before_A_01", "FldObj_SkullRockDeathMT_A_01"};
    static const char *const no[] = {"", "Obj_BoardWood_Square_01", "DgnObj_BoardWood_A", "DgnObj_HangedLamp_A", "Kibako_Contain_01",
                                     "FldObj_ScaffoldWood_A_03", "FldObj_EnemyLookoutBanana_A_01", "FldObj_SignboardWood_A_01",
                                     "FldObj_PileLogs_A_01_Trunk", "Obj_LiftRockWhite_A_01", "TBox_Field_Wood", "Obj_TreeConifer_A_01"};
    for (size_t i = 0; i < sizeof yes / sizeof *yes; i++)
        if (!breakmore_name(yes[i])) { printf("FAIL: %s not shared\n", yes[i]); return 1; }
    for (size_t i = 0; i < sizeof no / sizeof *no; i++)
        if (breakmore_name(no[i])) { printf("FAIL: %s shared\n", no[i]); return 1; }
    printf("breaknames: ok\n");
    return 0;
}
