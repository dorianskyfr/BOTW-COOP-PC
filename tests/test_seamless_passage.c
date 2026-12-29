// The ways opened and the malice eyes (runtime/coop/seamless_passage.h).
#include "coop/seamless_passage.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    uint32_t h = 0;
    const char *m = NULL;
    OK(pass_flag("MainField_WallCrack_1588212217", &h, &m) == PASS_KEEP && h == 1588212217u && !strcmp(m, "MainField"));
    OK(pass_flag("MainField_IceWall_Tower_97393643", &h, &m) == PASS_KEEP && h == 97393643u);
    OK(pass_flag("MainFieldDungeon_WallCrack_Wind_2324638353", &h, &m) == PASS_KEEP && !strcmp(m, "MainFieldDungeon"));
    OK(pass_flag("MainField_TwnObj_AncientCandlePoleRoofOff_A_01_87671980", &h, &m) == PASS_LAMP && h == 87671980u);
    OK(pass_flag("MainFieldDungeon_TwnObj_GanonGrudgeSolid_Eyeball_A_01_477411398", &h, &m) == PASS_EYE);
    // what is each player's own, or comes back: not told
    static const char *const no[] = {"MainField_TBox_Field_Iron_123", "MainField_Obj_Mineral_A_01_123", "MainField_Pot_123",
        "MainField_Enemy_Golem_Middle_123", "AocField_IceWall_123", "CDungeon_WallCrack_123", "MainField_WallCrack",
        "MainField_WallCrack_", "MainField_WallCrack_12a", "MainField_WallCrack_0", "MainField_WallCrack_99999999999",
        "MainField_FldObj_KorokStoneLift_A_01_5", "MainField_Npc_HiddenKorokGround_5", "", "MainField_", "MainField__5"};
    for (size_t i = 0; i < sizeof no / sizeof *no; i++) OK(pass_flag(no[i], NULL, NULL) == PASS_NONE);
    OK(!strcmp(pass_map("MainField"), "MainField") && !strcmp(pass_map("MainFieldDungeon/RemainsFire"), "MainFieldDungeon"));
    OK(!pass_map("CDungeon041") && !pass_map("AocField") && !pass_map("MainFieldX"));
    char f[PASS_FLAG_LEN], small[20];
    OK(pass_flag_make(f, sizeof f, "MainField", "WallCrack", 9) && !strcmp(f, "MainField_WallCrack_9"));
    OK(!pass_flag_make(f, sizeof f, "MainField", "WallCrack", 0) && !pass_flag_make(f, sizeof f, NULL, "WallCrack", 9));
    OK(!pass_flag_make(small, sizeof small, "MainField", "WallCrack", 4000000000u));
    PassEyes e = {.n = 0};
    OK(pass_eye_add(&e, "a") && !pass_eye_add(&e, "a") && pass_eye_add(&e, "b") && e.n == 2);
    for (int i = 0; i < 100; i++) snprintf(f, sizeof f, "eye%d", i), pass_eye_add(&e, f);
    OK(e.n == PASS_EYES);
    PassWire w = {"MainField_TwnObj_GanonGrudgeSolid_Eyeball_A_01_1759489455"};
    OK(pass_wire_ok(&w, sizeof w) && !pass_wire_ok(&w, sizeof w - 1));
    snprintf(w.flag, sizeof w.flag, "MainField_WallCrack_9");
    OK(!pass_wire_ok(&w, sizeof w));  // (a wall goes by the journal, which knows who may tell it)
    memset(w.flag, 'M', sizeof w.flag);
    OK(!pass_wire_ok(&w, sizeof w));
    printf("passage: ok\n");
    return 0;
}
