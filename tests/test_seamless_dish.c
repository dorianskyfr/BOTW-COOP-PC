// A dish on its way while the giver or the receiver joins again under a new session (runtime/coop/seamless_dish.h): it
// ends in one pouch, never in both, never in none.
#include <stdio.h>
#include "coop_net.h"
#include "coop/seamless_dish.h"
static int bad;
#define CHECK(x) do { if (!(x)) bad++, printf("line %d: %s\n", __LINE__, #x); } while (0)
int main(void) {
    uint64_t id = sdi_first(0) + 1;
    CHECK(sdi_unique(id) && sdi_unique(sdi_first(~0ull) + 1000000) && !sdi_unique(7));
    CoopDishResult last[COOP_MAX_PLAYERS] = {0};
    CoopDishOffer o = {.from = 11, .to = 22, .id = id, .from_pid = 1, .to_pid = 2};
    CHECK(sdi_answered(last, COOP_MAX_PLAYERS, &o) < 0);
    last[1] = (CoopDishResult){.from = 22, .to = 11, .id = id, .accepted = 1, .from_pid = 2, .to_pid = 1};  // (taken)
    // the giver comes back as somebody else, in another place, before the answer: the same transfer
    CHECK(!sdi_offer_renew(&o, 11, 1) && sdi_offer_renew(&o, 12, 3) && o.from == 12 && o.from_pid == 3 && o.id == id);
    CHECK(sdi_answered(last, COOP_MAX_PLAYERS, &o) == 3 && last[3].to == 12 && last[3].to_pid == 3 && last[3].accepted && !last[1].id);
    CHECK(sdi_answer_for(&o, &last[3]) && sdi_answered(last, COOP_MAX_PLAYERS, &o) == 3);
    // the receiver comes back in another place: it says its answer again
    CHECK(!sdi_result_renew(&last[3], 22, 2) && sdi_result_renew(&last[3], 23, 4) && last[3].from == 23 && last[3].from_pid == 4);
    CHECK(sdi_answer_for(&o, &last[3]));
    o.id++;  // (the next dish is another one)
    CHECK(!sdi_answer_for(&o, &last[3]) && sdi_answered(last, COOP_MAX_PLAYERS, &o) < 0);
    // older versions count from 1: two of them give the same number
    CoopDishOffer p = {.from = 31, .to = 23, .id = 1, .from_pid = 5, .to_pid = 4};
    last[6] = (CoopDishResult){.from = 23, .to = 32, .id = 1, .accepted = 1, .from_pid = 4, .to_pid = 6};
    CHECK(sdi_answered(last, COOP_MAX_PLAYERS, &p) < 0 && last[6].id == 1 && !sdi_answer_for(&p, &last[6]));
    CHECK(!sdi_offer_renew(&p, 33, 5) && !sdi_result_renew(&last[6], 24, 4));
    CoopDishResult r = {.from = 23, .to = 31, .id = 1, .accepted = 1, .from_pid = 4, .to_pid = 5};
    CHECK(sdi_answer_for(&p, &r));
    p.id = 0;
    CHECK(!sdi_answer_for(&p, &r) && !sdi_offer_renew(&p, 33, 5));
    printf("test_seamless_dish: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
