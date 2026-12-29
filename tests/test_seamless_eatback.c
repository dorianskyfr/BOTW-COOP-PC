// Meals eaten since the save come back after a death, given ones do not (runtime/coop_eatback.h).
#include <stdio.h>
#include "coop_eatback.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
static BagItem it(const char *n, int c) { BagItem b = {.count = c}; strncpy(b.name, n, sizeof b.name - 1); return b; }
int main(void) {
    BagItem ate[BAG_MAX];
    int an = 0;
    BagItem a[] = {it("Item_Roast_06", 5), it("dish:0000abcd", 1), it("dish:0000abcd", 1), it("Item_Enemy_00", 4), it("Weapon_Sword_001", 1)};
    BagItem b[] = {it("Item_Roast_06", 3), it("dish:0000abcd", 1), it("Item_Enemy_00", 1)};
    bag_ate_note(ate, &an, a, 5, b, 3, 0);  // (all of it went without a meal: given, sold or thrown)
    CHECK(an == 0);
    bag_ate_note(ate, &an, a, 5, b, 3, 3);
    CHECK(an == 2);
    CHECK(bag_total(ate, an, "Item_Roast_06") == 2 && bag_total(ate, an, "dish:0000abcd") == 1);
    CHECK(bag_ate_keep(ate, an, "Item_Roast_06", 3) == 2);  // (2 eaten, 1 given: one is taken)
    CHECK(bag_ate_keep(ate, an, "Item_Roast_06", 3) == 0);  // (once)
    CHECK(bag_ate_keep(ate, an, "dish:0000abcd", 1) == 1);
    CHECK(bag_ate_keep(ate, an, "Item_Enemy_00", 3) == 0);
    an = 0;
    bag_ate_note(ate, &an, a, 5, b, 3, 1);  // (one meal and several things gone: one only is believed)
    CHECK(an == 1 && ate[0].count == 1);
    CHECK(bag_gone_since(a, 5, b, 3, "dish:0000abcd") == 1);
    CHECK(bag_gone_since(a, 5, b, 3, "Item_Enemy_00") == 0);
    CHECK(bag_gone_since(b, 3, a, 5, "Item_Roast_06") == 0);
    printf("test_seamless_eatback: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
