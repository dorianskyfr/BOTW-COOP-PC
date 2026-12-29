// BOTW Seamless Coop: progress that is a player's own, and the numbers that go with it (pure rules, no game access).
// Each of these flags goes with a number only the game that played the scene raises (checked in the game's own event
// flows, 2026-12-27). Taken from a partner, the flag says "done" while the number is missing, and the scene that would
// raise it is not offered any more:
//   - 100enemy_Finish (Trial of the Sword over): with it on, the trial's end only closes the minigame. Without it:
//     100enemy_Clear_Senior, MasterSword_Add_Power + 10 and Open_MasterSword_FullPower.
//   - RevivalGreatFairy<N>: with it on, that fairy's payment scene is over. FairyRevivalNum (how far armour can be
//     enhanced, 4 for the last level) goes up only in the scene of the game that pays.
//   - Water_Relic_Step2 (the assault on Vah Ruta has begun): the only step of a quest the game takes back, when the
//     assault is left. On while its battle is not running here, Sidon is no longer on the dock and cannot be mounted:
//     a player who had fallen, or came late, could not join until the others had won (two games, 2026-12-27).
//   - the Master Sword (Get_MasterSword_Finish, and the sword in its pedestal): each player pulls out their own, with their
//     own thirteen hearts. A partner within 50 m was given one with nothing done, or, in "one world", lost theirs from the
//     pedestal for good (two games, 2026-12-27).
//   - HatenoMini_DevilSeal_* (the evil statue of Hateno): it takes a heart or some stamina from the player in front of it, then
//     gives the choice back. Its steps taken from a partner closed the statue to who never dealt with it.
#ifndef COOP_OWNFLAGS_H
#define COOP_OWNFLAGS_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static inline bool own_flag_name(const char *f) {
    if (!strncmp(f, "RevivalGreatFairy", 17)) return f[17] >= '1' && f[17] <= '5' && !f[18];
    if (!strncmp(f, "HatenoMini_DevilSeal_", 21)) return true;
    if (!strcmp(f, "Water_Relic_Step2") || !strcmp(f, "Get_MasterSword_Finish")) return true;
    return !strcmp(f, "100enemy_Finish") || !strcmp(f, "100enemy_Active2") || !strcmp(f, "100enemy_Active3");
}
// The Master Sword as it stands in its pedestal: the game's flag of the placed sword.
#define OWN_SWORD_PLACED "MainField_Weapon_Sword_070_2427157272"
static inline bool own_sword_placed(const char *f) { return !strncmp(f, "MainField_Weapon_Sword_070_", 27); }
// Gone from the pedestal here, never had, not carried (flags: 1 on, 0 off, -1 not readable): it goes back in.
static inline bool own_sword_lost(int gone, int had, int carried) { return gone == 1 && had == 0 && carried == 0; }
// A Sheikah Tower: shared as it happens at any distance; kept in the journal too, for who was away.
static inline bool own_tower_flag(const char *f) {
    return !strncmp(f, "MapTower_", 9) && f[9] >= '0' && f[9] <= '1' && f[10] >= '0' && f[10] <= '9' && !f[11] &&
           (f[9] == '0' ? f[10] != '0' : f[10] <= '5');
}
// Saves from before this rule. The number of fairies: never below the fairies awake (flags: 1 on, 0 off, -1 not readable).
static inline int32_t own_fairies(const int on[4], int32_t have) {
    int32_t n = 0;
    for (int i = 0; i < 4; i++) {
        if (on[i] < 0) return have;
        n += on[i] == 1;
    }
    return n > have ? n : have;
}
// The trial is "over" here, but its third part was never won here: a partner's.
static inline bool own_trial_not_ours(int finish, int senior) { return finish == 1 && senior == 0; }

// Water_Relic_Step2 (1 on, 0 off, -1 not readable): what it must become here, -1: right as it is. Off when the assault is
// neither running nor won; on once it is won (a partner's win: the quest's later steps are written with it on).
static inline int own_assault(int step2, int battle, int won, int freed) {
    if (step2 < 0 || battle < 0 || won < 0 || freed < 0) return -1;
    if (won || freed) return won && !step2 ? 1 : -1;
    return step2 && !battle ? 0 : -1;
}

// Shared progression levels the hearts to the highest player's. A Divine Beast's container is given to each player:
// counted in, everybody's containers added up. So hearts travel with how many of those they hold (0..4), and each
// player keeps its own on top of the common part. theirs_beast < 0: an older version, which does not say.
static inline int32_t own_hearts(int32_t theirs, int theirs_beast, int32_t mine, int mine_beast) {
    int32_t want = theirs_beast < 0 || mine_beast < 0 ? theirs : theirs - 4 * theirs_beast + 4 * mine_beast;
    if (want > 120) want = 120;
    return want > mine ? want : mine;
}
#endif
