// BOTW Seamless Coop (HOSTBACK): the host's game stopped, and comes back. Plain C, no game: tests/test_seamless_hostback.c.
//
// "The host saves and loads for everyone": the Continue of a host whose game had crashed was told as a load the host had
// chosen. The guests, who had played on, were put back to the last save too, and lost what they had got since. That first load
// only brings the host back to us: our journal gives them the steps they miss. A load chosen later from the menu still is
// everyone's, and so is the first one when we have not played together yet, or loaded another save ourselves meanwhile.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define HB_TOGETHER_NS 30000000000ull  // both in the world for so long: our game is the group's
typedef struct { char uid[40], play[40]; uint64_t session, since_ns; bool played; } HostBack;  // (play: their playthrough, "": not known)
static void hb_forget(HostBack *h) { memset(h, 0, sizeof *h); }
// Every frame in the world with the host there too. Who the host is and their session; gap: not together at the last look.
static void hb_together(HostBack *h, const char *uid, const char *play, uint64_t session, bool gap, uint64_t now) {
    if (!uid[0] || !session) return;
    if (strcmp(h->uid, uid) || h->session != session) {
        hb_forget(h);
        strncpy(h->uid, uid, sizeof h->uid - 1);
        h->session = session, h->since_ns = now;
    } else if (gap && !h->played) h->since_ns = now;
    if (play[0]) strncpy(h->play, play, sizeof h->play - 1);
    if (now - h->since_ns >= HB_TOGETHER_NS) h->played = true;
}
// The host loads. true: they are only coming back, we keep playing. (Once per session: the next load is a chosen one.)
// newest: no save here is newer than the one they load. (An older one was picked on purpose: everyone's.)
static bool hb_only_back(HostBack *h, const char *uid, const char *play, uint64_t session, bool newest) {
    bool back = h->played && newest && !(play[0] && h->play[0] && strcmp(h->play, play)) && session && h->session != session && uid[0] && !strcmp(h->uid, uid);
    if (back) h->session = session;
    return back;
}
