// BOTW Seamless Coop: quest steps that only say "a try is running" (pure rules, no game access).
// Some quests with a race or a trial write their steps when the try begins, and take them back when it fails
// (Demo_RollbackQuest, checked in the game's own event flows, 2026-12-27). Shared and kept in the journal like progress, a
// failed try stayed "running" for the partners, and came back to the player themselves with the next save loaded.
//   - Race of the sand seals: Step2 (racing), Step3 (over the line; the prize is Finish).
//   - Gaman's trials: all the small steps of a trial. What is won is Step2, then Finish.
//   - Goron camp and the shield of Kolog: "Finish" is set when the try begins; it is a win only if it is still there once the
//     game allows saving again. Their second game (_mini) starts over each time.
//   - Oaki's first trial: Step2 goes off again when he loses his way.
#ifndef COOP_ATTEMPTS_H
#define COOP_ATTEMPTS_H
#include <stdbool.h>
#include <string.h>

// Each player's own.
static inline bool attempt_own(const char *f) {
    static const char *const one[] = {"SunazarashiRace_Step2", "SunazarashiRace_Step3", "GoronCamp_ResetGame",
                                      "GoronCamp_mini_ResetGame", "GoronCamp_mini_Finish", "ShieldofKolog_Retire",
                                      "ShieldofKolog_mini_Retire", "ShieldofKolog_mini_Finish", "ShieldofKolog_mini_Goal",
                                      "FirstOhenro_Step2"};
    for (int i = 0; i < (int)(sizeof one / sizeof *one); i++)
        if (!strcmp(f, one[i])) return true;
    return !strncmp(f, "Gaman_Step1_2", 13) || !strncmp(f, "Gaman_Step2_", 12) || !strncmp(f, "Gaman_Gaman_Step2_", 18);
}
// A win only once the try is over.
static inline bool attempt_result(const char *f) { return !strcmp(f, "GoronCamp_Finish") || !strcmp(f, "ShieldofKolog_Finish"); }

typedef enum { ATTEMPT_WAIT, ATTEMPT_SEND, ATTEMPT_DROP } AttemptDue;
// A result kept back: running (travel or saving is forbidden, a scene, a menu), on (the flag: 1 on, 0 off, -1 not readable), calm_ns.
static inline AttemptDue attempt_due(bool running, int on, unsigned long long calm_ns) {
    if (on == 0) return ATTEMPT_DROP;
    return running || on < 0 || calm_ns < 3000000000ull ? ATTEMPT_WAIT : ATTEMPT_SEND;
}
// The race's Step2 (from a partner, before this rule) with no race here: nobody at the start would speak of it again.
static inline bool attempt_race_stuck(int step2, int off, int step3, int finish) {
    return step2 == 1 && off == 0 && step3 == 0 && finish == 0;
}
#endif
