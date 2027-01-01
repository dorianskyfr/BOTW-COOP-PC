// (BOTW Seamless Coop, RESPAWNFADE) runtime/coop/seamless_respawn.h: dark from the first frame, one arrival, never stuck.
#include <assert.h>
#include <stdio.h>
#include "../runtime/coop/seamless_respawn.h"
#define MS 1000000ull
int main(void) {
    SrFade f = {0};
    // nobody to join: the screen is never touched
    assert(sr_fade_step(&f, 1, true, false, false) == SR_KEEP && !f.dark);
    assert(sr_fade_step(&f, 2, false, true, true) == SR_KEEP && !f.dark);
    // joined: dark at once, still dark at the move, lit once Link has stood on the ground for a moment
    uint64_t t = 1000 * MS;
    assert(sr_fade_step(&f, t, true, true, false) == SR_DARK);
    assert(sr_fade_step(&f, t + 2000 * MS, true, true, false) == SR_KEEP);
    assert(sr_fade_step(&f, t + 2100 * MS, false, false, true) == SR_KEEP);
    assert(sr_fade_step(&f, t + 2200 * MS, false, false, false) == SR_KEEP);  // (the ground was not there yet: counted again)
    assert(sr_fade_step(&f, t + 2500 * MS, false, false, true) == SR_KEEP);
    assert(sr_fade_step(&f, t + 2700 * MS, false, false, true) == SR_KEEP);
    assert(sr_fade_step(&f, t + 2800 * MS, false, false, true) == SR_LIGHT);
    // the partner stays in the air: lit after 8 s, the caller drops the move
    f = (SrFade){0};
    assert(sr_fade_step(&f, t, true, true, false) == SR_DARK);
    assert(sr_fade_step(&f, t + 7900 * MS, true, true, false) == SR_KEEP);
    assert(sr_fade_step(&f, t + 8100 * MS, true, true, false) == SR_LIGHT);
    // the partner left for a shrine, or disconnected: lit at once
    f = (SrFade){0};
    assert(sr_fade_step(&f, t, true, true, false) == SR_DARK && sr_fade_step(&f, t + MS, true, false, false) == SR_LIGHT);
    // no ground is ever seen: lit all the same
    f = (SrFade){0};
    assert(sr_fade_step(&f, t, true, true, false) == SR_DARK && sr_fade_step(&f, t + MS, false, false, false) == SR_KEEP);
    assert(sr_fade_step(&f, t + 6100 * MS, false, false, false) == SR_LIGHT);
    // (B11) killed again behind the dark screen: that death is kept; the first one, and a Link who is up, are not one
    f = (SrFade){0};
    assert(!sr_died_again(&f, t, false));
    assert(sr_fade_step(&f, t, true, true, false) == SR_DARK);
    assert(!sr_died_again(&f, t - 500 * MS, false) && !sr_died_again(&f, t + 4000 * MS, true));
    assert(sr_died_again(&f, t + 4000 * MS, false));
    puts("test_seamless_respawn: ok");
}
