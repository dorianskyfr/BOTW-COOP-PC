// (Seamless) A following copy that has begun to die keeps its death animation. Its game applies the partner's killing blow
// while the runner's last AS, a moment old, still says it is alive; that AS played over the death stopped it for good: seen
// 2026-12-27 after a network cut, a Hinox at 0/800 went SleepDie -> Sleep and lay asleep for minutes in the third player's
// game, dead in the two others.
#ifndef SEAMLESS_OWNDEATH_H
#define SEAMLESS_OWNDEATH_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static inline bool ss_death_as(const char *as) {  // (Die, SleepDie...)
    size_t n = strlen(as);
    return n >= 3 && !strcmp(as + n - 3, "Die");
}
// `mine`: the AS our copy shows; `theirs`: the one the runner sent. True: theirs is not played here.
static inline bool ss_own_death(int32_t life, const char *mine, const char *theirs) {
    return life <= 0 && ss_death_as(mine) && !ss_death_as(theirs);
}
#endif
