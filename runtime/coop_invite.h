#pragma once
#include <stdbool.h>

// Invitations to scripted fights (BOTW Seamless Coop, Sprint 7, runtime/coop/invite.inc): the co-op menu's
// "Fights in progress" rows. The menu (render thread) reads a copy of the list and hands a join / ignore over; the
// checks and the teleport run on the game thread.
#ifdef __cplusplus
extern "C" {
#endif

#define COOP_FIGHT_ROWS 4

typedef struct {
    int slot;            // pass to coop_invite_join / coop_invite_ignore
    char boss[48];       // the boss's title (« l'Ombre de vent »)
    int initiator;       // the player who started it (-1: unknown)
    int life, base;      // the boss's life as last heard
    int players;         // players fighting it now
    bool here, ignored;  // we are in it / we ignored it
} CoopFightInfo;

bool coop_invite_enabled(void);
int coop_invite_list(CoopFightInfo *out, int max);  // the fights running now, oldest first
void coop_invite_join(int slot);
void coop_invite_ignore(int slot);

#ifdef __cplusplus
}
#endif
