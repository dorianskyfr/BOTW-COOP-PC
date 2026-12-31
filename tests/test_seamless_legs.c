// A Guardian's legs over several games: harm counted once, a break shared, an unload never taken for a break.
#include "../runtime/coop_guard_legs.h"
#include <stdio.h>
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
static CoopLegTag tell(const CoopLegs *s) {
    CoopLegTag t = {.hash = 7, .n = s->n, .off = s->off};
    memcpy(t.own, s->own, sizeof t.own);
    return t;
}
static bool off(CoopLegs *s, int k) {  // the game takes the leg away
    for (int f = 1; f < COOP_LEGS_SURE; f++) CHECK(!coop_legs_see(s, k, false, true, 0));
    return coop_legs_see(s, k, false, true, 0);
}
static CoopLegs fresh(void) {
    CoopLegs s = {.n = 6};
    for (int k = 0; k < 6; k++) CHECK(!coop_legs_see(&s, k, true, true, 100));
    return s;
}
int main(void) {
    int32_t life[COOP_LEGS];
    CoopLegs a = fresh(), b = fresh(), c;
    // a blow of each on the same leg: both count, once, however often it is told
    CHECK(coop_legs_see(&a, 2, true, true, 70) && coop_legs_see(&b, 2, true, true, 60));
    CoopLegTag ta = tell(&a), tb = tell(&b);
    CHECK(coop_legs_take(&b, 0, &ta, life) == 4 && life[2] == 30);
    CHECK(coop_legs_take(&b, 0, &ta, life) == 0);
    CHECK(coop_legs_take(&a, 1, &tb, life) == 4 && life[2] == 30);
    // what we wrote ourselves is not our own harm
    CHECK(!coop_legs_see(&a, 2, true, true, 30) && a.own[2] == 30 && !coop_legs_see(&b, 2, true, true, 30) && b.own[2] == 40);
    // the last blow: off here, then there, and the word that comes back changes nothing
    CHECK(!coop_legs_see(&a, 2, true, true, 0) && off(&a, 2) && a.off == 4 && a.own[2] == 60);
    ta = tell(&a);
    CHECK(coop_legs_take(&b, 0, &ta, life) == 4 && life[2] == 0 && b.off == 4);
    CHECK(!coop_legs_see(&b, 2, true, true, 0) && !coop_legs_see(&b, 2, false, true, 0) && b.own[2] == 40);
    tb = tell(&b);
    CHECK(coop_legs_take(&a, 1, &tb, life) == 0 && a.off == 4);
    // the Guardian is far or being unloaded: its legs go for a few frames, or while nobody is by: nothing broke
    for (int f = 0; f < 5; f++) CHECK(!coop_legs_see(&a, 0, false, true, 0));
    for (int f = 0; f < 600; f++) CHECK(!coop_legs_see(&a, 0, false, false, 0));
    CHECK(!coop_legs_see(&a, 0, true, true, 100) && a.off == 4 && a.gone[0] == 0);
    // a player who comes late (or loads again) takes over what is off, and only that
    c = fresh();
    CHECK(coop_legs_take(&c, 1, &tb, life) == 4 && life[2] == 0 && c.off == 4 && c.own[2] == 0);
    // not set up yet: nothing is taken nor counted, the next word does it
    c = (CoopLegs){.n = 6};
    CHECK(coop_legs_take(&c, 1, &tb, life) == 0 && c.took[1][2] == 0);
    // a partner whose Guardian was made again starts from 0: no leg is healed, no harm is lost after it
    CoopLegTag t0 = {.hash = 7, .n = 6};
    a = fresh();
    t0.own[1] = 50; CHECK(coop_legs_take(&a, 1, &t0, life) == 2 && life[1] == 50);
    t0.own[1] = 0;  CHECK(coop_legs_take(&a, 1, &t0, life) == 0 && a.life[1] == 50);
    t0.own[1] = 20; CHECK(coop_legs_take(&a, 1, &t0, life) == 2 && life[1] == 30);
    // he loaded a save and his first blow is told before anything else: it counts, once
    t0.own[1] = 60; a = fresh(); coop_legs_take(&a, 1, &t0, life);
    t0.own[1] = 10; CHECK(coop_legs_take(&a, 1, &t0, life) == 2 && life[1] == 30 && coop_legs_take(&a, 1, &t0, life) == 0);
    // the body pays for a leg once: the echo of a partner's break is given back, a blow is not
    int w = 1;
    CHECK(coop_legs_echo(&w, 1400, 1380) == 0 && w == 1);
    CHECK(coop_legs_echo(&w, 1400, 1300) == 100 && w == 0);
    CHECK(coop_legs_echo(&w, 1300, 1200) == 0);
    w = 2; CHECK(coop_legs_echo(&w, 1400, 1260) == 100 && w == 1);
    // two legs in the same frame are both given back; a death never is, and nothing stays armed after it
    w = 2; CHECK(coop_legs_echo(&w, 1400, 1200) == 200 && w == 0);
    w = 1; CHECK(coop_legs_echo(&w, 1400, 1150) == 100 && w == 0);
    w = 1; CHECK(coop_legs_echo(&w, 80, 0) == 0 && w == 0);
    // nonsense from the network
    CHECK(coop_leg_tag_ok(&t0));
    t0.n = 9; CHECK(!coop_leg_tag_ok(&t0));
    t0.n = 2, t0.off = 4; CHECK(!coop_leg_tag_ok(&t0));
    t0 = (CoopLegTag){.hash = 7, .n = 3}; CHECK(coop_legs_take(&a, 1, &t0, life) == 0);
    CHECK(coop_legs_take(&a, 99, &tb, life) == 0 && coop_legs_take(&a, -1, &tb, life) == 0);
    // a partner's shot, shown here, bursts against a leg: whole again; our own blow meanwhile is kept
    CHECK(coop_legs_lent(100 + COOP_LEGS_LENT) && !coop_legs_lent(100));
    CHECK(coop_legs_real(100 + COOP_LEGS_LENT, 100, false) == 100 && coop_legs_real(COOP_LEGS_LENT - 60, 100, false) == 100);
    CHECK(coop_legs_real(COOP_LEGS_LENT + 70, 100, true) == 70 && coop_legs_real(COOP_LEGS_LENT - 60, 100, true) == 0);
    puts(bad ? "guardian legs: FAILED" : "guardian legs: ok");
    return bad;
}
