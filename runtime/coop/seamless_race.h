// Two players took the same thing at the same moment: who keeps it. The lowest player number, so the host as before, and
// between two guests exactly one of them (each thought the host had it and gave theirs back: the thing was lost).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
static bool ss_race_keep(int me, int other, bool host) {
    if (me < 0 || other < 0 || me == other) return host;
    return me < other;
}
// What falls while our Link dies (his sword and shield leave his hands) comes back with the save: told to the others, they
// had one more. Revived where he lies, it is told then. died / back: the death rule's (avatar.inc revive).
static bool ss_dying(bool up, bool died, bool back, int life) { return !up || (died && !back) || life <= 0; }
// What a count we compare with becomes once a partner's change moved the pouch `had` -> `now_has`: moved as much, so a change
// of our own not looked at yet stays to be seen.
static int32_t ss_base_moved(int32_t was, int32_t had, int32_t now_has) {
    if (had < 0) return now_has;
    int32_t to = was + now_has - had;
    return to > 0 ? to : 0;
}
// Several others say they took it before we know that we did: the one to compare with is the one who keeps it.
static int ss_race_first(int known, int other) { return known < 0 || (other >= 0 && other < known) ? other : known; }
// (a time noted by an event may be a little later than the `now` of the scan that reads it)
static uint64_t ss_since(uint64_t now, uint64_t then) { return now > then ? now - then : 0; }
// The things we took a moment ago, by their HashId (a tree's fallen fruits). A partner says they took one too: nobody
// raced (theirs), we keep ours, or ours goes back. Given back once, whoever else says so; kept known while it is ours.
#define SS_TAKES 16
#define SS_TAKE_NS 3000000000ull
// c: what others said they took before we knew that we did: whichever comes first, the same one keeps it.
#define SS_CLAIMS 8
struct SsTakes {
    struct { uint32_t hash; uint64_t ns; char name[32]; bool given; } t[SS_TAKES];
    struct { uint32_t hash; uint64_t ns; int other; } c[SS_CLAIMS];
};
enum { SS_TAKE_THEIRS, SS_TAKE_KEEP, SS_TAKE_GIVE };
static void ss_take_note(struct SsTakes *s, uint32_t hash, const char *name, uint64_t now) {
    int k = 0;
    for (int i = 0; i < SS_TAKES; i++) {
        if (s->t[i].hash == hash) { k = i; break; }
        if (s->t[i].ns < s->t[k].ns) k = i;
    }
    s->t[k].hash = hash, s->t[k].ns = now, s->t[k].given = false;
    snprintf(s->t[k].name, sizeof s->t[k].name, "%s", name);
}
static bool ss_take_known(const struct SsTakes *s, uint32_t hash, uint64_t now) {  // (ours a moment ago, kept or given back)
    for (int i = 0; i < SS_TAKES; i++)
        if (hash && s->t[i].hash == hash && ss_since(now, s->t[i].ns) <= SS_TAKE_NS) return true;
    return false;
}
static void ss_take_claim(struct SsTakes *s, uint32_t hash, uint64_t now, int other) {
    int k = 0;
    for (int i = 0; i < SS_CLAIMS; i++) {
        if (s->c[i].hash == hash) { k = i; break; }
        if (s->c[i].ns < s->c[k].ns) k = i;
    }
    bool same = s->c[k].hash == hash && ss_since(now, s->c[k].ns) <= SS_TAKE_NS;
    s->c[k].other = same ? ss_race_first(s->c[k].other, other) : other;
    s->c[k].hash = hash, s->c[k].ns = now;
}
// We just noted that we took it: had someone said so before? *other: who keeps it among them.
static bool ss_take_claimed(struct SsTakes *s, uint32_t hash, uint64_t now, int *other) {
    for (int i = 0; i < SS_CLAIMS; i++)
        if (hash && s->c[i].hash == hash && ss_since(now, s->c[i].ns) <= SS_TAKE_NS) {
            *other = s->c[i].other, s->c[i].hash = 0, s->c[i].ns = 0;
            return true;
        }
    return false;
}
static int ss_take_theirs(struct SsTakes *s, uint32_t hash, uint64_t now, int me, int other, bool host, const char **name) {
    for (int i = 0; i < SS_TAKES; i++) {
        if (!hash || s->t[i].hash != hash || ss_since(now, s->t[i].ns) > SS_TAKE_NS) continue;
        if (s->t[i].given) return SS_TAKE_THEIRS;
        *name = s->t[i].name;
        if (ss_race_keep(me, other, host)) return SS_TAKE_KEEP;
        s->t[i].given = true;
        return SS_TAKE_GIVE;
    }
    if (hash) ss_take_claim(s, hash, now, other);
    return SS_TAKE_THEIRS;
}
