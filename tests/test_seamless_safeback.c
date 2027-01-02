// (BOTW Seamless Coop, SAFEBACK) runtime/coop/seamless_safeback.h: not back beside an enemy after a Game Over.
#include <assert.h>
#include <stdio.h>
#include "../runtime/coop/seamless_safeback.h"
#define S 1000000000ull
int main(void) {
    // the enemy: a fighting one counts from farther than one that is only up; an idle sleeper never
    assert(sb_foe(14, true, true) && sb_foe(39, true, true) && !sb_foe(41, true, true));
    assert(sb_foe(24, true, false) && !sb_foe(26, true, false));
    assert(!sb_foe(3, false, false));
    assert(sb_foe(14, false, true));  // (not set up here yet, but it fights in the other game)
    // died again soon after the last return
    assert(!sb_again(0, 5 * S));             // (the first death)
    assert(sb_again(100 * S, 110 * S));
    assert(!sb_again(100 * S, 161 * S));
    assert(!sb_again(100 * S, 90 * S));
    // no enemy, first death: next to the partner, as before
    assert(sb_choose(false, false, false) == SB_PARTNER);
    assert(sb_choose(false, true, false) == SB_PARTNER);
    // an enemy near the partner: the save's place, whatever else
    for (int i = 0; i < 4; i++) assert(sb_choose(true, i & 1, i & 2) == SB_SAVE_FOE);
    // died again: the save's place, unless the enemy is there and not near the partner
    assert(sb_choose(false, false, true) == SB_SAVE_AGAIN);
    assert(sb_choose(false, true, true) == SB_PARTNER);
    printf("safeback: ok\n");
    return 0;
}
