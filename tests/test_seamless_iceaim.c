// (BOTW Seamless Coop, ICEBREAKER) runtime/coop/seamless_iceaim.h: the block our player looks at.
#include <assert.h>
#include <stdio.h>
#include "../runtime/coop/seamless_iceaim.h"
int main(void) {
    float eye[3] = {0, 3, -4}, at[3] = {0, 2, 0}, me[3] = {0, 1, 0};
    float p[3][3] = {{0, 0, 12}, {9, 0, 6}, {0.5f, 0, 0.5f}};
    assert(ia_pick(eye, at, me, p, 3, 60) == 0);                         // straight ahead
    float right[3] = {9, 2, 6};
    assert(ia_pick(eye, right, me, p, 3, 60) == 1);
    float down[3] = {0.4f, 0, 0.3f};
    assert(ia_pick(eye, down, me, p, 3, 60) == 2);                       // the one we stand on, looked down at
    float back[3] = {0, 3, -9};
    assert(ia_pick(eye, back, me, p, 3, 60) == -1);                      // looking away
    assert(ia_pick(eye, at, me, p, 1, 10) == -1);                        // out of reach
    assert(ia_pick(eye, at, me, p, 0, 60) == -1 && ia_pick(eye, eye, me, p, 3, 60) == -1);
    puts("test_seamless_iceaim: ok");
}
