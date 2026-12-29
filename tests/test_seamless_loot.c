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
    CHECK(sl_take(&B, &h0, 2) == 1 && sl_take(&B, &h1, 2) == 1 && sl_take(&B, &w, 2) == 1);
    CHECK(!sl_take(&B, &h0, 2) && !sl_take(&B, &h1, 2) && !sl_take(&B, &w, 2) && B.n == 3);
    CHECK(B.r[2].value == 700 && B.r[2].mod == 1 && B.r[2].modval == 4);
    // both took it at the same moment: neither gets a second one
    SlRec x = rec(9, 1, "Item_Enemy_01", 0, 1, 2);
    CHECK(sl_mine(&A, &x) && sl_mine(&B, &x) && !sl_take(&A, &x, 1) && !sl_take(&B, &x, 2));
    // the record came first, then our own was taken: the copy on its way is that one
    SlRec y = rec(10, 1, "Item_Enemy_01", 0, 1, 2);
    CHECK(sl_take(&B, &y, 2) == 1 && !sl_mine(&B, &y) && B.r[B.n - 1].state == SL_HAVE);
    // somebody who was not in this game yet only learns of it
    CHECK(sl_take(&C, &h0, 3) == 2 && C.r[0].state == SL_KNOWN && !sl_take(&C, &h0, 3));
    // the enemy's lives: a new one after its loot was taken, the same one when only its weapon was
    CHECK(sl_life(&A, 7) == 2 && sl_life(&C, 7) == 2 && sl_life(&A, 11) == 1);
    SlRec k = rec(11, 1, "Weapon_Spear_004", 0, 1, 2);
    k.alive = 1;
    CHECK(sl_mine(&A, &k) && sl_life(&A, 11) == 1);
    SlRec n0 = rec(7, 2, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&B, &n0, 2) == 1);
    // the register beside a save, and back: what that save lacks is given again, what it has is not
    char *t = malloc(SL_MAX * 220);
    int at = 0;
    for (int i = 0; i < A.n; i++) at += sl_line(&A.r[i], t + at, 220);
    sprintf(t + at, "end %d\n", A.n);
    memset(&C, 0, sizeof C);
    SlRec late = rec(12, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &late, 1) == 1 && sl_take(&C, &h0, 1) == 1);  // (a partner's records came before the file was read)
    CHECK(sl_read(&C, t) == A.n && C.n == A.n + 1);
    CHECK(C.r[0].state == SL_PENDING && C.r[1].state == SL_HAVE && !sl_take(&C, &w, 1));
    int wi = sl_find(&C, 7, 1, "Weapon_Lsword_032", 0);
    CHECK(wi >= 0 && C.r[wi].value == 700 && C.r[wi].modval == 4 && C.r[wi].who[1] == 2);
    t[at / 2] = 0;
    CHECK(sl_read(&C, t) == -1);  // a file cut short is not a register
    // refused: not an item of the bag, no enemy, absurd numbers
    SlRec z = rec(1, 1, "Item_Enemy_00", 0, 1, 2);
    z.count = 500; CHECK(!sl_take(&B, &z, 2));
    z = rec(1, 1, "../evil", 0, 1, 2); CHECK(!sl_take(&B, &z, 2));
    z = rec(0, 1, "Item_Enemy_00", 0, 1, 2); CHECK(!sl_take(&B, &z, 2));
    z = rec(1, 1, "Item_Enemy_00", 0, 1, 2); z.mod = 1; CHECK(!sl_take(&B, &z, 2));
    // full: the oldest goes, never one still owed
    memset(&C, 0, sizeof C);
    SlRec owed = rec(99, 1, "Item_Enemy_00", 0, 1, 2);
    CHECK(sl_take(&C, &owed, 2) == 1);
    for (int i = 0; i < SL_MAX + 50; i++) { SlRec q = rec(1000u + i, 1, "Item_Enemy_00", 0, 1, 2); CHECK(sl_mine(&C, &q)); }
    CHECK(C.n == SL_MAX && C.r[0].foe == 99 && C.r[1].foe == 1000 + 51);
    free(t);
    printf(bad ? "test_seamless_loot: FAILED\n" : "test_seamless_loot: ok\n");
    return bad;
}
