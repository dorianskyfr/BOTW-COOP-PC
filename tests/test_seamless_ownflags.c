// Progress that is a player's own, and hearts with "Shared progression" (runtime/coop_ownflags.h).
#include "coop_ownflags.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))

// Up to 8 players who level their hearts and each get every beast's container, in any order.
typedef struct { int life, beast; } P;
static unsigned rnd = 1;
static unsigned next(void) { return rnd = rnd * 1103515245u + 12345u, rnd >> 16; }
static void level(P *p, int n, int who, bool old) {
    for (int i = 0; i < n; i++)
        if (i != who) p[i].life = own_hearts(p[who].life, old ? -1 : p[who].beast, p[i].life, p[i].beast);
}
static int play(int n, bool old) {
    P p[8];
    int bought = 0, left = 4 * n;
    for (int i = 0; i < n; i++) p[i] = (P){12, 0};
    while (left) {
        int w = next() % n;
        if (next() % 3 == 0 && bought < 4) p[w].life += 4, bought++, level(p, n, w, old);  // a heart at a statue
        else if (p[w].beast < 4) p[w].life += 4, p[w].beast++, left--, level(p, n, w, old);
    }
    for (int i = 0; i < n; i++) level(p, n, i, old);
    int off = 0;
    for (int i = 0; i < n; i++) off += p[i].life != 12 + 16 + 4 * bought;
    return off;
}
int main(void) {
    CHECK(own_flag_name("RevivalGreatFairy3") && own_flag_name("RevivalGreatFairy1") && own_flag_name("100enemy_Finish"));
    CHECK(own_flag_name("100enemy_Active2") && own_flag_name("100enemy_Active3"));
    CHECK(!own_flag_name("RevivalGreatFairy") && !own_flag_name("RevivalGreatFairy33") && !own_flag_name("100enemy_ToDeku"));
    CHECK(!own_flag_name("100enemy_Active") && !own_flag_name("TreasureHunt03_Finish") && !own_flag_name("Clear_RemainsWater"));
    CHECK(own_flag_name("Get_MasterSword_Finish") && !own_flag_name("Get_MasterSword_Activated") && !own_flag_name("Get_MasterSword_Ready"));
    CHECK(own_sword_placed(OWN_SWORD_PLACED) && !own_sword_placed("MainField_Weapon_Sword_071_1") && !own_sword_placed("MainField_Weapon_Sword_070"));
    // gone with nothing in the pouch: back in the pedestal; pulled, or carried, or not known: left alone
    CHECK(own_sword_lost(1, 0, 0) && !own_sword_lost(1, 1, 0) && !own_sword_lost(1, 0, 1) && !own_sword_lost(0, 0, 0));
    CHECK(!own_sword_lost(1, -1, 0) && !own_sword_lost(-1, 0, 0) && !own_sword_lost(1, 0, -1));
    CHECK(own_flag_name("HatenoMini_DevilSeal_Finish") && own_flag_name("HatenoMini_DevilSeal_GiveUtsuwa") && !own_flag_name("HatenoMini_MyHome_Finish"));
    CHECK(own_flag_name("Water_Relic_Step2") && !own_flag_name("Water_Relic_Step4") && !own_flag_name("Water_Relic_Step1_2"));
    CHECK(own_assault(1, 0, 0, 0) == 0);                                    // begun by a partner, or left: again from the dock
    CHECK(own_assault(1, 1, 0, 0) == -1 && own_assault(0, 0, 0, 0) == -1);  // running here; not begun
    CHECK(own_assault(0, 0, 1, 0) == 1 && own_assault(1, 0, 1, 0) == -1);   // won by the others; won here
    CHECK(own_assault(1, 0, 0, 1) == -1 && own_assault(0, 0, 0, 1) == -1);  // Ruta is free
    CHECK(own_assault(-1, 0, 0, 0) == -1 && own_assault(1, -1, 0, 0) == -1);
    CHECK(own_tower_flag("MapTower_01") && own_tower_flag("MapTower_09") && own_tower_flag("MapTower_15"));
    CHECK(!own_tower_flag("MapTower_00") && !own_tower_flag("MapTower_16") && !own_tower_flag("MapTower_07_Demo"));
    CHECK(!own_tower_flag("MapTower_1") && !own_tower_flag("MapTower_DemoFirst"));
    CHECK(own_fairies((int[4]){0, 0, 1, 0}, 0) == 1);  // a partner's fairy, never counted here
    CHECK(own_fairies((int[4]){1, 1, 1, 1}, 3) == 4);
    CHECK(own_fairies((int[4]){1, 0, 0, 0}, 1) == 1 && own_fairies((int[4]){0, 0, 0, 0}, 0) == 0);
    CHECK(own_fairies((int[4]){1, 0, 0, 0}, 2) == 2);   // never lowered
    CHECK(own_fairies((int[4]){1, 1, -1, 1}, 0) == 0);  // not readable: left as it is
    CHECK(own_trial_not_ours(1, 0) && !own_trial_not_ours(1, 1) && !own_trial_not_ours(0, 0));
    CHECK(!own_trial_not_ours(1, -1) && !own_trial_not_ours(-1, 0));
    CHECK(own_hearts(16, 1, 12, 0) == 12 && own_hearts(16, 0, 12, 0) == 16 && own_hearts(16, 0, 16, 1) == 20);
    CHECK(own_hearts(16, -1, 12, 0) == 16);  // an older version: as before
    CHECK(own_hearts(120, 0, 100, 4) == 120 && own_hearts(12, 4, 20, 0) == 20);
    int wrong = 0, before = 0;
    for (int n = 2; n <= 8; n++)
        for (int k = 0; k < 200; k++) wrong += play(n, false), before += play(n, true);
    CHECK(!wrong);
    CHECK(before);  // (the old rule does add the containers up)
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
