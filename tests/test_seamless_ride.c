// Who takes a floating thing, and how one we stand on is moved (runtime/coop/seamless_ride.h).
#include <stdio.h>
#include "coop/seamless_ride.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    CHECK(!sr_float_claim(false, false, 12, 14, 0.3f));  // (the river moved it)
    CHECK(!sr_float_claim(false, false, 2, 2.2f, 0.3f)); // (both beside it)
    CHECK(sr_float_claim(false, false, 1.5f, 8, 0.3f));
    CHECK(sr_float_claim(false, false, 20, 5, 4));       // (our bomb)
    CHECK(sr_float_claim(true, false, 20, 5, 0));        // (our Magnesis)
    CHECK(sr_float_claim(false, true, 3, 9, 0.1f) && !sr_float_claim(false, true, 1, 1.5f, 0.1f));  // (both on it: stays theirs)
    CHECK(sr_steer(true, false, false, 0.5f, 6) && !sr_steer(false, false, false, 0.5f, 6) && !sr_steer(true, false, false, 9, 6));
    printf("test_seamless_ride: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
