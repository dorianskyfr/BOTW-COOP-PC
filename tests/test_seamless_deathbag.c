// The pouch after a death (runtime/coop_deathbag.h).
#include <stdio.h>
#include "coop_deathbag.h"

static int fails;
#define CHECK(x) do { if (!(x)) printf("FAIL line %d: %s\n", __LINE__, #x), fails++; } while (0)
static BagItem W(const char *n, int value, unsigned mod) {
    BagItem b = {.count = 1, .value = value, .mod = mod};
    strcpy(b.name, n);
    return b;
}
static BagItem S(const char *n, int count) {
    BagItem b = {.type = 7, .count = count, .value = count};
    strcpy(b.name, n);
    return b;
}
int main(void) {
    BagItem add[BAG_MAX], del[BAG_MAX];
    int an, dn;
    {  // a club got since the save comes back once, with its wear; the torch worn since is not doubled
        BagItem want[] = {W("Weapon_Sword_043", 300, 0), W("Weapon_Sword_004", 700, 0)};
        BagItem have[] = {W("Weapon_Sword_043", 800, 0)};
        bag_diff(want, 2, have, 1, add, &an, del, &dn);
        CHECK(an == 1 && dn == 0 && !strcmp(add[0].name, "Weapon_Sword_004") && add[0].value == 700);
    }
    {  // broken since the save: does not return
        BagItem have[] = {W("Weapon_Sword_043", 800, 0)};
        bag_diff(have, 0, have, 1, add, &an, del, &dn);
        CHECK(an == 0 && dn == 1);
    }
    {  // two of the same, one with a bonus
        BagItem want[] = {W("Weapon_Sword_004", 5, 0), W("Weapon_Sword_004", 9, 1)}, have[] = {W("Weapon_Sword_004", 9, 0)};
        bag_diff(want, 2, have, 1, add, &an, del, &dn);
        CHECK(an == 1 && dn == 0 && add[0].mod == 1);
    }
    {  // stacks: the difference only, also when split over several entries
        BagItem want[] = {S("Item_Fruit_A", 3), S("Item_Meat_01", 1), S("Item_Fruit_A", 2)};
        BagItem have[] = {S("Item_Fruit_A", 4), S("Item_Ore_A", 2)};
        bag_diff(want, 3, have, 2, add, &an, del, &dn);
        CHECK(an == 2 && add[0].count == 1 && add[1].count == 1 && dn == 1 && del[0].count == 2);
    }
    {  // orbs: a new one comes back, those paid for hearts the save does not have stay
        BagItem one[] = {S("Obj_DungeonClearSeal", 1)}, four[] = {S("Obj_DungeonClearSeal", 4)};
        bag_diff(one, 1, four, 1, add, &an, del, &dn);
        CHECK(an == 0 && dn == 0);
        bag_diff(four, 1, one, 1, add, &an, del, &dn);
        CHECK(an == 1 && add[0].count == 3 && dn == 0);
    }
    {  // nothing changed: nothing done
        BagItem b[] = {W("Weapon_Shield_004", 3, 0), S("Item_Fruit_A", 4)};
        bag_diff(b, 2, b, 2, add, &an, del, &dn);
        CHECK(an == 0 && dn == 0);
    }
    {  // Eventide: the pouch we died with was the challenge's, the save has all our things. None of them is taken
        BagItem trial[] = {S("Obj_DRStone_Get", 1)};
        BagItem save[] = {W("Weapon_Sword_043", 1, 0), W("Weapon_Bow_014", 1, 0), W("Armor_106_Head", 1, 0), S("NormalArrow", 30),
                          S("Item_Fruit_A", 28), S("BombArrow_A", 35), S("Obj_DRStone_Get", 1)};
        bag_diff(trial, 1, save, 7, add, &an, del, &dn);
        CHECK(dn == 6 && bag_doubtful(trial, 1, save, 7));
        bag_diff(save, 4, save, 7, add, &an, del, &dn);  // (three kinds eaten and shot since the save: as before)
        CHECK(dn == 3 && !bag_doubtful(save, 4, save, 7));
        BagItem used[] = {W("Weapon_Sword_043", 1, 0), S("NormalArrow", 3), S("Item_Fruit_A", 2), S("BombArrow_A", 1),
                          S("Item_Ore_A", 1), S("Item_Meat_01", 1)};
        BagItem full[] = {W("Weapon_Sword_043", 1, 0), S("NormalArrow", 30), S("Item_Fruit_A", 28), S("BombArrow_A", 35),
                          S("Item_Ore_A", 9), S("Item_Meat_01", 9)};
        CHECK(!bag_doubtful(used, 6, full, 6));  // (a bit of nearly everything used: that is a fight, not a challenge)
        BagKind had[] = {{"Weapon_Sword_043"}, {"Weapon_Bow_014"}, {"Armor_106_Head"}, {"NormalArrow"}}, set[] = {{"NormalArrow"}, {"Weapon_Sword_052"}};
        CHECK(bag_put_aside(had, 4, set, 0) && bag_put_aside(had, 4, set, 2));
        CHECK(!bag_put_aside(had, 4, had, 3) && !bag_put_aside(had, 4, had, 2) && !bag_put_aside(had, 0, set, 0));
        CHECK(!bag_taken_kind("Obj_KorokNuts") && !bag_taken_kind("PlayerStole2") && bag_taken_kind("Item_Fruit_A"));
    }
    {  // orbs: a shrine since the save (4 -> 5), four paid for a heart, then a death. The save has 4 and not the heart
        BagPaid p[BAG_PAID_MAX];
        BagPaidSeen s = {.count = -1};
        int n = 0;
        const uint64_t S1 = 1000000000ull;
        bag_paid_note(p, &n, &s, 4, 8, 4, true, S1), bag_paid_note(p, &n, &s, 5, 8, 4, true, S1);
        bag_paid_note(p, &n, &s, 1, 9, 4, true, S1);
        CHECK(n == 1 && bag_paid_back(p, &n, 8) == 4 && n == 0);  // 1 + 4 = 5: the save's 4 and the new one
        bag_paid_note(p, &n, &s, 8, 9, 4, true, S1), bag_paid_note(p, &n, &s, 4, 10, 4, true, S1);
        bag_paid_note(p, &n, &s, 0, 11, 4, true, S1);
        CHECK(bag_paid_back(p, &n, 10) == 4 && n == 1);  // (saved between the two)
        CHECK(bag_paid_back(p, &n, 10) == 0);
        n = 0, s = (BagPaidSeen){.count = 4, .level = 9};
        bag_paid_note(p, &n, &s, 0, 9, 4, true, S1);  // (the orbs go first, the heart comes a moment later)
        CHECK(n == 0);
        bag_paid_note(p, &n, &s, 0, 10, 4, true, 5 * S1);
        CHECK(n == 1 && p[0].amount == 4 && p[0].level == 10 && s.drop == 0);
        bag_paid_note(p, &n, &s, 0, 9, 4, true, 6 * S1);  // (sold back, saved, then a death)
        CHECK(n == 1 && bag_paid_back(p, &n, 9) == 0);
        n = 0, s = (BagPaidSeen){.count = 4, .level = 9};
        bag_paid_note(p, &n, &s, 0, 9, 4, true, S1), bag_paid_note(p, &n, &s, 0, 10, 4, true, 70 * S1);
        CHECK(n == 0);  // (gone for something else)
        s = (BagPaidSeen){.count = 9, .level = 9};  // (one pouch for all: a partner paid too)
        bag_paid_note(p, &n, &s, 5, 9, 4, false, S1), bag_paid_note(p, &n, &s, 0, 10, 4, false, 2 * S1);
        CHECK(n == 1 && p[0].amount == 4);
        n = 0, s = (BagPaidSeen){.count = 0};
        for (int i = 0; i < BAG_PAID_MAX + 3; i++) {
            bag_paid_note(p, &n, &s, 1, i, 0, true, S1), bag_paid_note(p, &n, &s, 0, i + 1, 0, true, S1);
        }
        CHECK(n == BAG_PAID_MAX && p[n - 1].level == BAG_PAID_MAX + 3);
    }
    CHECK(bag_refund(false, false, false, true) == BAG_REFUND_OWN && bag_refund(false, false, true, false) == BAG_REFUND_OWN);
    CHECK(bag_refund(false, false, true, true) == BAG_REFUND_NONE && bag_refund(true, true, true, true) == BAG_REFUND_NONE);
    CHECK(bag_refund(true, true, false, true) == BAG_REFUND_SHARED && bag_refund(true, false, false, false) == BAG_REFUND_NONE);
    puts(fails ? "deathbag FAILED" : "deathbag ok");
    return fails != 0;
}
