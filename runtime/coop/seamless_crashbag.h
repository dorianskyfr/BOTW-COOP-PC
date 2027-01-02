// BOTW Seamless Coop (CRASHBAG): what was gathered since the last save is not lost when our own game crashes. Plain C, no game:
// tests/test_seamless_crashbag.c. The rest: seamless_crashbag.inc.
//
// The world keeps what we took (the journal, the partners) while the save we come back to is from before: the same trouble as
// after a death, which seamless_deathbag.inc settles from a copy in memory. That copy is now in a file too. It says what the
// pouch held at one moment, together with everything that tells what was already in it at that moment:
//   - the steps of the journal (sj_n): a later one brings its own reward;
//   - what was being gathered (its step not in the journal yet, so undone after the load): taken out of the copy;
//   - the world's flags since the last save: taken things stay taken;
//   - the loot register (a file of its own, named by its number) and the gifts' ledger.
// A copy is only used after a crash, once, by the first load, for a save of that same game. Any doubt: not used, as before.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "../coop_deathbag.h"

#define CB_MAGIC 0x31474243u
#define CB_FLAGS 256
#define CB_DISHES 60
#define CB_TRADES 64
#define CB_OWED 64
#define CB_PAID 320
#define CB_STEPS 64
typedef struct { char flag[80]; uint32_t hashid, area; uint8_t keys, money; } CbFlag;
typedef struct { char name[64]; int32_t count; } CbGain;
typedef struct {
    // who and when
    uint32_t magic, size;
    char play[40], uid[40];
    int32_t mode, shared;
    int64_t base, wall;      // when the save we come from was written; when this copy was (unix seconds)
    int64_t newest;          // the latest save there was then, in any slot
    int64_t at;              // when the pouch was looked at
    int32_t saving;          // a save was being written then, its own copy of the pouch already made
    int32_t slot;            // the save's slot
    int32_t sj_n;            // the journal's entries by then
    uint32_t sj_step[CB_STEPS];  // the last of them, and how many rewards each had (the file may have them in another order)
    uint8_t sj_items[CB_STEPS];
    uint32_t reg;            // the loot register's number (0: none)
    // the pouch
    int32_t n, dn, rupees, rupees_ok;
    BagItem item[BAG_MAX];
    CoopDish dish[CB_DISHES];
    uint8_t paid[CB_PAID];
    int32_t paid_num[4], paid_price;
    BagPaid orb[BAG_PAID_MAX], seed[BAG_PAID_MAX];  // what hearts, stamina and slots cost since the save
    int32_t orb_n, seed_n;
    // the world
    int32_t flag_n;
    CbFlag flag[CB_FLAGS];
    // the gifts' ledger: how many trades, what the last of them did to the pouch, what was owed
    int32_t ledger, trade_n, owed_n;  // (ledger 0: there was none)
    int8_t trade[CB_TRADES];
    StOwed owed[CB_OWED];
    uint64_t sum;            // (last)
} CbSnap;

