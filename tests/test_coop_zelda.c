// Unit tests for the shared Zelda calls (runtime/coop_zelda.h, Sprint 8 ZELDACALL): the decisions only, no game.
//   clang -O1 -Wall -Iruntime tests/test_coop_zelda.c -o test_coop_zelda.exe && ./test_coop_zelda.exe
#include "coop_zelda.h"
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) printf("FAIL %s:%d %s\n", __func__, __LINE__, #c), fails++; } while (0)
#define S 1000000000ull
static const ZcWire first = {ZC_VER, ZC_FIRST_BEAST, {0}}, four = {ZC_VER, ZC_FOUR_BEASTS, {0}};

static void test_announce(void) {
    ZcState s = {0};
    CHECK(!zc_watch(&s, 0, false, false, S));
    CHECK(zc_watch(&s, 0, true, true, 2 * S));    // heard in our own scene
    CHECK(!zc_watch(&s, 0, true, true, 3 * S));   // once
    CHECK(zc_send_due(&s, 0, 3 * S) && !zc_send_due(&s, 0, 4 * S) && zc_send_due(&s, 0, 24 * S));
    CHECK(!zc_send_due(&s, 0, 400 * S) && !zc_send_due(&s, 0, 401 * S));
    CHECK(!zc_receive(&s, &first, sizeof first, 1, 30 * S));  // a partner's copy of the same call
}
static void test_shared_flag_is_not_heard(void) {
    ZcState s = {0};
    zc_watch(&s, 0, false, false, S);
    CHECK(!zc_watch(&s, 0, true, false, 2 * S));  // the flag came from a partner
    CHECK(!zc_send_due(&s, 0, 3 * S));            // so nothing is announced back (no loop)
    CHECK(zc_receive(&s, &first, sizeof first, 1, 3 * S));
    CHECK(!zc_receive(&s, &first, sizeof first, 2, 4 * S));  // a repeat, or another player's
    CHECK(zc_next(&s, true, 3, 5 * S) == -1 && zc_next(&s, true, 3, 8 * S) == 0);
    zc_heard(&s, 0);
    CHECK(zc_next(&s, true, 3, 9 * S) == -1);
    CHECK(!zc_receive(&s, &first, sizeof first, 1, 23 * S));
}
static void test_save_and_reload(void) {
    ZcState s = {0};
    zc_watch(&s, 0, true, false, S);  // the save says it was played
    CHECK(!zc_receive(&s, &first, sizeof first, 1, 2 * S));
    zc_watch(&s, 0, false, false, 3 * S);  // an older save loaded, then played again: not announced twice
    CHECK(!zc_watch(&s, 0, true, true, 4 * S));
}
static void test_busy_and_order(void) {
    ZcState s = {0};
    zc_watch(&s, 0, false, false, S), zc_watch(&s, 1, false, false, S);
    CHECK(zc_receive(&s, &four, sizeof four, 1, 2 * S) && zc_receive(&s, &first, sizeof first, 2, 3 * S));
    for (int t = 4; t < 100; t++) CHECK(zc_next(&s, false, 3, t * S) == -1);  // busy: it waits
    CHECK(zc_next(&s, true, 3, 100 * S) == -1 && zc_next(&s, false, 3, 101 * S) == -1);  // free too shortly
    zc_next(&s, true, 3, 102 * S);
    CHECK(zc_next(&s, true, 3, 105 * S) == 1);  // the oldest
    CHECK(zc_next(&s, true, 1, 105 * S) == 0);  // our progress does not fit the oldest yet: the other one
    CHECK(zc_next(&s, true, 3, 2000 * S) == -1 && !s.call[0].pending && !s.call[1].pending);  // expired
}
static void test_own_scene_meanwhile(void) {
    ZcState s = {0};
    zc_watch(&s, 0, false, false, S);
    zc_receive(&s, &first, sizeof first, 1, 2 * S);
    zc_watch(&s, 0, true, true, 3 * S);  // both near: our own scene ended just after theirs
    CHECK(!s.call[0].pending && zc_next(&s, true, 3, 10 * S) == -1);
}
static void test_bad_messages(void) {
    ZcState s = {0};
    zc_watch(&s, 0, false, false, S);
    ZcWire bad = first;
    bad.ver = 9;
    CHECK(!zc_receive(&s, &bad, sizeof bad, 1, S));
    bad = first, bad.id = ZC_COUNT;
    CHECK(!zc_receive(&s, &bad, sizeof bad, 1, S));
    CHECK(!zc_receive(&s, &first, 3, 1, S) && !zc_receive(&s, &first, sizeof first, -1, S));
}
static void test_moon_missed(void) {
    CHECK(zc_moon_missed(7, 1, 7, 2) && zc_moon_missed(7, 1, 7, 5) && zc_moon_missed(7, 65535, 7, 0));
    CHECK(!zc_moon_missed(7, 2, 7, 2));  // lived
    CHECK(!zc_moon_missed(7, 1, 8, 2));  // the host started again: another count
    CHECK(!zc_moon_missed(7, 3, 7, 2));  // never backwards
}
int main(void) {
    test_moon_missed();
    test_announce(), test_shared_flag_is_not_heard(), test_save_and_reload(), test_busy_and_order();
    test_own_scene_meanwhile(), test_bad_messages();
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails != 0;
}
