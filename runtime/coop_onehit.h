// BOTW Seamless Coop: the one-hit challenge of the Champions' Ballad on the Great Plateau (pure rules, no game access).
// Whoever takes the One-Hit Obliterator at the Shrine of Resurrection's altar starts the challenge for themselves: the sword,
// a quarter of a heart, no Champion's power, and BalladOfHeroes_Step02. Leaving the plateau takes all of it back
// (checked in the game's own event flows, 2026-12-27; the scene of the leaving starts as soon as Step02 is on, Step03 is
// off and the player is not on the plateau). Shared, Step02 played that scene to a partner anywhere else in Hyrule, 30 s,
// again and again (two games). So each player's challenge is their own; the camps beaten, the shrines risen and the end
// (Step03) are everybody's.
#ifndef COOP_ONEHIT_H
#define COOP_ONEHIT_H
#include <stdbool.h>
#include <string.h>

// The steps the game takes back when the challenge is left.
static const char *const onehit_steps[] = {"BalladOfHeroes_Step02", "BalladOfHeroes_Step02_Dungeon01",
                                           "BalladOfHeroes_Step02_Dungeon02", "BalladOfHeroes_Step02_Dungeon03",
                                           "BalladOfHeroes_Step2_Dungeon4"};
#define ONEHIT_STEPS ((int)(sizeof onehit_steps / sizeof *onehit_steps))
static inline bool onehit_flag(const char *f) {
    for (int i = 0; i < ONEHIT_STEPS; i++)
        if (!strcmp(f, onehit_steps[i])) return true;
    return !strcmp(f, "BalladOfHeroes_Retire_Dungeon04");
}
// The sword of the challenge, and what it becomes in the closing scene: lent by the challenge, never shared nor given back.
static inline bool onehit_sword(const char *item) {
    return !strcmp(item, "Weapon_Sword_502") || !strcmp(item, "Weapon_Sword_503");
}
// Its scenes: the sword taken (Demo601_1, again: Demo606_0), the plateau left (Demo605_0), the end (Demo609_0). Played in
// the partner's game beside us as well, the first gave them a second sword and the second would end their challenge.
static inline bool onehit_scene(const char *flow) {
    return !strcmp(flow, "Demo601_1") || !strcmp(flow, "Demo605_0") || !strcmp(flow, "Demo606_0") || !strcmp(flow, "Demo609_0");
}
// A partner's end of the challenge while ours runs: with it on, nothing would ever take the sword back.
static inline bool onehit_holds(const char *flag, int step2, int step3) {
    static const char *const after[] = {"BalladOfHeroes_Step03", "BalladOfHeroes_Step04", "BalladOfHeroes_Step05",
                                        "BalladOfHeroes_Step06", "BalladOfHeroes_Finish"};
    if (step2 != 1 || step3 != 0) return false;
    for (int i = 0; i < 5; i++)
        if (!strcmp(flag, after[i])) return true;
    return false;
}

typedef enum { ONEHIT_OK, ONEHIT_NOT_OURS, ONEHIT_SWORD_BACK, ONEHIT_OVER } OneHitDue;
// What is to be put right here (flags: 1 on, 0 off, -1 not readable; asked: the altar was shown to us or a partner; appear:
// the sword is on it; sword: ours, in the pouch).
//   NOT_OURS: begun by a partner only. SWORD_BACK: it waits on the altar, seen by the partner alone. OVER: won by a partner.
static inline OneHitDue onehit_due(int step2, int step3, int asked, int appear, bool sword) {
    if (step2 < 0 || step3 < 0 || asked < 0 || appear < 0 || sword) return ONEHIT_OK;
    if (step3) return !step2 || appear ? ONEHIT_OVER : ONEHIT_OK;
    if (step2) return ONEHIT_NOT_OURS;
    return asked && !appear ? ONEHIT_SWORD_BACK : ONEHIT_OK;
}
#endif
