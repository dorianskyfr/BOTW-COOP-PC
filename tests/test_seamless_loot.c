// LOOTSHARE: what one player takes from an enemy goes once to each (runtime/coop/seamless_loot.h).
#include "../runtime/coop/seamless_loot.h"
#include <stdlib.h>
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
static SlRec rec(uint32_t foe, int life, const char *name, int ord, uint32_t a, uint32_t b) {
    SlRec r = {.foe = foe, .life = (uint8_t)life, .ord = (uint8_t)ord, .count = 1, .who = {a, b}};
    snprintf(r.name, sizeof r.name, "%s", name);
    return r;
}
static SlBook A, B, C;
int main(void) {
    // two horns and a club, taken by A: B gets each once, however often the records come
    SlRec h0 = rec(7, 1, "Item_Enemy_00", 0, 1, 2), h1 = rec(7, 1, "Item_Enemy_00", 1, 1, 2), w = rec(7, 1, "Weapon_Lsword_032", 0, 1, 2);
    w.value = 700, w.mod = 1, w.modval = 4;
    CHECK(sl_mine(&A, &h0) && sl_mine(&A, &h1) && sl_mine(&A, &w));
    CHECK(sl_take(&B, &h0, 2, false) == 1 && sl_take(&B, &h1, 2, false) == 1 && sl_take(&B, &w, 2, false) == 1);
    CHECK(!sl_take(&B, &h0, 2, false) && !sl_take(&B, &h1, 2, false) && !sl_take(&B, &w, 2, false) && B.n == 3);
    CHECK(B.r[2].value == 700 && B.r[2].mod == 1 && B.r[2].modval == 4);
    // both took it at the same moment: neither gets a second one
    SlRec x = rec(9, 1, "Item_Enemy_01", 0, 1, 2);
    CHECK(sl_mine(&A, &x) && sl_mine(&B, &x) && !sl_take(&A, &x, 1, false) && !sl_take(&B, &x, 2, false));
    // the record came first, then our own was taken: the copy on its way is that one
    SlRec y = rec(10, 1, "Item_Enemy_01", 0, 1, 2);
    CHECK(sl_take(&B, &y, 2, false) == 1 && !sl_mine(&B, &y) && B.r[B.n - 1].state == SL_HAVE);
    // somebody who was not in this game yet only learns of it
    CHECK(sl_take(&C, &h0, 3, false) == 2 && C.r[0].state == SL_KNOWN && !sl_take(&C, &h0, 3, false));
    // the enemy's lives: a new one after its loot was taken, the same one when only its weapon was
    CHECK(sl_life(&A, 7) == 2 && sl_life(&C, 7) == 2 && sl_life(&A, 11) == 1);
    SlRec k = rec(11, 1, "Weapon_Spear_004", 0, 1, 2);
    k.alive = 1;
    CHECK(sl_mine(&A, &k) && sl_life(&A, 11) == 1);
    SlRec n0 = rec(7, 2, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&B, &n0, 2, false) == 1);
    // it is killed after all: its next life is a new one, in the game that only hears of it too
    CHECK(sl_take(&B, &k, 2, false) == 1 && sl_life(&B, 11) == 1);
    CHECK(sl_died(&A, 11, 1) && !sl_died(&A, 11, 1) && sl_life(&A, 11) == 2);
    CHECK(!sl_take(&B, &A.r[sl_find(&A, 11, 1, "Weapon_Spear_004", 0)], 2, true) && sl_life(&B, 11) == 2);
    // the register beside a save, and back: what that save lacks is given again, what it has is not
    char *t = malloc(SL_TEXT);
    uint32_t both[SL_WHO] = {1, 2};
    sl_met(&A, 1, both), sl_met(&A, 2, both);
    size_t at = sl_write(&A, 77, t, SL_TEXT);
    memset(&C, 0, sizeof C), C.unsure = true;
    SlRec late = rec(12, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &late, 1, false) == 1 && sl_take(&C, &h0, 1, false) == 1);  // (a partner's records came before the file was read)
    CHECK(sl_read(&C, t, 77) > A.n && C.n == A.n + 1 && !C.unsure && C.team[0] == 1 && C.team[1] == 2);
    CHECK(C.r[0].state == SL_PENDING && C.r[1].state == SL_HAVE && !sl_take(&C, &w, 1, true));
    int wi = sl_find(&C, 7, 1, "Weapon_Lsword_032", 0);
    CHECK(wi >= 0 && C.r[wi].value == 700 && C.r[wi].modval == 4 && C.r[wi].who[1] == 2);
    SlRec m0 = rec(13, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &m0, 1, true) == 1);  // (what this save lacks, told again: given)
    // beside another save (saved alone since, or none at all): nobody knows what the bag has. Older records are noted, new ones given
    memset(&C, 0, sizeof C), C.unsure = true;
    CHECK(sl_take(&A, &late, 1, false) == 1);
    at = sl_write(&A, 77, t, SL_TEXT);
    CHECK(sl_read(&C, t, 78) == 0 && C.unsure && C.r[sl_find(&C, 12, 1, "Item_Enemy_00", 0)].state == SL_KNOWN);
    CHECK(sl_take(&C, &m0, 1, true) == 2 && !sl_take(&C, &m0, 1, true));
    SlRec m1 = rec(14, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &m1, 1, false) == 1);
    at = sl_write(&C, 79, t, SL_TEXT);
    memset(&B, 0, sizeof B);
    B.unsure = true;
    CHECK(sl_read(&B, t, 79) > 0 && B.unsure);  // (saved before anybody could tell: as unsure as it was)
    C.unsure = false;
    CHECK(sl_take(&C, &(SlRec){.foe = 15, .life = 1, .count = 1, .who = {1}, .name = "Item_Enemy_00"}, 1, true) == 1);
    CHECK(sl_sum(0, (const unsigned char *)"ab", 2) != sl_sum(0, (const unsigned char *)"ac", 2) &&
          sl_sum(sl_sum(0, (const unsigned char *)"a", 1), (const unsigned char *)"b", 1) == sl_sum(0, (const unsigned char *)"ab", 2));
    t[at / 2] = 0;
    CHECK(sl_read(&C, t, 79) == -1);  // a file cut short is not a register
    // more than eight friends: one who is not here gives his place, never one who plays
    memset(&C, 0, sizeof C);
    for (uint32_t p = 1; p <= SL_WHO; p++) sl_met(&C, p, both);
    sl_met(&C, 50, (uint32_t[SL_WHO]){1, 2, 50});
    CHECK(C.team[0] == 1 && C.team[1] == 2 && C.team[2] == 50 && C.team[7] == 8);
    // refused: not an item of the bag, no enemy, absurd numbers
    SlRec z = rec(1, 1, "Item_Enemy_00", 0, 1, 2);
    z.count = 500; CHECK(!sl_take(&B, &z, 2, false));
    z = rec(1, 1, "../evil", 0, 1, 2); CHECK(!sl_take(&B, &z, 2, false));
    z = rec(0, 1, "Item_Enemy_00", 0, 1, 2); CHECK(!sl_take(&B, &z, 2, false));
    z = rec(1, 1, "Item_Enemy_00", 0, 1, 2); z.mod = 1; CHECK(!sl_take(&B, &z, 2, false));
    // full: the oldest goes, never one still owed; and two full registers that tell each other all give nothing twice
    memset(&C, 0, sizeof C), memset(&A, 0, sizeof A);
    SlRec owed = rec(99, 1, "Item_Enemy_00", 0, 1, 2), a0 = rec(1000, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &owed, 2, false) == 1 && sl_mine(&A, &a0));
    for (int i = 0; i < SL_MAX + 50; i++) { SlRec q = rec(1000u + (uint32_t)i, 1, "Item_Enemy_00", 0, 1, 2); CHECK(sl_mine(&C, &q)); }
    CHECK(C.n == SL_MAX && C.r[0].foe == 99 && C.r[1].foe == 1000 + 51);
    CHECK(!sl_take(&C, &a0, 2, true) && sl_life(&C, 1000) == 2 && C.n == SL_MAX);
    at = sl_write(&C, 5, t, SL_TEXT);
    memset(&B, 0, sizeof B), B.unsure = true;
    CHECK(at < SL_TEXT && sl_read(&B, t, 5) > 0 && B.n == SL_MAX && !sl_take(&B, &a0, 2, true));
    free(t);
    printf(bad ? "test_seamless_loot: FAILED\n" : "test_seamless_loot: ok\n");
    return bad;
}
