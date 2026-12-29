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
int main(void) {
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
