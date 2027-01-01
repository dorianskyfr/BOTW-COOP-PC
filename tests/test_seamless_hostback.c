// The host's game stopped and comes back (runtime/coop/seamless_hostback.h).
#include <stdio.h>
#include "coop/seamless_hostback.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
#define S 1000000000ull
int main(void) {
    HostBack h = {0};
    CHECK(!hb_only_back(&h, "a", "", 1, true));  // (never met)
    hb_together(&h, "a", "p", 1, true, 10 * S);
    CHECK(!h.played && !hb_only_back(&h, "a", "", 2, true));  // (only just met)
    hb_together(&h, "a", "p", 1, false, 41 * S);
    CHECK(h.played);
    CHECK(!hb_only_back(&h, "a", "", 1, true));   // a load chosen from the menu, same session: everyone's
    CHECK(!hb_only_back(&h, "b", "", 2, true));   // another host
    CHECK(!hb_only_back(&h, "a", "", 2, false));  // an older save, picked on purpose
    CHECK(!hb_only_back(&h, "a", "q", 2, true));  // another adventure
    CHECK(!hb_only_back(&h, "", "", 2, true) && !hb_only_back(&h, "a", "", 0, true));  // (not known yet)
    CHECK(hb_only_back(&h, "a", "", 2, true));    // crashed, and back
    CHECK(!hb_only_back(&h, "a", "", 2, true));   // then a chosen one
    CHECK(hb_only_back(&h, "a", "", 3, true));    // crashed again at once
    hb_together(&h, "a", "p", 3, true, 100 * S);
    CHECK(h.played);                          // (still the same game here)
    hb_together(&h, "b", "p", 4, true, 200 * S);
    CHECK(!h.played);
    hb_together(&h, "b", "p", 4, false, 220 * S);
    hb_together(&h, "b", "p", 4, true, 400 * S);   // (apart meanwhile: counted anew)
    CHECK(!h.played);
    hb_forget(&h);
    CHECK(!hb_only_back(&h, "b", "", 5, true));
    printf("test_seamless_hostback: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
