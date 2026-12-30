// WORLDSHARE: which flags go in the journal, and a weapon's bonus with its name (runtime/coop/seamless_worldflag.h).
#include "../runtime/coop/seamless_worldflag.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    CHECK(sw_world_flag("MainField_TBox_Field_Enemy_3467431944") && sw_flag_object("MainField_TBox_Field_Enemy_3467431944") == 3467431944u);
    CHECK(sw_world_flag("MainField_Npc_HiddenKorokGround_1234") && sw_korok_flag("MainField_Npc_HiddenKorokGround_1234"));
    CHECK(sw_world_flag("CDungeon_TBox_Dungeon_Stone_55") && !sw_korok_flag("CDungeon_TBox_Dungeon_Stone_55"));
    CHECK(!sw_world_flag("AocField_TBox_Field_Iron_7") && !sw_world_flag("MainField_Weapon_Sword_004_4140478773"));
    CHECK(!sw_world_flag("MainField_Enemy_Bokoblin_1") && !sw_world_flag("Clear_Dungeon038"));
    CHECK(!sw_flag_object("Clear_Dungeon") && !sw_flag_object("MainField_TBox_") && !sw_flag_object("X_99999999999"));
    CHECK(sw_placed_rupee("MainField_PutRupee_2") == 1 && sw_placed_rupee("CDungeon_PutRupee_Blue_50") == 5);
    CHECK(sw_placed_rupee("MainField_PutRupee_Red_4") == 20 && sw_placed_rupee("CDungeon_PutRupee_Purple_33") == 50);
    CHECK(sw_placed_rupee("MainField_PutRupee_Silver_5") == 100 && sw_placed_rupee("CDungeon_PutRupee_Gold_6") == 300);
    CHECK(!sw_placed_rupee("MainField_PutRupee_Red_123x") && !sw_placed_rupee("MainField_PutRupee_Red_"));
    CHECK(!sw_placed_rupee("IsGet_PutRupee_Red") && !sw_placed_rupee("MainField_PutRupee_Fake_8"));
    CHECK(sw_training_reward("Clear_Dungeon099") && sw_training_reward("CompleteTreasure_Dungeon099"));
    CHECK(!sw_training_reward("Open_Dungeon099") && !sw_training_reward("Clear_Dungeon033"));
    CHECK(sw_training_scene("Demo719_0") && !sw_training_scene("Demo026_0"));
    CHECK(sw_training_actor("Enemy_Guardian_Mini_Practice") && !sw_training_actor("Enemy_Guardian_Mini_Middle"));
    char n[64];
    uint32_t k;
    int32_t v;
    sw_name_bonus(n, sizeof n, "Weapon_Sword_004", 0x80000001u, 12);
    CHECK(!strcmp(n, "Weapon_Sword_004.b80000001.12") && sw_name_split(n, &k, &v) && k == 0x80000001u && v == 12 && !strcmp(n, "Weapon_Sword_004"));
    sw_name_bonus(n, sizeof n, "Item_Ore_A", 0, 0);
    CHECK(!strcmp(n, "Item_Ore_A") && !sw_name_split(n, &k, &v) && !k);
    snprintf(n, sizeof n, "Weapon_Sword_004.bzz.1");
    CHECK(!sw_name_split(n, &k, &v) && !strcmp(n, "Weapon_Sword_004"));
    // (SHRINESHARE)
    int d = -1;
    CHECK(sw_shrine_flag("Clear_Dungeon038", &d) == SW_SHRINE_CLEAR && d == 38 && sw_shrine_flag("Open_Dungeon135", &d) == SW_SHRINE_OPEN && d == 135);
    CHECK(sw_shrine_flag("CompleteTreasure_Dungeon000", &d) == SW_SHRINE_CHESTS && d == 0);
    CHECK(!sw_shrine_flag("Clear_Dungeon", &d) && !sw_shrine_flag("Clear_Dungeon38", &d) && !sw_shrine_flag("Clear_Dungeon0381", &d));
    CHECK(!sw_shrine_flag("Dungeon_Clear_1", &d) && !sw_shrine_flag("Clear_RemainsFire", &d) && !sw_shrine_flag("Open_Dungeon999", &d) && !sw_shrine_flag("Enter_Dungeon038", &d));
    CHECK(sw_shrine_entry("Clear_Dungeon038", true, n) == 2 && !strcmp(n, "Clear_Dungeon038"));
    CHECK(!sw_shrine_entry("Clear_Dungeon038", false, n));  // (its orb was not seen: not told, who was away can still earn it)
    CHECK(sw_shrine_entry("CompleteTreasure_Dungeon038", true, n) == 2 && !strcmp(n, "Clear_Dungeon038"));  // (ORBNAME: the orb came with the chests)
    CHECK(sw_shrine_entry("CompleteTreasure_Dungeon038", false, n) == 1 && !strcmp(n, "CompleteTreasure_Dungeon038"));
    CHECK(sw_shrine_entry("Open_Dungeon038", true, n) == 1 && !strcmp(n, "Open_Dungeon038") && !sw_shrine_entry("MapTower_07", true, n));
    printf(bad ? "test_seamless_worldflag: FAILED\n" : "test_seamless_worldflag: ok\n");
    return bad;
}
