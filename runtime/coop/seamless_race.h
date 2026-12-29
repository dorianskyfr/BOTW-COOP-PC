// Two players took the same thing at the same moment: who keeps it. The lowest player number, so the host as before, and
// between two guests exactly one of them (each thought the host had it and gave theirs back: the thing was lost).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
// The first number of a game's own things on the ground: from the clock, 16 a second. It began at 0 at every start: within
// SS_LATE_NS, the first thing dropped after a restart had the number of one a partner had taken before it, who then gave
// that one back.
static inline uint32_t ss_drop_first(uint64_t wall_s) { return (uint32_t)(wall_s * 16u) & 0x03ffffffu; }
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
#define SS_TAKES 32
#define SS_TAKE_NS 10000000000ull  // (a "new item" window may be read for a while; a caught fish comes back later than that)
// c: what others said they took before we knew that we did: whichever comes first, the same one keeps it.
#define SS_CLAIMS 16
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

// The pouch rose while a thing at hand is still there. The first of a kind shows its "new item" window, and the thing stays as
// long as that: the rise can be that thing. Without a window it goes at once, so an older rise came from somewhere else (a
// chest, something on the ground).
#define SS_RISE_NS 1500000000ull
static uint64_t ss_rise_end(uint64_t rose_ns, uint64_t open_ns) {
    return !rose_ns ? 0 : (open_ns > rose_ns ? open_ns : rose_ns) + SS_RISE_NS;
}
// At each look: open_ns goes on as long as the window that came with the rise stays open.
static void ss_rise_look(uint64_t rose_ns, uint64_t *open_ns, bool open, uint64_t now) {
    if (open && now <= ss_rise_end(rose_ns, *open_ns)) *open_ns = now;
}

// A shared count cannot go below nothing: two players who use up the last ones at once are each asked for more than is left.
// What is cut off there differs with the order in which each hears of it, and the pouches stayed different (100 rupees, two
// buys of 80 and 5 found: 0 here, 5 there). Whoever had to cut tells their count once nothing has moved for a while, and
// everybody below is raised to it. Nobody loses anything by it.
#define SS_SHORTS 16
#define SS_SHORT_NS 3000000000ull
struct SsShorts { struct { char name[64]; uint64_t ns; } s[SS_SHORTS]; };
// `name` moves by `delta` from `had`: noted if that is more than there is, and what is noted waits again.
static void ss_short_move(struct SsShorts *q, const char *name, int32_t had, int32_t delta, uint64_t now) {
    int at = -1, use = 0;
    for (int i = 0; i < SS_SHORTS; i++) {
        if (q->s[i].name[0] && !strcmp(q->s[i].name, name)) at = i;
        if (!q->s[i].name[0]) use = i;
        else if (q->s[use].name[0] && q->s[i].ns < q->s[use].ns) use = i;
    }
    if (at < 0 && (had < 0 || had + delta >= 0)) return;
    if (at < 0) snprintf(q->s[at = use].name, sizeof q->s[0].name, "%s", name);
    q->s[at].ns = now;
}
// The next count to tell (taken off the list).
static bool ss_short_due(struct SsShorts *q, uint64_t now, char name[64]) {
    for (int i = 0; i < SS_SHORTS; i++)
        if (q->s[i].name[0] && ss_since(now, q->s[i].ns) >= SS_SHORT_NS) {
            memcpy(name, q->s[i].name, sizeof q->s[i].name);
            q->s[i].name[0] = 0;
            return true;
        }
    return false;
}

// (DROPLATE) A thing on the ground has its own number, so its pick-up told late (the other game was loading, saving or cut
// off) is still the same thing taken twice. The 3 s of a race let both keep it.
#define SS_LATE_NS 600000000000ull
static bool ss_picked_same(uint32_t ours, uint32_t theirs, uint64_t at, uint64_t now) {
    return ours && ours == theirs && ss_since(now, at) <= SS_LATE_NS;
}
// The pick-ups that could not be told (no link at that moment): told again until they go.
#define SS_UNSENT 64
struct SsUnsent { struct { uint32_t id; uint8_t reason; uint64_t ns; } g[SS_UNSENT]; int n; };
static void ss_unsent_add(struct SsUnsent *q, uint32_t id, uint8_t reason, uint64_t now) {
    for (int i = 0; i < q->n; i++) if (q->g[i].id == id) { q->g[i].reason = reason; return; }
    int k = q->n;
    if (k == SS_UNSENT) for (int i = k = 0; i < SS_UNSENT; i++) if (q->g[i].ns < q->g[k].ns) k = i;
    if (k == q->n) q->n++;
    q->g[k].id = id, q->g[k].reason = reason, q->g[k].ns = now;
}
static void ss_unsent_old(struct SsUnsent *q, uint64_t now) {
    for (int i = 0; i < q->n; i++) if (ss_since(now, q->g[i].ns) > SS_LATE_NS) q->g[i--] = q->g[--q->n];
}

// (DROPLEDGER, seamless_ground.inc) What a drop of ours or theirs has become: left our pouch for the ground; another player has it;
// it is in our pouch; we gave ours back (both had picked it up).
enum { SG_DROP, SG_TAKEN, SG_GOT, SG_BACK };
