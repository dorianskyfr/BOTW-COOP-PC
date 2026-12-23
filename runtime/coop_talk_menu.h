#pragma once
#include <stdbool.h>

// An important conversation waiting for everyone (BOTW Seamless Coop, runtime/coop/seamless_talk.inc): the co-op menu's
// row, for a player who let the banner pass. The menu (render thread) reads a copy; the game thread does the rest.
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char title[64];  // who wants to speak to whom
    char state[96];  // how many are ready, who is awaited and why
    bool mine;       // this player asked for it
    bool ready;      // this player said yes
} CoopTalkInfo;

bool coop_talk_pending(CoopTalkInfo *out);  // out may be NULL
void coop_talk_answer(bool yes);            // as D-Pad Down held (yes) or pressed twice (no)

#ifdef __cplusplus
}
#endif
