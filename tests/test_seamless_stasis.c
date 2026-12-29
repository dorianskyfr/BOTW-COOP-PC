// STASISPUSH: who holds an object both have locked, and what the partner's blows gave it (runtime/coop/seamless_stasis.h).
#include <stdio.h>
#include "../runtime/coop/seamless_stasis.h"
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    CHECK(!sz_yield(false, true, true, 1, 0) && !sz_yield(true, false, true, 1, 0));
    CHECK(sz_yield(true, true, false, 1, 0) && !sz_yield(true, true, false, 0, 1));  // (same moment: exactly one of the two)
    CHECK(sz_yield(true, true, true, 0, 1));                                         // (theirs was there first)
    CHECK(sz_yield(true, true, false, 2, 1) && !sz_yield(true, true, false, 1, 2));
    // the throw measured in the game (s172, the ball of Dungeon009)
    float out[3], still[3] = {0, 0, 0}, thrown[3] = {0, 1.94f, -7.24f}, arrow[3] = {0, .26f, -.96f};
    CHECK(sz_push(still, thrown, arrow, out) && fabsf(out[2] + 7.24f) < .01f);
    float fell[3] = {0, -0.33f, 0};
    CHECK(!sz_push(still, fell, arrow, out));       // (gravity)
    float bounced[3] = {0, 0, 6};
    CHECK(!sz_push(still, bounced, arrow, out));    // (against the arrow: a bump, not the throw)
    CHECK(!sz_push(still, thrown, still, out));     // (no arrow: nobody struck it here)
    float owner[3] = {5, 0, 0}, both[3] = {5, 1.94f, -7.24f};
    CHECK(sz_push(owner, both, arrow, out) && fabsf(out[0]) < .01f && fabsf(out[1] - 1.94f) < .01f);  // (theirs is not sent back)
    float wild[3] = {0, 0, -500}, no[3] = {NAN, 0, 0};
    CHECK(!sz_push(still, wild, arrow, out) && !sz_push(still, no, arrow, out));
    SzPush p = {7, {1, 2, 3}}, q = {0, {1, 2, 3}}, r = {7, {INFINITY, 0, 0}};
    CHECK(sz_push_ok(&p) && !sz_push_ok(&q) && !sz_push_ok(&r));
    // STASISEND: told for a second after the end, not once somebody holds it again, never for what no Stasis held
    CHECK(sz_tell_free(0, 5, 5) && sz_tell_free(0, 5, 4 + SZ_FREE_NS) && !sz_tell_free(0, 5, 5 + SZ_FREE_NS));
    CHECK(!sz_tell_free(1, 5, 6) && !sz_tell_free(2, 5, 6) && !sz_tell_free(0, 0, 6));
    printf(bad ? "test_seamless_stasis: FAILED\n" : "test_seamless_stasis: ok\n");
    return bad;
}
