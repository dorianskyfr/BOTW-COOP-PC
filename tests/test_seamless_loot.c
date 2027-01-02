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
    // rupees: an enemy's like its other loot, each worth what it is worth; a loose one with its place, known again near it only
    SlRec g0 = rec(20, 1, "PutRupee_Red", 0, 1, 2);
    CHECK(sl_rupee("PutRupee_Red") == 20 && sl_rupee("PutRupee") == 1 && !sl_rupee("PutRupee_Pink") && sl_ok(&g0));
    CHECK(sl_mine(&A, &g0) && sl_take(&B, &g0, 2, false) == 1 && !sl_take(&B, &g0, 2, false) && !sl_take(&A, &g0, 1, false));
    SlRec two = g0; two.count = 2; CHECK(!sl_ok(&two));
    float spot[3] = {-1234.4f, 250.2f, 3456.7f}, near[3] = {-1230, 251, 3459}, far[3] = {-1200, 250, 3456};
    SlRec loose = rec(0x99887766, 1, "PutRupee_Blue", 0, 1, 2);
    sl_place(&loose, spot, 0xabcd1234);
    CHECK(sl_ok(&loose) && sl_twin(&loose, "PutRupee_Blue", near, 0xabcd1234) && !sl_twin(&loose, "PutRupee_Blue", far, 0xabcd1234));
    CHECK(!sl_twin(&loose, "PutRupee_Red", near, 0xabcd1234) && !sl_twin(&loose, "PutRupee_Blue", near, 0xabcd1235) && !sl_twin(&g0, "PutRupee_Red", near, 0));
    // loose rupees, three games (0, 1, 2) that each made the same one
    static SlPaid P0[SL_PAID], P1[SL_PAID], P2[SL_PAID];
    const uint64_t S = 1000000000ull, T0 = 1000 * S;
    const char *bl = "PutRupee_Blue";
    uint32_t ar = 0xabcd1234;
    loose.ord = (uint8_t)sl_paid_ord(P0, bl, spot, ar, T0);
    CHECK(loose.ord == 0);
    sl_paid_put(P0, bl, spot, ar, 0, 0, true, 0, 0, T0), sl_paid_put(P1, bl, near, ar, 1, 0, true, 0, 0, T0);  // 0 and 1 took theirs at once
    SlRec l0 = loose, l1 = loose;
    l1.foe++, sl_place(&l1, near, ar);
    CHECK(sl_paid_same(P1, &l0, 0, T0 + S) && sl_paid_same(P0, &l1, 1, T0 + S));      // neither is paid twice
    CHECK(!sl_paid_same(P2, &l0, 0, T0 + S));                                         // 2 is paid once ...
    sl_paid_put(P2, bl, spot, ar, 0, 0, false, 500, 0, T0 + S);
    CHECK(sl_paid_same(P2, &l1, 1, T0 + 2 * S) && !sl_paid_same(P2, &l1, 1, T0 + 2 * S));
    CHECK(!sl_paid_copy(P2, bl, near, ar, 501, T0 + 60 * S) && !sl_paid_copy(P2, "PutRupee_Red", near, ar, 400, T0 + 60 * S));
    CHECK(sl_paid_copy(P2, bl, near, ar, 400, T0 + 60 * S) && !sl_paid_copy(P2, bl, near, ar, 401, T0 + 60 * S));  // ... and its own copy, seen later, goes
    // two equal rupees of one pot, one each: the second taker had been paid for the first: both count
    memset(P0, 0, sizeof P0), memset(P1, 0, sizeof P1), memset(P2, 0, sizeof P2);
    sl_paid_put(P0, bl, spot, ar, 0, 0, true, 0, 0, T0), sl_paid_put(P1, bl, spot, ar, 0, 0, true, 9, 0, T0 + S);
    sl_paid_put(P2, bl, spot, ar, 0, 0, false, 9, 0, T0 + S);
    l1.ord = (uint8_t)sl_paid_ord(P1, bl, near, ar, T0 + 3 * S);
    CHECK(l1.ord == 1 && !sl_paid_same(P0, &l1, 1, T0 + 4 * S) && !sl_paid_same(P2, &l1, 1, T0 + 4 * S));
    CHECK(!sl_paid_same(P2, &l0, 0, T0 + 5 * S));  // the same player takes another one there: paid
    // the line was down while both took the same two, 20 s apart here and 5 s there: each of his is one of ours, however late
    memset(P1, 0, sizeof P1);
    sl_paid_put(P1, bl, near, ar, 1, 0, true, 0, 1, T0), sl_paid_put(P1, bl, near, ar, 1, 0, true, 0, 1, T0 + 20 * S);
    SlRec l2 = l0;
    l2.foe += 9, l2.ord = 1;
    CHECK(sl_paid_same(P1, &l0, 0, T0 + 900 * S) && sl_paid_same(P1, &l2, 0, T0 + 900 * S) && !sl_paid_same(P1, &l2, 0, T0 + 900 * S));
    // one taken and told before the cut is not his of after it; one taken as the line went is
    memset(P1, 0, sizeof P1), sl_paid_put(P1, bl, near, ar, 1, 0, true, 0, 0, T0);
    sl_paid_cut(P1, 1, T0 + 50 * S, 0);
    CHECK(!sl_paid_same(P1, &l0, 0, T0 + 100 * S));
    sl_paid_cut(P1, 1, T0 - S, 0);
    CHECK(sl_paid_same(P1, &l0, 0, T0 + 100 * S));
    P1[0].by = 2, sl_paid_cut(P1, 0, 0, 1);  // (back for good)
    CHECK(!sl_paid_same(P1, &l0, 0, T0 + 200 * S));
    // our wallet beside a green rupee: +1 may be it; a sale, a purchase, a partner's share are not
    CHECK(sl_purse_fold(1, 0, 1) == 0 && sl_purse_fold(200, 0, 1) == 200 && sl_purse_fold(-30, 0, 1) == -30);
    CHECK(sl_purse_fold(20, 20, 25) == 20 && sl_purse_fold(25, 20, 25) == 20 && sl_purse_fold(5, 0, 0) == 5);
    loose.ord = 0;
    char ln[400]; SlRec back;
    CHECK(sl_line(&loose, ln, sizeof ln) > 0 && sl_parse(ln, &back) == false);  // (no state yet: not a line of the register)
    CHECK(sl_mine(&A, &loose) && sl_line(&A.r[A.n - 1], ln, sizeof ln) > 0 && sl_parse(ln, &back) && back.mod == loose.mod && back.modval == loose.modval);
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
    // the loose rupees of a cut go with the save: the partner's of the same place is not paid again after a restart
    memset(A.paid, 0, sizeof A.paid), sl_paid_put(A.paid, bl, spot, ar, 0, 0, true, 0, 2, T0);
    at = sl_write(&A, 77, t, SL_TEXT);
    memset(&C, 0, sizeof C), C.unsure = true;
    CHECK(sl_read(&C, t, 77) > 0 && sl_paid_same(C.paid, &l1, 1, T0 + 5000 * S) && !sl_paid_same(C.paid, &l1, 1, T0 + 5000 * S));
    memset(&C, 0, sizeof C);
    CHECK(sl_read(&C, t, 78) == 0 && !C.paid[0].ns);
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
    CHECK(sl_of(t) == 0);
    // which register goes with a save: its own; the one kept ahead of it when the game stopped in between; else what is known
    CHECK(sl_which(79, 0, 79, false) == 0 && sl_which(79, SL_AHEAD, 79, true) == 0);
    CHECK(sl_which(77, SL_AHEAD, 79, true) == 1 && sl_which(0, SL_AHEAD, 79, true) == 1);
    CHECK(sl_which(77, SL_AHEAD, 79, false) == -1 && sl_which(77, 0, 79, true) == -1 && sl_which(77, SL_AHEAD, 0, true) == -1);
    {   // the register ahead gives back what we are owed, once
        static SlBook D, E;
        SlRec owed = rec(77, 1, "Weapon_Sword_044", SL_OURS, 1, 0);
        owed.state = SL_PENDING;
        sl_put(&D, &owed);
        sl_write(&D, SL_AHEAD, t, SL_TEXT);
        CHECK(sl_of(t) == SL_AHEAD && sl_read(&E, t, SL_AHEAD) > 0 && E.n == 1 && E.r[0].state == SL_PENDING);
        CHECK(sl_read(&E, t, SL_AHEAD) > 0 && E.n == 1);
    }
    {   // ... and only for the save it was written for
        static SlBook D, E;
        SlRec owed = rec(77, 1, "Weapon_Sword_044", SL_OURS, 1, 0);
        owed.state = SL_PENDING;
        sl_put(&D, &owed);
        SlThen a = {.play = "play", .uid = "me", .mode = 1, .begun = 5000, .was = {4000, 4500, 0, 4990}};
        size_t len = sl_write_ahead(&D, &a, t, SL_TEXT);
        CHECK(len == strlen(t) && sl_of(t) == SL_AHEAD && sl_read(&E, t, SL_AHEAD) > 0 && E.n == 1 && E.r[0].state == SL_PENDING);
#define AT(...) (const int64_t[SL_SLOTS]){__VA_ARGS__}
#define NO(slot, ...) (sl_ahead_refused(t, "play", "me", 1, slot, AT(__VA_ARGS__)) != NULL)
        CHECK(!NO(0, 5003, 4500, 0, 4990) && !NO(2, 4000, 4500, 5003, 4990));      // the game stopped while it was written, in a slot or a new one
        CHECK(!NO(1, 4000, 5000, 0, 4990) && !NO(1, 4000, 4999, 0, 4990));         // at once; a disk that rounds
        CHECK(!NO(0, 5003, 4500, 0, 90000));                                       // another slot saved long after
        CHECK(NO(0, 4000, 4500, 0, 4990) && NO(3, 4000, 4500, 0, 4990));           // it was never written: the older ones, even the one of just before
        CHECK(NO(0, 5003, 4500, 0, 4990) == NO(0, 5015, 4500, 0, 4990) && NO(0, 5016, 4500, 0, 4990) && NO(0, 90000, 4500, 0, 4990));  // played since
        CHECK(NO(3, 5003, 4500, 0, 4990) && NO(1, 5003, 4500, 0, 4990));           // another slot than the one written
        CHECK(NO(0, 4200, 4500, 0, 4990) && NO(2, 4000, 4500, 0, 4990));           // an old one put back; none
        CHECK(NO(0, 5003, 5004, 0, 4990) && NO(-1, 5003) && NO(SL_SLOTS, 5003));   // two of them: not known which
        CHECK(sl_ahead_refused(t, "other", "me", 1, 0, AT(5003)) && sl_ahead_refused(t, "play", "you", 1, 0, AT(5003)) &&
              sl_ahead_refused(t, "play", "me", 0, 0, AT(5003)));
        CHECK(sl_which(77, sl_of(t), 79, false) == -1);
        sl_write(&D, SL_AHEAD, t, SL_TEXT);
        CHECK(NO(0, 5003));                                                        // (of a version that did not say)
    }
    // a loose rupee: only noted (we came later), it is told on as it is; the twin of one that paid, as a twin, also from the file
    {
        const float spot[3] = {120, 5, -40};
        SlRec lr = {.foe = 777, .life = 1, .count = 1, .who = {1, 2, 3}, .name = "PutRupee_Blue"};
        sl_place(&lr, spot, 0x1234);
        memset(&A, 0, sizeof A), A.unsure = true;
        CHECK(sl_take(&A, &lr, 1, true) == 2); sl_twin_mark(&A, &lr, false);
        CHECK(!sl_twin_marked(&A.r[0]) && sl_take(&A, &lr, 1, true) == 0);
        sl_twin_mark(&A, &lr, true);
        CHECK(sl_twin_marked(&A.r[0]));
        sl_write(&A, 6, t, SL_TEXT);
        memset(&B, 0, sizeof B);
        CHECK(sl_read(&B, t, 6) > 0 && sl_twin_marked(&B.r[0]));
        memset(&A, 0, sizeof A);
        CHECK(sl_take(&A, &lr, 1, false) == 1); sl_twin_mark(&A, &lr, true);
        CHECK(!sl_twin_marked(&A.r[0]));  // (still owed to us: it pays)
    }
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
