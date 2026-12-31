// The platforms of Expert that hang from living balloons (Octoroks in the air), with a chest and foes on them: what hangs
// or stands there. Plain C: tests/test_seamless_balloon.c.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define BAL_REACH 10.0f            // a balloon holds the platform's edge: this far from its middle at most
#define BAL_FALL_NS 6000000000ull  // the last one burst: it falls in each game by itself, and comes to rest
static bool bal_board_name(const char *n) { return !strncmp(n, "Obj_BoardWood_", 14); }
static bool bal_holds(const float oct[3], const float board[3]) {
    float dy = oct[1] - board[1];
    return dy > -3.0f && dy < 9.0f && hypotf(oct[0] - board[0], oct[2] - board[2]) < BAL_REACH;
}
static bool bal_on(const float board[3], const float p[3]) {
    float dy = p[1] - board[1];
    return dy > -1.5f && dy < 4.0f && hypotf(p[0] - board[0], p[2] - board[2]) < 7.5f;
}
// Is it left to our own physics? hung_ns: when it last hung there (0: never). apart: how far the other game's is, if
// somebody there says it is theirs (< 0: nobody). What a partner took off the platform is followed as anything else.
static bool bal_own(bool board, bool hangs, uint64_t hung_ns, float apart, uint64_t now) {
    if (board && hangs) return true;
    if (!hangs && (!hung_ns || now - hung_ns > BAL_FALL_NS)) return false;
    return apart < (board ? 30.0f : 4.0f);
}
