// (BOTW Seamless Coop) The texts our own code shows in the game: French for a game in French, English otherwise.
// Both are literals, so the compiler still checks the arguments of each.
#pragma once
#include <stdbool.h>
#include "language.h"
static inline bool say_fr(void) {
    static int fr = -1;  // (the game's language only changes with a restart)
    if (fr < 0) {
        const char *c = language_text_code();
        fr = c && c[0] == 'f' && c[1] == 'r';
    }
    return fr != 0;
}
#define SAY(french, english) (say_fr() ? (french) : (english))
