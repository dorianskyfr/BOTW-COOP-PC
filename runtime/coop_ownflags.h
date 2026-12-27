// BOTW Seamless Coop: progress that is a player's own, and the numbers that go with it (pure rules, no game access).
// Each of these flags goes with a number only the game that played the scene raises (checked in the game's own event
// flows, 2026-12-27). Taken from a partner, the flag says "done" while the number is missing, and the scene that would
// raise it is not offered any more:
//   - 100enemy_Finish (Trial of the Sword over): with it on, the trial's end only closes the minigame. Without it:
//     100enemy_Clear_Senior, MasterSword_Add_Power + 10 and Open_MasterSword_FullPower.
//   - RevivalGreatFairy<N>: with it on, that fairy's payment scene is over. FairyRevivalNum (how far armour can be
//     enhanced, 4 for the last level) goes up only in the scene of the game that pays.
#ifndef COOP_OWNFLAGS_H
#define COOP_OWNFLAGS_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static inline bool own_flag_name(const char *f) {
    if (!strncmp(f, "RevivalGreatFairy", 17)) return f[17] >= '1' && f[17] <= '5' && !f[18];
    return !strcmp(f, "100enemy_Finish") || !strcmp(f, "100enemy_Active2") || !strcmp(f, "100enemy_Active3");
}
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

// Shared progression levels the hearts to the highest player's. A Divine Beast's container is given to each player:
// counted in, everybody's containers added up. So hearts travel with how many of those they hold (0..4), and each
// player keeps its own on top of the common part. theirs_beast < 0: an older version, which does not say.
static inline int32_t own_hearts(int32_t theirs, int theirs_beast, int32_t mine, int mine_beast) {
    int32_t want = theirs_beast < 0 || mine_beast < 0 ? theirs : theirs - 4 * theirs_beast + 4 * mine_beast;
    if (want > 120) want = 120;
    return want > mine ? want : mine;
}
#endif
