// (CRASHBAG) runtime/coop/seamless_crashbag.h: when a crash's copy of the pouch may be used, and what it then holds.
// clang -O1 -Wall -Iruntime tests/test_seamless_crashbag.c
#include <stdio.h>
#include <stdlib.h>
#include "coop_net.h"
#include "coop/seamless_trade_log.h"
#include "coop/seamless_crashbag.h"

static int fails;
#define CHECK(x) do { if (!(x)) printf("FAIL line %d: %s\n", __LINE__, #x), fails++; } while (0)
static CbSnap s, t;

static int32_t has(const CbSnap *b, const char *name) { return bag_total(b->item, b->n, name); }
static void fresh(void) {
    memset(&s, 0, sizeof s);
    strcpy(s.play, "play"), strcpy(s.uid, "me");
    s.base = s.newest = 1000, s.slot = 2, s.at = 1498, s.wall = 1500, s.saving = 1, s.sj_n = 10, s.owed_n = -1;
}

static void whole(void) {
    fresh();
    cb_gain(&s, "Item_Fruit_A", 3);
    cb_seal(&s);
    CHECK(cb_whole(&s, sizeof s));
    CHECK(!cb_whole(&s, sizeof s - 1) && !cb_whole(&s, 0));
    for (size_t at = 0; at < offsetof(CbSnap, sum); at += 997) {  // (cut short or damaged anywhere)
        t = s;
        ((uint8_t *)&t)[at] ^= 1;
        CHECK(!cb_whole(&t, sizeof t));
    }
    t = s, t.n = BAG_MAX + 1, cb_seal(&t);
    CHECK(!cb_whole(&t, sizeof t));
    t = s, t.flag_n = -1, cb_seal(&t);
    CHECK(!cb_whole(&t, sizeof t));
}

static void which_save(void) {
    fresh();
    CHECK(!cb_refused(&s, "play", "me", 0, false, 2, 1000, 10));       // the save we came from
    CHECK(!cb_refused(&s, "play", "me", 0, false, 2, 1400, 12));       // stopped while another one was written
    CHECK(!cb_refused(&s, "play", "me", 0, false, 2, 1510, 12));       // written just after the last copy
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 999, 10) != NULL);  // an older one, chosen
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 2000, 10) != NULL);  // played since without the mod, or put back by hand
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 0, 10) != NULL);
    CHECK(cb_refused(&s, "other", "me", 0, false, 2, 1000, 10) != NULL);
    CHECK(cb_refused(&s, "play", "you", 0, false, 2, 1000, 10) != NULL);
    CHECK(cb_refused(&s, "play", "me", 1, false, 2, 1000, 10) != NULL);
    CHECK(cb_refused(&s, "play", "me", 0, true, 2, 1000, 10) != NULL);
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 1000, 9) != NULL);  // the journal went back: its steps would be redone
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 1516, 10) != NULL);  // (the game cannot be back that fast)
    CHECK(cb_refused(&s, "play", "me", 0, false, 3, 1000, 10) != NULL);  // another slot, as old as ours
    CHECK(!cb_refused(&s, "play", "me", 0, false, 3, 1400, 10));         // the next autosave, in its own slot
    s.newest = 1300;  // we came from an older save on purpose, a later one exists: choosing that one is another game
    CHECK(!cb_refused(&s, "play", "me", 0, false, 2, 1000, 10) && cb_refused(&s, "play", "me", 0, false, 3, 1300, 10) != NULL);
    CHECK(!cb_refused(&s, "play", "me", 0, false, 3, 1301, 10));
    s.newest = 1000;
    s.base = 0;
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 1000, 10) != NULL);
    // no save was being written when the pouch was looked at: one written since holds what came after the copy too (an item taken
    // between the two would be taken away again). One of before the copy, that nobody saw end, is older than it
    fresh(), s.saving = 0;
    CHECK(!cb_refused(&s, "play", "me", 0, false, 2, 1000, 10));
    CHECK(cb_refused(&s, "play", "me", 0, false, 2, 1498, 10) && cb_refused(&s, "play", "me", 0, false, 2, 1510, 10));
    CHECK(cb_refused(&s, "play", "me", 0, false, 3, 1510, 10) && !cb_refused(&s, "play", "me", 0, false, 3, 1497, 10));
}

// A copy of an earlier game never finds a register of this one under its number; two in a row never share a file.
static void registers(void) {
    CHECK(cb_reg_next(0, 77) == 77 && cb_reg_next(77, 5) == 78 && cb_reg_next(0, 0) == 2 && cb_reg_next(~0u, 9) == 2);
}

static void moves(void) {
    fresh();
    cb_gain(&s, "Item_Fruit_A", 3), cb_gain(&s, "Item_Fruit_A", 2);
    CHECK(s.n == 1 && has(&s, "Item_Fruit_A") == 5);
    cb_gain(&s, "Weapon_Sword_001", 1), cb_gain(&s, "Weapon_Sword_001", 1), cb_gain(&s, "Weapon_Bow_001", 1);
    CHECK(s.n == 4 && has(&s, "Weapon_Sword_001") == 2 && s.item[1].type == 0 && s.item[3].type == 1);
    cb_gain(&s, "NormalArrow", 10);
    CHECK(s.item[4].type == 2 && has(&s, "NormalArrow") == 10);
    cb_loss(&s, "Weapon_Sword_001", 1);
    CHECK(s.n == 4 && has(&s, "Weapon_Sword_001") == 1);
    cb_loss(&s, "Item_Fruit_A", 2);
    CHECK(has(&s, "Item_Fruit_A") == 3);
    cb_loss(&s, "Item_Fruit_A", 50), cb_loss(&s, "Item_None", 1), cb_gain(&s, "Item_None", 0), cb_gain(&s, "Item_None", -4);
    CHECK(s.n == 3 && !has(&s, "Item_Fruit_A") && !has(&s, "Item_None"));
    s.n = BAG_MAX;
    cb_gain(&s, "Item_New", 1);
    CHECK(s.n == BAG_MAX && !has(&s, "Item_New"));
}