static uint64_t cb_hash(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    if (!h) h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}
static void cb_seal(CbSnap *s) {
    s->magic = CB_MAGIC, s->size = sizeof *s;
    s->sum = cb_hash(0, s, offsetof(CbSnap, sum));
}
static bool cb_whole(const CbSnap *s, size_t got) {
    return got == sizeof *s && s->magic == CB_MAGIC && s->size == sizeof *s && s->sum == cb_hash(0, s, offsetof(CbSnap, sum)) &&
           s->n >= 0 && s->n <= BAG_MAX && s->dn >= -1 && s->dn <= CB_DISHES && s->flag_n >= 0 && s->flag_n <= CB_FLAGS &&
           s->owed_n >= -1 && s->owed_n <= CB_OWED && s->trade_n >= 0 && s->sj_n >= 0 &&
           s->orb_n >= 0 && s->orb_n <= BAG_PAID_MAX && s->seed_n >= 0 && s->seed_n <= BAG_PAID_MAX;
}
// Is this copy of the game the loaded save belongs to? slot, written: that save's. NULL: yes, else why not.
// It is the save we came from, or one later than every save there was: that one was being written when the game stopped. Any
// other one was chosen by the player; one from well after the copy (the game cannot be back that fast) was played without us.
// And the later one is only older than the copy if it had its pouch by then: else it holds all the copy does and what came
// after it, which the copy would take away.
#define CB_LATE_S 15
static const char *cb_refused(const CbSnap *s, const char *play, const char *uid, int mode, bool shared, int slot, int64_t written,
                              int sj_n) {
    if (strcmp(s->play, play) || strcmp(s->uid, uid) || s->mode != mode) return "of another game";
    if (s->shared != shared) return "the pouch was shared and is not, or the other way round";
    if (!s->base || !((slot == s->slot && written == s->base) || written > s->newest)) return "another save was chosen";
    if (written != s->base && (s->saving ? written > s->wall + CB_LATE_S : written >= s->at)) return "the save is from after it";
    if (sj_n < s->sj_n) return "the journal lacks steps it knows";
    return NULL;
}
// How many rewards of the journal's entry i (of the file) the copy had already; -1: not known, nothing is taken from it.
static int cb_step_had(const CbSnap *s, int i, uint32_t step) {
    for (int k = s->sj_n < CB_STEPS ? s->sj_n - 1 : CB_STEPS - 1; k >= 0; k--) if (s->sj_step[k] == step) return s->sj_items[k];
    return i < s->sj_n ? -1 : 0;
}
static void cb_gain(CbSnap *s, const char *name, int32_t count) {
    if (count <= 0) return;
    BagItem b = {.type = 7, .count = count, .value = count};
    strncpy(b.name, name, sizeof b.name - 1);
    bool gear = bag_equipment(&b);
    if (!strncmp(name, "Weapon_Bow_", 11)) b.type = 1;
    else if (!strncmp(name, "Weapon_Shield_", 14)) b.type = 3;
    else if (strstr(name, "Arrow")) b.type = 2;
    else if (gear) b.type = 0;
    if (!gear)
        for (int i = 0; i < s->n; i++)
            if (!strcmp(s->item[i].name, name)) { s->item[i].count += count; return; }
    for (int k = gear ? count : 1; k > 0 && s->n < BAG_MAX; k--) {
        if (gear) b.count = 1, b.value = 0;
        s->item[s->n++] = b;
    }
}
// Taken out of the copy: never more than it has. The newest of a name goes first.
static void cb_loss(CbSnap *s, const char *name, int32_t count) {
    for (int i = s->n - 1; i >= 0 && count > 0; i--) {
        if (strcmp(s->item[i].name, name)) continue;
        int32_t d = s->item[i].count < count ? s->item[i].count : count;
        count -= d;
        if (!(s->item[i].count -= d)) memmove(&s->item[i], &s->item[i + 1], (size_t)(--s->n - i) * sizeof s->item[0]);
    }
}
// The ledger has moved since the copy: what trade i (of now_n) does to the pouch now, against what it did then. 0: the same.
static int cb_trade_moved(const CbSnap *s, int i, int balance) {
    if (i >= s->trade_n) return balance;
    return s->trade_n - i <= CB_TRADES ? balance - s->trade[i % CB_TRADES] : 0;
}
// A dish taken out of the pouch for a partner: may it leave? CB_BACK: no copy without it could be written in time, while the save
// may still have it: it comes back to us, sent nowhere. written: that copy, or a save begun since, is there. No base: nothing is
// copied before the next save, which was asked for.
enum { CB_WAIT, CB_SEND, CB_BACK };
#define CB_DISH_NS 6000000000ull
#define CB_DISH_SAVE_NS 15000000000ull
static int cb_dish_way(bool used, bool written, int64_t base, int64_t newest, uint64_t waited) {
    if (written || !used || (!base && !newest)) return CB_SEND;  // (no save at all: nothing can bring it back)
    return waited < (base ? CB_DISH_NS : CB_DISH_SAVE_NS) ? CB_WAIT : CB_BACK;
}
// The loot register's next number (never 0). The first of a game is drawn: a copy of an earlier game never finds, under the number
// it names, a register of this one.
static uint32_t cb_reg_next(uint32_t reg, uint32_t drawn) {
    reg = reg ? reg + 1 : drawn;
    return reg ? reg : 2;
}
// When to write: a change at once (the calm a copy waits for keeps two of them more than a second apart); wear alone every five.
typedef struct { uint64_t things, all, wrote_ns; } CbPace;
static bool cb_due(const CbPace *p, uint64_t things, uint64_t all, uint64_t now) {
    if (!p->wrote_ns) return true;
    return things != p->things || (all != p->all && now - p->wrote_ns >= 5000000000ull);
}
// What the pouch holds, its wear aside.
static uint64_t cb_things(const CbSnap *s) {
    uint64_t h = cb_hash(0, &s->rupees, sizeof s->rupees);
    for (int i = 0; i < s->n; i++) {
        h = cb_hash(h, s->item[i].name, strlen(s->item[i].name));
        h = cb_hash(h, &s->item[i].count, sizeof s->item[i].count);
    }
    h = cb_hash(h, &s->dn, sizeof s->dn);
    h = cb_hash(h, &s->sj_n, sizeof s->sj_n), h = cb_hash(h, &s->flag_n, sizeof s->flag_n);
    h = cb_hash(h, &s->trade_n, sizeof s->trade_n), h = cb_hash(h, s->trade, sizeof s->trade);
    h = cb_hash(h, &s->base, sizeof s->base);
    return cb_hash(h, &s->reg, sizeof s->reg);
}
