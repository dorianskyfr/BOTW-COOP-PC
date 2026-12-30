#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SW_PRESSED_M 0.08f
#define SW_GRACE_NS 1500000000ull

static inline bool sw_local_press(float top, float y, bool held, uint64_t since_release, bool *wait_for_top) {
    bool down = top - y > SW_PRESSED_M;
    if (held) *wait_for_top = true;
    else if (!down) *wait_for_top = false;
    return down && !*wait_for_top && since_release > SW_GRACE_NS;
}
