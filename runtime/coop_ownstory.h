// Free co-op (BOTW Seamless Coop): the same world and the same enemies, but each player has their own story. The host's
// rule "shared progression" off sets SAVAGEWIND_COOP_OWNSTORY=1 in every game of the session (Game.cs), together with
// the switches of the shared scenes, the journal and the chests locked for the partner. What stays shared: enemies and
// their death, broken things, moving objects, weather, time. Tested by tests/test_seamless_ownstory.c.
#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static inline bool ownstory_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("SAVAGEWIND_COOP_OWNSTORY");
        on = e && !strcmp(e, "1");
    }
    return on;
}
// A flag a partner's game shared: progress, a chest or a placed item is theirs alone; a dead enemy is dead for all.
static inline bool ownstory_theirs(const char *flag) { return strncmp(flag, "MainField_Enemy_", 16) != 0; }
