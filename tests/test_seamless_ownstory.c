// Free co-op: what a partner's shared flag may change here (runtime/coop_ownstory.h).
#include "coop_ownstory.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    OK(!ownstory_on());  // (off unless the host's rule says so)
    OK(!ownstory_theirs("MainField_Enemy_Bokoblin_Junior_3277044986"));
    static const char *const theirs[] = {"MainField_TBox_Field_Stone_950861039", "CDungeon_TBox_Dungeon_Stone_1", "Clear_Dungeon041",
                                         "MapTower_07", "Clear_RemainsWater", "Find_4Relics_1stClear", "IsGet_Obj_Magnetglove",
                                         "MainField_Weapon_Sword_043_4128862195", "MainFieldDungeon_TBox_Dungeon_Stone_2", ""};
    for (size_t i = 0; i < sizeof theirs / sizeof *theirs; i++) OK(ownstory_theirs(theirs[i]));
    printf("ownstory: ok\n");
    return 0;
}
