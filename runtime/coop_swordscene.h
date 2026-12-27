// BOTW Seamless Coop: the Master Sword's and its Trial's scenes are each player's own (pure rules, no game access).
// Checked in the game's own event flows and seen with two games, 2026-12-27. Replayed for a partner standing within 50 m:
//   - the Master Sword pulled out (Demo300_0, which costs hearts, then Demo104_1): the partner was made to pull as well,
//     without the hearts for it, or at an empty pedestal with their sword already on their back;
//   - the sword put back (Demo202_0, then 202_1 to 202_3): it empties the pouch and starts the trial, asking for nothing;
//   - the way down (Demo203_0, Demo204_0): the partner was pulled out of the floor, a rest floor's chests included, or
//     stayed behind when the same scene had just run at the floor before;
//   - giving up (Demo206_0): the partner gave up too;
//   - the end of a part and of the trial (Demo205_1, Demo208_0, Demo210_0, and what they call): its reward, with nothing done.
// The quest's opening (Demo200_0, Demo201_0) and the Deku Tree's words (Demo209_0) stay shared.
#ifndef COOP_SWORDSCENE_H
#define COOP_SWORDSCENE_H
#include <stdbool.h>
#include <string.h>

static inline bool sword_own_scene(const char *flow) {
    if (!strcmp(flow, "Demo300_0") || !strcmp(flow, "Demo104_1")) return true;
    if (strncmp(flow, "Demo2", 5) || strlen(flow) < 9 || flow[7] != '_') return false;
    int n = (flow[5] - '0') * 10 + (flow[6] - '0');
    return (n >= 2 && n <= 8) || n == 10 || n == 11;
}
#endif
