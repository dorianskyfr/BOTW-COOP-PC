// The numbers of the shared pouch's changes (runtime/coop/seamless_baglog.h, BAGLOG). With players and lost connections
// around seamless_baglog.inc itself: tests/test_seamless_onepouch.c.
#include "coop/seamless_baglog.h"
#include <stdio.h>
#include <stdlib.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))
static struct BlLog l;
static struct BlPeers s;
static CoopSharedInv item(int kind, const char *n, int d) {
    CoopSharedInv e = {.kind = (uint8_t)kind, .delta = d};
    snprintf(e.name, sizeof e.name, "%s", n);
    return e;
}
static void alone(int kind, const char *n, int d) {
    CoopSharedInv e = item(kind, n, d);
    bl_add(&l, COOP_EV_SHAREDINV, &e, sizeof e), bl_fold(&l);
}
static int32_t kept(uint32_t n) { CoopSharedInv e; memcpy(&e, bl_at(&l, n)->data, sizeof e); return e.delta; }
// the same chest from several players, in every order: one is left, the same one for everybody
static void same_chest(void) {
    static const int order[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
    static struct BlTooks k;
    CoopBagTaken t = {.key = bl_key("MainField_TBox_Field_Stone_1"), .count = 1, .gen = 1, .name = "Item_Ore_A"}, back;
    CHECK(sizeof t <= BL_DATA && bl_key("hearts 16") != bl_key("hearts 20") && bl_key(""));
    for (int o = 0; o < 6; o++) {
        memset(&k, 0, sizeof k);
        int left = 0;
        uint64_t gone = 0;
        for (int i = 0; i < 3; i++) {
            CoopBagTaken mine = t;
            mine.name[20] = (char)(order[o][i] + 1);  // (behind the name: its bonus)
            left += 1;
            if (bl_took(&k, 10 + order[o][i], 0, &mine, 5, &back)) left += back.count, gone |= 1u << back.name[20];
            CHECK(!bl_took(&k, 10 + order[o][i], 0, &mine, 6, &back));  // (told again: nothing)
        }
        CHECK(left == 1 && gone == (1u << 2 | 1u << 3));  // the lowest tag's stays
    }
    memset(&k, 0, sizeof k);
    CHECK(!bl_took(&k, 1, 0, &t, 5, &back));
    CoopBagTaken u = t;
    u.key++; CHECK(!bl_took(&k, 2, 0, &u, 5, &back));                              // another chest, the same content
    u = t, u.name[5] = 0; CHECK(!bl_took(&k, 2, 0, &u, 5, &back));                 // the same place, another thing
    CHECK(!bl_took(&k, 3, 1, &t, 5, &back));                                       // from before we met: not theirs to know
    CHECK(bl_gen(&k, 9, &t, 6) == 1 && bl_gen(&k, 1, &t, 6) == 2 && bl_gen(&k, 9, &t, 5 + BL_TOOK_NS) == 2);  // grown again
    u = t, u.count = 3; CHECK(bl_took(&k, 4, 0, &u, 5, &back) && back.count == -1);  // what both had
    memset(&k, 0, sizeof k);
    u = t, u.count = -4; CHECK(!bl_took(&k, 1, 0, &u, 5, &back) && bl_took(&k, 2, 0, &u, 5, &back) && back.count == 4);  // a price
    for (int i = 0; i < 3 * BL_TOOK_N; i++) { u.key = 1000 + (uint32_t)i; CHECK(!bl_took(&k, 1 + i % 2, 0, &u, 5, &back)); }
    u.key = 1000 + 3 * BL_TOOK_N - 1; CHECK(bl_took(&k, 7, 0, &u, 5, &back));
    u.key = 1000; CHECK(!bl_took(&k, 7, 0, &u, 5, &back));  // forgotten: one too many

    CoopBagLog m = {.tag = 5, .a = 9, .what = BL_ITEM, .type = BL_TAKEN, .len = sizeof t}, got;
#define OK(change) (u = t, change, memcpy(m.data, &u, sizeof u), bl_msg_ok(&m, BL_HEAD + m.len, &got))
    CHECK(OK((void)0) && !OK(u.key = 0) && !OK(u.gen = 0) && !OK(u.pad = 1) && !OK(u.count = 0) && !OK(u.count = 1000) && !OK(u.count = -1000));
    CHECK(!OK(memset(u.name, 65, sizeof u.name)));
}
int main(void) {
    same_chest();
    // alone: one line for each thing, a weapon and a purchase keep their own
    for (int i = 0; i < 300; i++) alone(COOP_SINV_ITEM, "Item_Fruit_A", 1), alone(COOP_SINV_ITEM, "Item_Ore_A", -1), alone(COOP_SINV_RUPEE_DELTA, "", 3);
    CHECK(l.last == 3 && kept(1) == 300 && kept(2) == -300 && kept(3) == 900);
    alone(COOP_SINV_RUPEE_DELTA, "", 200);  // (an event says 999 at most)
    CHECK(l.last == 4 && kept(3) == 900 && kept(4) == 200);
    alone(COOP_SINV_ITEM, "Weapon_Sword_001", 1), alone(COOP_SINV_ITEM, "Weapon_Sword_001", 1), alone(COOP_SINV_PROG, "", 16), alone(COOP_SINV_PROG, "", 20);
    CHECK(l.last == 8);
    l.told = l.last;  // somebody has heard these: they stay as they are
    alone(COOP_SINV_ITEM, "Item_Fruit_A", -7), alone(COOP_SINV_ITEM, "Item_Fruit_A", 7);
    CHECK(l.last == 9 && kept(1) == 300 && kept(9) == 0);
    CoopBagLog m = {.tag = 5, .a = 9, .what = BL_ITEM, .type = COOP_EV_SHAREDINV, .len = sizeof(CoopSharedInv)}, got;
    memcpy(m.data, bl_at(&l, 9)->data, sizeof(CoopSharedInv));
    CHECK(bl_msg_ok(&m, BL_HEAD + m.len, &got) && bl_void(&got));
    for (int i = 0; i < 2 * BL_LOG; i++) alone(COOP_SINV_ITEM, "Weapon_Sword_001", 1);
    CHECK(bl_first(&l) == l.last - BL_LOG + 2);
    alone(COOP_SINV_ITEM, "Item_Fruit_B", 1);
    uint32_t first = bl_first(&l), was = l.last;
    alone(COOP_SINV_ITEM, "Item_Fruit_B", 1);  // put with the one before: the place it took for a moment was not in use
    CHECK(l.last == was && bl_first(&l) == first && !strcmp(((CoopSharedInv *)bl_at(&l, first)->data)->name, "Weapon_Sword_001"));

    // what is not a message of ours
    CHECK(!bl_msg_ok(&m, BL_HEAD + m.len - 1, &got) && !bl_msg_ok(&m, 3, &got) && !bl_msg_ok(&m, sizeof m + 1, &got));
    m.data[0] = COOP_SINV_ITEM_FLOOR;
    CHECK(!bl_msg_ok(&m, BL_HEAD + m.len, &got));
    m = (CoopBagLog){.tag = 5, .what = BL_LAST};
    CHECK(bl_msg_ok(&m, BL_HEAD, &got));
    m.what = BL_WANT; CHECK(!bl_msg_ok(&m, BL_HEAD, &got));
    m.a = 1; CHECK(bl_msg_ok(&m, BL_HEAD, &got));
    m.tag = 0; CHECK(!bl_msg_ok(&m, BL_HEAD, &got));
    m.tag = 5, m.what = BL_GONE + 1; CHECK(!bl_msg_ok(&m, BL_HEAD, &got));

    // each number counts once, in any order
    struct BlPeer *p = bl_peer(&s, 77, true, 1);
    CHECK(bl_want(p) == 1 && bl_take(p, 1) && !bl_take(p, 1) && bl_take(p, 5) && p->missing == 3 && bl_want(p) == 2);
    CHECK(bl_take(p, 3) && !bl_take(p, 3) && !bl_upto(p, 7) && p->missing == 4 && bl_forgo(p, 5) == 2 && bl_want(p) == 6);
    CHECK(!bl_take(p, 2) && bl_forgo(p, 12) == 2 && p->top == 11 && !p->missing && bl_want(p) == 12);
    CHECK(bl_upto(p, 11 + BL_LOG + 5) == 5 && p->missing == BL_LOG && bl_want(p) == 17 && !bl_take(p, 16) && bl_take(p, 17));
    p = bl_peer(&s, 79, true, 1);  // told live while an earlier one is missing: after it
    CHECK(!bl_early(p, 1) && bl_take(p, 1) && bl_early(p, 3) && p->missing == 2 && bl_early(p, 4) && bl_want(p) == 2);
    CHECK(bl_take(p, 2) && bl_take(p, 3) && bl_take(p, 4) && !p->missing && !bl_early(p, 5));
    static uint8_t seen[60000];
    p = bl_peer(&s, 78, true, 2);
    uint32_t top = 0;
    for (int i = 0; i < 400000; i++) {
        uint32_t n = 1 + (uint32_t)rand() % (top + 9);
        if (top > 3000 && n < top - 3000) n = top - (uint32_t)rand() % 3000;
        if (n >= sizeof seen) break;
        CHECK(bl_take(p, n) == !seen[n]);
        seen[n] = 1, top = n > top ? n : top;
    }
    for (uint32_t n; p->missing; ) { n = bl_want(p); if (seen[n] || !bl_take(p, n)) { CHECK(0); break; } seen[n] = 1; }
    CHECK(bl_want(p) == top + 1);
    for (uint64_t i = 0; i < BL_PEERS; i++) bl_peer(&s, 100 + i, true, 10 + i);  // the ones heard longest ago make room
    CHECK(!bl_peer(&s, 77, false, 99) && bl_peer(&s, 100, false, 99));
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
