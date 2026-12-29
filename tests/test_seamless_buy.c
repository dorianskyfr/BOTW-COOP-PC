// The same armor bought by two players within three minutes (runtime/coop/seamless_buy.h, BUYTWIN).
#include "coop/seamless_buy.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))
#define MS 1000000ull
int main(void) {
    struct SbWatch w = {0};
    uint64_t seen = 0, t = 900000000 * MS;
    CHECK(!sb_look(&w, 500, t) && !sb_paid(&w, t));  // the first look knows nothing
    CHECK(!sb_look(&w, 700, t) && !sb_look(&w, 700, t));  // earned

    // a chest both open: nothing paid. It waits a little, then it is one piece
    CHECK(sb_gain(&w, &seen, t) == SB_WAIT && sb_gain(&w, &seen, t + 250 * MS) == SB_WAIT);
    CHECK(sb_gain(&w, &seen, t + 1000 * MS) == SB_PAIR && !seen);

    t += 60000 * MS;  // the rupees go, the piece comes: bought
    CHECK(sb_look(&w, 200, t) && sb_gain(&w, &seen, t) == SB_BOUGHT && sb_gain(&w, &seen, t + 1500 * MS) == SB_BOUGHT);
    CHECK(sb_gain(&w, &seen, t + 2000 * MS) == SB_WAIT);  // that was for something else
    seen = 0;

    t += 60000 * MS;  // the piece first, the rupees at the next look
    CHECK(sb_gain(&w, &seen, t) == SB_WAIT && sb_look(&w, 100, t + 250 * MS) && sb_gain(&w, &seen, t + 250 * MS) == SB_BOUGHT && !seen);

    t += 60000 * MS;  // one wallet: the other player's purchase is not ours, ours in the same moment is
    sb_moved(&w, -80);
    CHECK(!sb_look(&w, 20, t) && sb_gain(&w, &seen, t) == SB_WAIT);
    sb_moved(&w, 300);
    CHECK(sb_look(&w, 310, t + 250 * MS) && sb_gain(&w, &seen, t + 250 * MS) == SB_BOUGHT);

    t += 60000 * MS;  // a wait whose piece went away does not count for a later one
    CHECK(sb_gain(&w, &seen, t) == SB_WAIT && sb_gain(&w, &seen, t + 30000 * MS) == SB_WAIT && sb_gain(&w, &seen, t + 31000 * MS) == SB_PAIR);
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
