// Brambles burnt away (runtime/coop/seamless_thorns.h).
#include <stdio.h>
#include "coop/seamless_thorns.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    static ThornSet s;
    const float p[3] = {1, 2, 3};
    CHECK(th_name("Obj_Plant_IvyBurn_A_01") && th_name("DgnObj_IvyBurn_Floor") && th_name("Obj_IcicleMountainThorn_A_01"));
    CHECK(!th_name("FldObj_DamagePlant_A_01") && !th_name("Obj_TreeBurned_A_01"));
    for (uint32_t h = 1; h <= 9; h++) CHECK(th_add(&s, h, 7, p));  // a whole patch at once
    CHECK(s.n == 9 && !th_add(&s, 4, 7, p) && s.n == 9);
    CHECK(th_has(&s, 4, 7) && !th_has(&s, 4, 8) && !th_has(&s, 10, 7));  // (a shrine's numbers are its own)
    CHECK(!th_add(&s, 0, 7, p) && !th_add(&s, 5, 0, p));
    for (uint32_t h = 100; h < 100 + TH_MAX; h++) th_add(&s, h, 7, p);
    CHECK(s.n == TH_MAX && th_has(&s, 99 + TH_MAX, 7) && !th_has(&s, 1, 7));  // full: the oldest goes
    CHECK(th_burnt(true, false, 200) && th_burnt(false, true, 10));
    CHECK(!th_burnt(false, false, 2) && !th_burnt(false, true, 200));  // an unload
    puts(bad ? "FAIL" : "thorns: ok");
    return bad;
}
