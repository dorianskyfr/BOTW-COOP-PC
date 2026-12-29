// The session's shared map markers (runtime/coop/seamless_marks.h).
#include <stdio.h>
#include "coop/seamless_marks.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("line %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    static SmList l;
    float a[3] = {-925.2f, 219.6f, 1870.5f}, b[3] = {-925.0f, 0, 1870.3f}, c[3] = {100, 0, 100};
    sm_put(&l, 35, a, 35);
    CHECK(sm_find(&l, 35, b) && !sm_find(&l, 34, b) && !sm_find(&l, 35, c));
    sm_put(&l, 35, b, 35);  // (told again: the same one)
    CHECK(l.n == 1);
    sm_find(&l, 35, a)->alive = false;
    CHECK(!sm_find_here(&l, 35, a) && sm_find(&l, 35, a));  // (removed is remembered)
    sm_put(&l, 35, a, 35);
    CHECK(sm_find_here(&l, 35, a));
    CHECK(sm_pick(37, 0) == 37);          // (ours is free)
    CHECK(sm_pick(37, 1) == 38);          // (both players use red: theirs takes the next colour)
    CHECK(sm_pick(37, 0x1f) == 27);
    CHECK(sm_pick(30, 0x1f) == 30);       // (stamps have no such limit)
    sm_put(&l, 37, c, 38);
    CHECK(sm_find_here(&l, 38, c) && sm_find_here(&l, 38, c)->no == 37);
    sm_find(&l, 35, a)->alive = false;
    for (int i = 0; i < 300; i++) { float p[3] = {(float)i * 10, 0, -50}; sm_put(&l, 28, p, 28); CHECK(l.n <= SM_MAX); }
    CHECK(!sm_find(&l, 35, a));
    printf("test_seamless_marks: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
