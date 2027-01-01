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
    // (the same when the screen is not dark yet, the partner still loading)
    assert(!sr_died_again(0, t, false));
    assert(!sr_died_again(t, t - 500 * MS, false) && !sr_died_again(t, t + 4000 * MS, true));
    assert(sr_died_again(t, t + 4000 * MS, false));
    // the Game Over screen of a second death, no load begun since: the world he lies dead in is still there
    assert(!sr_world_gone(true, false, 50, 90) && !sr_world_gone(true, true, 50, 90));
    assert(sr_world_gone(true, true, 95, 90) && !sr_world_gone(false, true, 95, 90));
    // however long he stays on that screen (an hour), its load is a death's; back in the world, for three minutes at most
    assert(sr_death_load(true, 0, 10 * MS, 600000 * MS) && !sr_death_load(false, 0, 10 * MS, 20 * MS));
    assert(sr_death_load(true, 20 * MS, 10 * MS, 1000 * MS) && !sr_death_load(true, 20 * MS, 10 * MS, 600000 * MS));
    puts("test_seamless_respawn: ok");
}
