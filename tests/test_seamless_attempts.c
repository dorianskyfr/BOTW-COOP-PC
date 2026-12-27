// Quest steps that only say "a try is running" (runtime/coop_attempts.h).
#include "coop_attempts.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))
#define SEC 1000000000ull

// A try as the game plays it: the flag goes on as it begins; lost, it goes off as saving comes back. What the partner gets.
static int play(bool won, int menu_at) {
    unsigned long long calm = 0;
    for (int t = 0; t < 60; t++) {
        bool running = t < 30 || t == menu_at;
        int on = t < 30 || won;
        calm = running ? 0 : calm + SEC;
        AttemptDue d = attempt_due(running, on, calm);
        if (d == ATTEMPT_SEND) return t;
        if (d == ATTEMPT_DROP) return -t;
    }
    return 0;
}
int main(void) {
    CHECK(attempt_own("SunazarashiRace_Step2") && attempt_own("SunazarashiRace_Step3") && !attempt_own("SunazarashiRace_Step1"));
    CHECK(!attempt_own("SunazarashiRace_Finish") && !attempt_own("SunazarashiRace_Activated"));
    CHECK(attempt_own("Gaman_Step1_2") && attempt_own("Gaman_Step1_2_13") && attempt_own("Gaman_Step1_2_Failed"));
    CHECK(attempt_own("Gaman_Step2_21") && attempt_own("Gaman_Gaman_Step2_Failed") && attempt_own("Gaman_Gaman_Step2_2"));
    CHECK(!attempt_own("Gaman_Step1") && !attempt_own("Gaman_Step2") && !attempt_own("Gaman_Finish"));
    CHECK(attempt_own("GoronCamp_ResetGame") && attempt_own("GoronCamp_mini_Finish") && !attempt_own("GoronCamp_GameReady"));
    CHECK(attempt_own("ShieldofKolog_Retire") && attempt_own("ShieldofKolog_mini_Goal") && !attempt_own("ShieldofKolog_Step010"));
    CHECK(attempt_own("FirstOhenro_Step2") && !attempt_own("FirstOhenro_Finish") && !attempt_own("FirstOhenro_Step1"));
    CHECK(attempt_result("GoronCamp_Finish") && attempt_result("ShieldofKolog_Finish") && !attempt_result("GoronCamp_mini_Finish"));
    CHECK(!attempt_result("Gaman_Finish") && !attempt_own("GoronCamp_Finish") && !attempt_own("ShieldofKolog_Finish"));
    CHECK(play(true, -1) >= 30 && play(false, -1) == -30);  // won: sent after the try; lost: never
    CHECK(play(true, 31) > play(true, -1));                 // a scene or a menu just after: later
    CHECK(attempt_due(false, -1, 9 * SEC) == ATTEMPT_WAIT);
    CHECK(attempt_race_stuck(1, 0, 0, 0) && !attempt_race_stuck(1, 0, 1, 0) && !attempt_race_stuck(1, 1, 0, 0));
    CHECK(!attempt_race_stuck(1, 0, 0, 1) && !attempt_race_stuck(-1, 0, 0, 0) && !attempt_race_stuck(1, 0, -1, 0));
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
