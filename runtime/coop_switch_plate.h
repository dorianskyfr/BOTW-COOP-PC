#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SW_PRESSED_M 0.08f
#define SW_GRACE_NS 1500000000ull
// A plate we held down for the other player goes up again first, or the two games press each other's for ever. Still down
// this long after that: it stays by itself (pressed once for good, or something lies on it here), and a player who comes
// back, or later, is to find it so.
#define SW_STAYS_NS 8000000000ull

static inline bool sw_local_press(float top, float y, bool held, uint64_t since_release, bool *wait_for_top) {
    bool down = top - y > SW_PRESSED_M;
    if (held) *wait_for_top = true;
    else if (!down || since_release > SW_STAYS_NS) *wait_for_top = false;
    return down && !*wait_for_top && since_release > SW_GRACE_NS;
}
