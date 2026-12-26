// Two players took the same thing at the same moment: who keeps it. The lowest player number, so the host as before, and
// between two guests exactly one of them (each thought the host had it and gave theirs back: the thing was lost).
#pragma once
#include <stdbool.h>
static bool ss_race_keep(int me, int other, bool host) {
    if (me < 0 || other < 0 || me == other) return host;
    return me < other;
}