static void trades(void) {
    fresh();
    s.trade_n = 2, s.trade[0] = 0, s.trade[1] = -1;
    CHECK(cb_trade_moved(&s, 0, 0) == 0 && cb_trade_moved(&s, 1, -1) == 0);
    CHECK(cb_trade_moved(&s, 0, -1) == -1);  // its item left after the copy: not given back to us as well
    CHECK(cb_trade_moved(&s, 1, 0) == 1);    // it came back
    CHECK(cb_trade_moved(&s, 2, 1) == 1 && cb_trade_moved(&s, 2, -1) == -1);  // one of after the copy
    s.trade_n = CB_TRADES + 5;
    memset(s.trade, 0, sizeof s.trade);
    CHECK(cb_trade_moved(&s, 4, -1) == 0);   // (older than what it knows: long settled)
    CHECK(cb_trade_moved(&s, 5, -1) == -1);
}

// The pouch after the load is made the copy: whatever the save had of it, each thing is there once.
static void once(void) {
    static BagItem add[BAG_MAX], del[BAG_MAX], save[2];
    int an, dn;
    fresh();
    cb_gain(&s, "Item_Fruit_A", 7), cb_gain(&s, "Weapon_Sword_001", 1);
    for (int32_t had = 0; had <= 7; had++) {
        save[0] = (BagItem){.type = 7, .count = had}, strcpy(save[0].name, "Item_Fruit_A");
        save[1] = (BagItem){.type = 0, .count = 1}, strcpy(save[1].name, "Weapon_Sword_001");
        bag_diff(s.item, s.n, save, 2, add, &an, del, &dn);
        CHECK(!dn && an == (had < 7) && (!an || add[0].count == 7 - had));
    }
}

static void pace(void) {
    CbPace p = {0};
    CHECK(cb_due(&p, 1, 1, 5));
    p = (CbPace){1, 1, 1000000000ull};
    CHECK(!cb_due(&p, 1, 1, 90000000000ull));
    CHECK(cb_due(&p, 2, 2, 1250000000ull));
    CHECK(!cb_due(&p, 1, 2, 5000000000ull) && cb_due(&p, 1, 2, 6000000000ull));
    fresh();
    cb_gain(&s, "Weapon_Sword_001", 1);
    uint64_t was = cb_things(&s);
    s.item[0].value = 12;
    CHECK(cb_things(&s) == was);  // (wear)
    s.base++;
    CHECK(cb_things(&s) != was);  // (a new save)
}

// The journal's file may hold the same steps in another order: what each had is found by the step, not by its place.
static void steps(void) {
    fresh();
    s.sj_n = 3;
    for (int i = 0; i < 3; i++) s.sj_step[i] = 100 + (uint32_t)i, s.sj_items[i] = (uint8_t)i;
    CHECK(cb_step_had(&s, 0, 102) == 2 && cb_step_had(&s, 2, 100) == 0 && cb_step_had(&s, 1, 101) == 1);
    CHECK(cb_step_had(&s, 1, 999) == -1);  // (among those it had, yet not known: nothing taken from it)
    CHECK(cb_step_had(&s, 3, 999) == 0);   // (a later one: all its rewards)
    s.sj_n = CB_STEPS + 40;
    CHECK(cb_step_had(&s, 5, 999) == -1 && cb_step_had(&s, CB_STEPS + 40, 999) == 0 && cb_step_had(&s, 90, 102) == 2);
}

// A dish is never in both pouches: without a copy it is not sent, unless nothing could bring ours back.
static void dish(void) {
    CHECK(cb_dish_way(true, true, 5, 5, 0) == CB_SEND && cb_dish_way(true, true, 5, 5, CB_DISH_NS * 2) == CB_SEND);
    CHECK(cb_dish_way(true, false, 5, 5, CB_DISH_NS - 1) == CB_WAIT && cb_dish_way(true, false, 5, 5, CB_DISH_NS) == CB_BACK);
    CHECK(cb_dish_way(true, false, 0, 5, CB_DISH_NS) == CB_WAIT && cb_dish_way(true, false, 0, 5, CB_DISH_SAVE_NS) == CB_BACK);
    CHECK(cb_dish_way(true, true, 0, 5, CB_DISH_NS) == CB_SEND && cb_dish_way(true, false, 0, 0, 0) == CB_SEND);
    CHECK(cb_dish_way(false, false, 5, 5, 0) == CB_SEND);
}

int main(void) {
    dish(), whole(), which_save(), registers(), steps(), moves(), trades(), once(), pace();
    puts(fails ? "crashbag FAILED" : "crashbag ok");
    return fails != 0;
}
