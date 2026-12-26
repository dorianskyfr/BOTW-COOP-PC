// Who keeps a thing two players took at the same moment (runtime/coop/seamless_race.h): exactly one of them.
#include <stdio.h>
#include "coop/seamless_race.h"
int main(void) {
    int bad = 0;
    for (int a = 0; a < 8; a++)
        for (int b = 0; b < 8; b++)
            if (a != b && ss_race_keep(a, b, a == 0) + ss_race_keep(b, a, b == 0) != 1) bad++;
    for (int a = 0; a < 8; a++)  // (three at once: each hears of the two others, and gives back as soon as one of them has it)
        for (int b = 0; b < a; b++)
            for (int c = 0; c < b; c++)
                if ((ss_race_keep(a, b, !a) && ss_race_keep(a, c, !a)) + (ss_race_keep(b, a, !b) && ss_race_keep(b, c, !b)) +
                        (ss_race_keep(c, a, !c) && ss_race_keep(c, b, !c)) != 1) bad++;
    if (!ss_race_keep(0, 1, true) || ss_race_keep(1, 0, false)) bad++;            // (two players: the host, as before)
    if (!ss_race_keep(-1, -1, true) || ss_race_keep(3, -1, false)) bad++;         // (number unknown: the host)
    printf("test_seamless_race: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
