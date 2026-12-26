// Seamless TRIALBAG: the challenges that take our things away (Eventide Island, the Trial of the Sword, the Blights fought
// again in the Champions' Ballad). The game puts the whole pouch aside, starts us with nothing or with a set, and gives
// everything back at the end. What looks at the pouch meanwhile was wrong each time, seen in game 2026-12-26: a death on
// Eventide loaded the save of before with all our things, and DEATHBAG "put back" the empty pouch we had died with: 19
// kinds of 24 gone for good. With Shared inventory the challenge would have emptied everybody's pouch, and with Share
// items its end would have sent our own things to the others as if we had just found them.
//
// The game's own switch for it: AutoSaveOnOff goes off just before the pouch is put aside and on again just before it
// comes back. Minigames turn it off as well and take nothing: so what we carried must be gone too.
// While trial_on(): no copy of the pouch is taken, nothing of it is compared or sent, and what the others share waits.
// SAVAGEWIND_COOP_TRIALBAG=0: off.
#include "../coop_deathbag.h"

#define TRIAL_TAIL_NS 2000000000ull
static struct {
    int state;  // 0: our own pouch, 1: put aside, 2: coming back
    int n;      // the kinds we carried, the last time we were free (-1: never looked)
    uint64_t next_ns, back_ns;
    BagKind kind[POUCH_MAX];
} trial = {.n = -1};

static int gdt_get_bool_at(uint32_t *at, uint32_t crc, const char *name);  // (seamless_deathbag.inc)
static bool trial_on(void) { return trial.state != 0; }
static void trial_reset(void) { trial.state = 0, trial.n = -1, trial.next_ns = 0; }
static int trial_read(BagKind *out) {
    static struct PouchCount all[POUCH_MAX];
    int n = pouch_read(all), w = 0;
    for (int i = 0; i < n; i++) {
        if (all[i].count <= 0 || !bag_taken_kind(all[i].name)) continue;
        snprintf(out[w++].name, sizeof out[0].name, "%s", all[i].name);
    }
    return n < 0 ? -1 : w;
}
static void trial_frame(uint64_t now) {
    static int on_c = -1;
    if (!sw_on_c(TRIALBAG, &on_c)) return;
    static uint32_t at, crc, seen;
    if (!crc) crc = crc_of("AutoSaveOnOff");
    bool off = gdt_get_bool_at(&at, crc, "AutoSaveOnOff") == 0;
    if (!off) seen = 0;
    if (trial.state == 0 && off && trial.n < 0 && local_in_world()) {  // (co-op began in the middle of it: never saw our things)
        char area[96];
        local_area(area, sizeof area);
        if (gdt_get_bool("NakedIsland_Activated") == 1 || !strncmp(area, "AocField", 8) || !strncmp(area, "MainFieldDungeon/Remains", 24)) {
            trial.state = 1;
            LOG("[seamless] trial: co-op began during a challenge (%s): this pouch waits for its end\n", area);
        } else trial.n = 0;
    }
    if (trial.state == 0 && off && trial.n > 0 && local_in_world()) {
        static BagKind cur[POUCH_MAX];
        int cn = trial_read(cur);
        uint32_t sum = (uint32_t)cn + 1;
        for (int i = 0; i < cn; i++) sum = sum * 31 + crc_of(cur[i].name);
        if (sum != seen && cn >= 0 && bag_put_aside(trial.kind, trial.n, cur, cn)) {
            trial.state = 1;
            LOG("[seamless] trial: the game has put our %d kinds aside: this pouch is not ours\n", trial.n);
        }
        seen = sum;  // (the same kinds: the same answer)
    } else if (trial.state == 1 && !off) {
        trial.state = 2, trial.back_ns = now;
    } else if (trial.state == 2) {
        if (off) trial.state = 1;
        else if (framepace_in_event() || !local_in_world()) trial.back_ns = now;  // (it comes back in the closing scene, or by a load)
        else if (now - trial.back_ns > TRIAL_TAIL_NS) {
            trial.state = 0, trial.next_ns = 0;
            LOG("[seamless] trial: over, our own pouch again\n");
        }
    }
    if (trial.state == 2) pouch_prev_n = -1;  // (what comes back was not found just now)
    if (trial.state || off || now < trial.next_ns || !local_in_world() || framepace_in_event()) return;
    trial.next_ns = now + 250000000ull;
    trial.n = trial_read(trial.kind);
}
