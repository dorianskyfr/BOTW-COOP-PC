// A copy that has begun to die keeps its death animation (runtime/coop/seamless_owndeath.h).
#include <stdio.h>
#include "coop/seamless_owndeath.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    CHECK(ss_own_death(0, "SleepDie", "Sleep"));     // (the Hinox of 2026-12-27)
    CHECK(ss_own_death(0, "Die", "Attack"));
    CHECK(ss_own_death(0, "Die", ""));
    CHECK(!ss_own_death(0, "SleepDie", "SleepDie"));  // (the runner's death plays)
    CHECK(!ss_own_death(0, "SleepDie", "Die"));
    CHECK(!ss_own_death(0, "Sleep", "Attack"));       // (its death has not begun)
    CHECK(!ss_own_death(12, "Die", "Wait"));          // (alive again)
    CHECK(!ss_own_death(0, "", "Sleep"));
    printf("test_seamless_owndeath: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
