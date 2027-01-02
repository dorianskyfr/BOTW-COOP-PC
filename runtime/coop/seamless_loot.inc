// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// (BOTW Seamless Coop, LOOTSHARE) Classic co-op: what one player takes from an enemy, every player gets.
//
// Before, each game rolled its enemies' loot and only whoever stood there took it: a partner who was dead, far, loading or
// gone for a moment had none of it (real game of 2026-12-28). Now the thing lies in each world as before; the first of us to
// take it tells the others, whose games put the same (count, durability, bonus) in their bag and remove theirs from the
// ground. The register (seamless_loot.h) makes it once each: a second pick-up, a resend and a return after a crash find it
// there. A full bag: it waits and is tried again. What a player drops or throws is not an enemy's loot: it stays one thing.
// The other modes keep their rules: survival has one set of loot (enemyloot.inc), free co-op each their own, a shared
// inventory one bag. Limits: hearts are each game's own, and so is the loot of an enemy the map does not number (one a scene or
// another enemy brings).
// (RUPEESHARE) Rupees too, each in its own wallet: an enemy's like the rest of its loot; the ones no enemy left (pots, crates,
// rabbits: no flag of their own either, those are WORLDSHARE's) with a number of their own and the place they lay.
// SAVAGEWIND_COOP_RUPEESHARE=0: those stay with who takes them.
// SAVAGEWIND_COOP_LOOTSHARE=0: each player only what they pick up, as before (every player in the room the same).
#include "seamless_loot.h"
#include "../coop_pending.h"
#define COOP_EV_SEAMLESS_LOOT 211
#define SL_ROOM_NS 5000000000ull
#define SL_SEND_PER_FRAME 6
#define SL_INST 256
#define SL_FOES 512
#define SL_WATCHES 24
typedef struct {
    uint32_t foe;
    uint8_t life, ord, kind, flags;  // flags: SLF_*
    int16_t count;
    uint16_t pad;
    int32_t value;
    uint32_t mod, modval, who[SL_WHO];
    char name[SL_NAME];
} SlWire;
// the enemy still stood; no record, "send me yours"; one told again; no record, "that was all" (modval: the question's number)
// (TWIN: a loose rupee we were paid for by another record: to be known, not given)
enum { SLF_ALIVE = 1, SLF_ASK = 2, SLF_AGAIN = 4, SLF_END = 8, SLF_TWIN = 16 };
_Static_assert(sizeof(SlWire) == 96 && sizeof(SlWire) <= COOP_EVENT_DATA, "loot record");
static SlBook sl = {.unsure = true};
// Things of an enemy in our world: in its hands, or on the ground.
static struct SlInst {
    uint64_t actor, gone_ns, near_ns;
    uint32_t id, foe;
    uint8_t life, ord;
    bool loose;                 // a rupee no enemy left
    bool held, done;            // held: seen in the enemy's hands, not loose yet; done: taken, removed or lost
    int32_t base, arrows[6], value;
    struct WBonus wb;
    bool claimed;               // a partner's record (cfoe, clife, cord) names it while it may be on its way into our bag
    uint8_t clife, cord, ckind;
    uint32_t cfoe;
    uint64_t claim_ns;
    float pos[3];
    char name[SL_NAME];
} sl_inst[SL_INST];
static int sl_inst_next;
static struct SlFoe { uint32_t hash, id; uint64_t actor; int32_t hp; uint8_t life; bool dead, ghost; } sl_foe[SL_FOES];
static int sl_foe_next;
static struct SlWatch { uint64_t actor, dead_ns, gone_ns; uint32_t id, id_max, foe; uint8_t life; bool used, ghost, big; float pos[3]; } sl_watch[SL_WATCHES];
static uint32_t sl_own_drop[128];  // the actors players dropped or threw (drops.inc)
static unsigned sl_own_drop_n;
static struct {
    uint32_t players, area;
    uint64_t back_ns[COOP_MAX_PLAYERS];  // since when we hear them again (0: long since, or not)
    uint32_t met;                        // who was heard in this game
    int32_t purse, purse_mod;  // our wallet when last looked at, and what the mod had put in it by then
    bool purse_known;
    uint32_t ask_no, asked[COOP_MAX_PLAYERS];  // our question's number; those still to be told that this was all
    uint64_t save;     // the sum of the save being loaded
    int64_t at[SL_SLOTS];  // when each slot's save had been written by then
    uint64_t ask_ns;
    int file_slot;     // the save's register is still to be read (-1: no)
    bool late_begun;   // a save was begun before that
    int late_slot;     // its slot + 1 (0: none)
    char *solo;        // the register of the save we play, read when the game saved with co-op off (malloc)
    uint64_t solo_sum; // the sum to read it with
    bool ask;
    int send_i;        // next record to send (-1: nothing)
    uint64_t next_ns, team_ns, hands_ns, loose_ns, full_ns, clock, last_ns;
} sls = {.file_slot = -1, .send_i = -1};
static const char *const sl_arrow[6] = {"NormalArrow", "FireArrow", "IceArrow", "ElectricArrow", "BombArrow_A", "AncientArrow"};
static pthread_mutex_t sl_hud_lock = PTHREAD_MUTEX_INITIALIZER;
static CoopPendingGear sl_hud[COOP_PENDING_TYPES];

void coop_pending_gear(CoopPendingGear out[COOP_PENDING_TYPES]) {
    pthread_mutex_lock(&sl_hud_lock);
    memcpy(out, sl_hud, sizeof sl_hud);
    pthread_mutex_unlock(&sl_hud_lock);
}

static void sl_hud_frame(bool show, uint64_t now) {
    static uint64_t next;
    static bool visible;
    if (show ? now < next : !visible) return;
    CoopPendingGear out[COOP_PENDING_TYPES] = {0};
    if (show) for (int i = 0; i < sl.n; i++) {
        const SlRec *r = &sl.r[i];
        if (r->state != SL_PENDING || strncmp(r->name, "Weapon_", 7)) continue;
        int type = !strncmp(r->name, "Weapon_Bow_", 11) ? COOP_PENDING_BOW :
                   !strncmp(r->name, "Weapon_Shield_", 14) ? COOP_PENDING_SHIELD : COOP_PENDING_WEAPON;
        CoopPendingGear *g = &out[type];
        if (!g->count++) {
            memcpy(g->actor, r->name, sizeof g->actor);
            g->durability = r->value;
            g->bonus = r->mod, g->bonus_value = r->modval;
        }
    }
    if (pthread_mutex_trylock(&sl_hud_lock)) return;
    memcpy(sl_hud, out, sizeof sl_hud);
    pthread_mutex_unlock(&sl_hud_lock);
    visible = out[0].count || out[1].count || out[2].count;
    next = now + 250000000ull;
}

static bool sl_on(void) {
    static int on = -1;
    return sw_on_c(LOOTSHARE, &on) && drops_on() && !enemyloot_on() && !ownstory_on() && !shared_inv_on();
}
static uint32_t sl_tag(const char *uid) { return uid && uid[0] ? crc_of(uid) | 1u : 0; }
static void sl_note_drop(uint32_t proc_id) { sl_own_drop[sl_own_drop_n++ % 128] = proc_id; }
static bool sl_dropped(uint32_t proc_id) {
    for (int i = 0; i < 128; i++) if (sl_own_drop[i] == proc_id) return true;
    return false;
}
static bool sl_is_arrow(const char *n) { return !strncmp(n, "Obj_", 4) && strstr(n, "Arrow"); }
static bool sl_money_on(void) {
    static int on = -1;
    return sw_on_c(RUPEESHARE, &on) && seamless_money_on() && !shared_rupees_on();
}
static bool sl_want(const char *n) { return (n[0] == 'P' && sl_rupee(n) && sl_money_on()) || !strncmp(n, "Weapon_", 7) || !strncmp(n, "Item_", 5) || sl_is_arrow(n); }
static bool sl_want_rupee(const char *n) { return n[0] == 'P' && sl_rupee(n); }
static bool sl_thing(const char *n) { return sl_rupee(n) ? sl_money_on() : (drop_name_ok(n) || sl_is_arrow(n)) && strncmp(n, "Animal_", 7) && sl_name_ok(n); }
// How many of it our bag holds; for a rupee, what our wallet holds. -1: not to be read now.
static int32_t sl_count(const char *n) {
    int32_t w;
    return !sl_rupee(n) ? pouch_count_of(n) : sinv_rupee_now(&w) ? w : -1;
}
// Our wallet moved by a rupee of this register: not a chest's or a quest's gain (gate.inc).
static void sl_wallet_moved(int32_t d) {
    if (acq.open && acq.rupees >= d) acq.rupees -= d;
    else wallet_moved(d);
}

// ---- the register's file, beside the save it belongs to (written by a thread of its own: no wait in the game)
// The lock is held while the disk works: the game never waits for it (rc.5 tests, 2027-01-02: every save begins twice, when it is
// asked and when the pouch is copied, and the second one stood still until the first had reached the disk, 2.1 s once). The
// numbers say which file is the latest: a thread that finds a newer number writes nothing, and the newer one writes after it.
static pthread_mutex_t sl_file_lock = PTHREAD_MUTEX_INITIALIZER;
struct SlFile { char path[720], save[1024], ahead[720]; int slot; unsigned no, ahead_no, then_no; SlThen then; SlBook b; };  // (ahead: the register kept before the save)
static struct SlFile *sl_begun;  // the register as it was when the save now being written was begun
static unsigned sl_file_no[HS_SLOTS], sl_ahead_no;  // (atomic)
static void sl_save_path(char *out, size_t cap, int slot) { snprintf(out, cap, "%s/save_0/%d/game_data.sav", sp_session_save_dir(), slot); }
static uint64_t sl_save_sum(const char *path) {  // 0: no such save
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static _Thread_local unsigned char buf[65536];
    uint64_t h = 0;
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) h = sl_sum(h, buf, n);
    fclose(f);
    return h;
}
_Static_assert(SL_SLOTS == HS_SLOTS, "a register ahead knows every slot");
static void sl_save_times(int64_t at[SL_SLOTS]) {
    for (int i = 0; i < SL_SLOTS; i++) {
        char path[1024];
        struct stat s;
        sl_save_path(path, sizeof path, i);
        at[i] = !stat(path, &s) ? (int64_t)s.st_mtime : 0;
    }
}
// The saves as they were when this one was asked. Looked at by the writing threads, never in the game; the register is written
// again once the game has copied its pouch: the first look counts, the second could come after the save itself.
static pthread_mutex_t sl_then_lock = PTHREAD_MUTEX_INITIALIZER;  // (held for a copy in memory only)
static unsigned sl_then_no, sl_then_got;
static int64_t sl_then_was[SL_SLOTS];
static void sl_then_look(struct SlFile *f) {
    sl_save_times(f->then.was);
    pthread_mutex_lock(&sl_then_lock);
    if (sl_then_got == f->then_no) memcpy(f->then.was, sl_then_was, sizeof sl_then_was);
    else if (sl_then_no == f->then_no) memcpy(sl_then_was, f->then.was, sizeof sl_then_was), sl_then_got = f->then_no;
    pthread_mutex_unlock(&sl_then_lock);
}
static void *sl_ahead_write(void *p) {
    struct SlFile *f = p;
    sl_then_look(f);
    char *t = malloc(SL_TEXT);
    pthread_mutex_lock(&sl_file_lock);
    if (__atomic_load_n(&sl_ahead_no, __ATOMIC_ACQUIRE) == f->ahead_no && !(t && ss_write_file(f->ahead, t, sl_write_ahead(&f->b, &f->then, t, SL_TEXT))))
        LOG("[seamless] loot: the register ahead of this save could NOT be written\n");
    pthread_mutex_unlock(&sl_file_lock);
    free(t), free(f);
    return NULL;
}
static void *sl_file_write(void *p) {
    struct SlFile *f = p;
    char *t = malloc(SL_TEXT);
    uint64_t was = 0;
    bool ok = t != NULL;
    for (int look = 0; ok && look < 2; look++) {  // (looked at again: the save's last bytes may still be on their way)
        if (look) plat_sleep_until_ns(plat_now_ns() + 2000000000ull);
        uint64_t sum = sl_save_sum(f->save);
        pthread_mutex_lock(&sl_file_lock);
        if (ok && sum == was && look) {  // (the one ahead has done its work, unless another save has begun since)
            if (f->ahead[0] && __atomic_load_n(&sl_ahead_no, __ATOMIC_ACQUIRE) == f->ahead_no) remove(f->ahead);
            pthread_mutex_unlock(&sl_file_lock);
            break;
        }
        bool last = __atomic_load_n(&sl_file_no[f->slot], __ATOMIC_ACQUIRE) == f->no;
        if (last) {
            ok = sum && ss_write_file(f->path, t, sl_write(&f->b, sum, t, SL_TEXT));
            if (ok && look && f->ahead[0] && __atomic_load_n(&sl_ahead_no, __ATOMIC_ACQUIRE) == f->ahead_no) remove(f->ahead);
        }
        pthread_mutex_unlock(&sl_file_lock);
        if (!last) break;
        was = sum;
    }
    if (!ok) LOG("[seamless] loot: the register of this save could NOT be written\n");
    free(t), free(f);
    return NULL;
}
static bool st_who(StOwner *o, char *journal, size_t cap);  // (seamless_progress.inc)
// Whose register: the game being played now, in its mode. Not the one co-op last ran with: another may have been loaded alone
// since. (Its id is then read from its file, once per load.)
static struct { bool have; StOwner o; char dir[760]; } sl_game;
static const StOwner *sl_owner(void) {
    int mode = seamless_mode_now();
    if (sl_game.have && sl_game.o.mode == mode && (splay.mode != mode || !splay.id[0] || !strcmp(splay.id, sl_game.o.play))) return &sl_game.o;
    sl_game.have = st_who(&sl_game.o, sl_game.dir, sizeof sl_game.dir);
    char *cut = sl_game.have ? strrchr(sl_game.dir, '/') : NULL;
    if (cut) *cut = 0;
    return sl_game.have ? &sl_game.o : NULL;
}
static bool sl_name(char *out, size_t cap, const char *what) {
    const StOwner *o = sl_owner();
    return o && snprintf(out, cap, "%s/loot-%.8s-%s.txt", sl_game.dir, o->play, what) < (int)cap;
}
static bool sl_path(char *out, size_t cap, int slot) {
    char what[12];
    snprintf(what, sizeof what, "%d", slot);
    return slot >= 0 && slot < HS_SLOTS && sl_name(out, cap, what);
}
static char *sl_text(const char *path) {
    FILE *f = fopen(path, "rb");
    char *t = f ? malloc(SL_TEXT + 1) : NULL;
    if (t) t[fread(t, 1, SL_TEXT, f)] = 0;
    if (f) fclose(f);
    return t;
}
// The register that goes with a save (sl_which): its text (malloc; NULL: none), and the sum to read it with. Lock held.
static char *sl_find_text(int slot, uint64_t *sum, bool *ahead) {
    char path[720], next[720];
    char *t = sl_path(path, sizeof path, slot) ? sl_text(path) : NULL;
    *ahead = false;
    if (t && *sum && sl_of(t) == *sum) return t;
    const StOwner *o = sl_owner();
    char *n = o && sl_name(next, sizeof next, "next") ? sl_text(next) : NULL;
    if (!n) return t;
    const char *why = sl_ahead_refused(n, o->play, o->uid, o->mode, slot, sls.at);
    if (why) LOG("[seamless] loot: a register kept ahead of a save is there, not used for save %d: %s\n", slot, why);
    if (sl_which(t ? sl_of(t) : 0, sl_of(n), *sum, !why) != 1) { free(n); return t; }
    free(t);
    *sum = SL_AHEAD, *ahead = true;
    return n;
}
static void sl_ahead_start(bool again) {  // (sl_begun, in a file before the save is. again: same save, its pouch is copied now)
    sl_begun->ahead[0] = 0;
    pthread_mutex_lock(&sl_then_lock);
    sl_begun->then_no = again && sl_then_no ? sl_then_no : ++sl_then_no;
    pthread_mutex_unlock(&sl_then_lock);
    sl_begun->ahead_no = __atomic_add_fetch(&sl_ahead_no, 1, __ATOMIC_ACQ_REL);
    const StOwner *o = sl_owner();
    if (!o || !sl_name(sl_begun->ahead, sizeof sl_begun->ahead, "next")) { sl_begun->ahead[0] = 0; return; }
    SlThen *a = &sl_begun->then;
    *a = (SlThen){.mode = o->mode, .begun = (int64_t)time(NULL)};
    snprintf(a->play, sizeof a->play, "%s", o->play), snprintf(a->uid, sizeof a->uid, "%s", o->uid);
    struct SlFile *f = malloc(sizeof *f);
    pthread_t t;
    if (!f) return;
    *f = *sl_begun;
    if (pthread_create(&t, NULL, sl_ahead_write, f)) sl_ahead_write(f);
    else pthread_detach(t);
}
static void sl_save_begin(void) {  // (hostsave.inc: the game starts a save: what is taken from here on is not in it)
    free(sl_begun), sl_begun = NULL;
    sls.late_begun = sl_on() && sls.file_slot >= 0;
    if (!sl_on() || sls.file_slot >= 0 || !(sl_begun = malloc(sizeof *sl_begun))) return;
    sl_begun->b = sl;
    uint64_t now = plat_now_ns();
    for (int i = 0; i < SL_PAID; i++)
        if (!sl.paid[i].cut && now - sl.paid[i].ns > SL_SAME_NS) sl_begun->b.paid[i].ns = 0;  // (nobody can still tell of the same one)
    sl_ahead_start(hsv.kind != 0);
}
static void sl_file_start(struct SlFile *f, int slot) {  // (f is the thread's from here on)
    if (!sl_path(f->path, sizeof f->path, slot)) { free(f); return; }
    sl_save_path(f->save, sizeof f->save, slot);
    f->slot = slot, f->no = __atomic_add_fetch(&sl_file_no[slot], 1, __ATOMIC_ACQ_REL);
    pthread_t t;
    if (pthread_create(&t, NULL, sl_file_write, f)) sl_file_write(f);
    else pthread_detach(t);
}
// The game often saves in the seconds after a load: our register is not read yet, or the partners have not told theirs. That
// save would stay for ever without what it had (nothing taken since would come back with it): its register is kept, takes what
// they tell of before it, and is written once they have told all.
static struct SlFile *sl_late;
static void sl_late_start(int slot) {
    free(sl_late), sl_late = NULL;
    struct SlFile *f = malloc(sizeof *f);
    if (!f) return;
    f->b = sl, f->ahead[0] = 0;
    if (sl.unsure && (sl_late = malloc(sizeof *sl_late))) sl_late->b = sl, sl_late->slot = slot, sl_late->ahead[0] = 0;
    sl_file_start(f, slot);
}
static void sl_late_told(void) {
    struct SlFile *f = sl_late;
    if (!f) return;
    sl_late = NULL, f->b.unsure = false;
    LOG("[seamless] loot: the register of save %d, written before the partners had told: complete now (%d records)\n", f->slot, f->b.n);
    sl_file_start(f, f->slot);
}
static void sl_solo_saved(int slot);
static void sl_saved(int slot) {  // (hostsave.inc: it is written)
    struct SlFile *f = sl_begun;
    sl_begun = NULL;
    bool late = sls.late_begun;
    sls.late_begun = false;
    if (!f) {
        if (late && slot >= 0 && slot < HS_SLOTS) {
            if (sls.file_slot >= 0) sls.late_slot = slot + 1;
            else sl_late_start(slot);
        } else if (!late) sl_solo_saved(slot);  // (begun before co-op was on)
        return;
    }
    free(sl_late), sl_late = NULL;
    if (f->b.unsure && sl.unsure && (sl_late = malloc(sizeof *sl_late))) sl_late->b = f->b, sl_late->slot = slot, sl_late->ahead[0] = 0;
    sl_file_start(f, slot);
}
// (seamless_trade_give.inc) The game saved with co-op off. Nothing is given then, and nothing we were owed may be lost: the
// register of the save we play goes with the new one, whatever its slot.
static struct SlFile *sl_solo_book(void) {  // (malloc; NULL: none)
    struct SlFile *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    if (sls.file_slot < 0) f->b = sl;  // (it was read: co-op ran in this game)
    else {
        bool ahead = false;
        if (!sls.solo && sls.file_slot < HS_SLOTS) {  // (kept: that save may be the next one written over)
            sls.solo_sum = sls.save;
            pthread_mutex_lock(&sl_file_lock);
            sls.solo = sl_find_text(sls.file_slot, &sls.solo_sum, &ahead);
            pthread_mutex_unlock(&sl_file_lock);
        }
        f->b.unsure = true;
        if (!sls.solo || sl_read(&f->b, sls.solo, sls.solo_sum) < 0) { free(f); return NULL; }
        struct SlFile *own = ahead ? malloc(sizeof *own) : NULL;  // (only kept ahead of it: that file is about to be this save's)
        if (own) own->b = f->b, own->ahead[0] = 0, sl_file_start(own, sls.file_slot);
    }
    return f;
}
// The game starts a save with co-op off (seamless_crashbag.inc: cb_idle): as with co-op, its register is there before it is.
static void sl_solo_begin(void) {
    free(sl_begun), sl_begun = NULL, sls.late_begun = false;
    if (sl_on() && (sl_begun = sl_solo_book())) sl_ahead_start(false);
}
static void sl_solo_saved(int slot) {
    if (!sl_on() || slot < 0 || slot >= HS_SLOTS) return;
    struct SlFile *f = sl_begun ? sl_begun : sl_solo_book();  // (begun: the register of when it was, co-op may have run since)
    sl_begun = NULL;
    if (!f) return;
    LOG("[seamless] loot: saved alone in slot %d: its register comes with it (%d records)\n", slot, f->b.n);
    sl_file_start(f, slot);
}
static void sl_forget(void) { memset(&sl, 0, sizeof sl), sl.unsure = true; }
static void sl_loaded(int slot) {  // (hostsave.inc: this save is being loaded; seamless_deathbag.inc: with co-op off too)
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_watch, 0, sizeof sl_watch);
    free(sl_begun), sl_begun = NULL;
    free(sl_late), sl_late = NULL, sls.late_begun = false, sls.late_slot = 0;
    free(sls.solo), sls.solo = NULL;
    sl_game.have = false;
    if (revive.pending && dbag.have) return;  // (after a death the bag is given back as it was: so is the register)
    sls.purse_known = false;
    sl_forget();
    sls.file_slot = slot >= 0 && slot < HS_SLOTS ? slot : HS_SLOTS, sls.send_i = -1, sls.save = 0;
    if (slot >= 0 && slot < HS_SLOTS) {
        char path[1024];
        sl_save_path(path, sizeof path, slot);
        sls.save = sl_save_sum(path);
        sl_save_times(sls.at);
    }
    memset(sl_foe, 0, sizeof sl_foe);
}
static void sl_ask(void) { sls.ask = true, sls.ask_no = arc4random() | 1u; }
static char *cb_register(uint64_t *sum);  // (seamless_crashbag.inc)
static void sl_file_frame(void) {
    if (sls.file_slot < 0 || !sj_restore_checked() || !splay.id[0]) return;
    int slot = sls.file_slot, n = -2;
    if (pthread_mutex_trylock(&sl_file_lock)) return;  // (a register is being written: the next frame)
    sls.file_slot = -1;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) if (sls.asked[p]) sls.send_i = 0;  // (asked while we were loading)
    bool ahead = false;
    if (slot < HS_SLOTS) {
        uint64_t sum = sls.solo ? sls.solo_sum : sls.save;
        char *t = sls.solo;
        sls.solo = NULL;
        char *then = cb_register(&sum);  // (a crash: the pouch is that of a moment after this save, so is the register)
        if (then) free(t), t = then;
        if (!t) t = sl_find_text(slot, &sum, &ahead);
        if (t) n = sl_read(&sl, t, sum);
        free(t);
    }
    pthread_mutex_unlock(&sl_file_lock);
    if (ahead && n >= 0) {
        LOG("[seamless] loot: the game stopped before the register of save %d was written: the one kept ahead of it serves\n", slot);
        if (!sls.late_slot) sls.late_slot = slot + 1;
    }
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) if (sls.players >> p & 1) sls.back_ns[p] = plat_now_ns();
    sl_ask();
    if (sls.late_slot) sl_late_start(sls.late_slot - 1), sls.late_slot = 0;
    LOG("[seamless] loot: register of save %d: %s, %d records%s\n", slot, n == -2 ? "none yet" : n < 0 ? "damaged, not used" : n ? "read" :
        "of another save: what it says was taken is kept, nothing owed", sl.n, sl.unsure ? " (the partners' older ones are only noted)" : "");
}

// ---- the network
static bool sl_send(const SlRec *r, int flags) {
    SlWire w = {.foe = r->foe, .life = r->life, .ord = r->ord, .kind = sl_twin_marked(r) ? 0 : r->kind,
                .flags = (uint8_t)(flags | (r->alive ? SLF_ALIVE : 0) | (sl_twin_marked(r) ? SLF_TWIN : 0)),
                .count = (int16_t)r->count, .value = r->value, .mod = r->mod, .modval = r->modval};
    memcpy(w.who, r->who, sizeof w.who);
    memcpy(w.name, r->name, sizeof w.name);
    return coop_net_send_event(COOP_EV_SEAMLESS_LOOT, &w, sizeof w);
}
static void sl_remove(Cpu *c, struct SlInst *in, const char *why) {
    if (in->done || in->held) return;
    bool del = despawn_now(c, in->actor, ACTOR_DELETE_REASON);
    LOG("[seamless] loot: %s #%d of %u on our ground: %s: %s\n", in->name, in->ord, in->foe, why, del ? "removed" : "could NOT be removed");
    in->done = true;
}
// Who may be taking the same things without either of us hearing of it.
static uint32_t sl_away(void) { return sls.met ? sls.met & ~coop_net_players(3.0) : ~0u; }
// The rupees beside us wait for our wallet to move: what moved it otherwise is taken out of that.
static void sl_purse_frame(uint64_t now) {
    int32_t has;
    if (!sinv_rupee_now(&has)) return;
    int32_t by_mod = sinv_rupee_by_mod - sls.purse_mod, near = 0;
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].near_ns && now - sl_inst[i].near_ns < 2000000000ull) near += sl_rupee(sl_inst[i].name);
    int32_t fold = sls.purse_known ? sl_purse_fold(has - sls.purse, by_mod, near) : 0;
    sls.purse = has, sls.purse_mod = sinv_rupee_by_mod, sls.purse_known = true;
    for (int i = 0; fold && i < SL_INST; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].base >= 0 && sl_rupee(sl_inst[i].name)) sl_inst[i].base += fold;
}
// One of these came into our bag: the others of that name wait for their own.
static void sl_others_wait(const struct SlInst *in, int kind, int32_t gave) {
    bool arrow = sl_is_arrow(in->name);
    for (int j = 0; j < SL_INST; j++) {
        struct SlInst *o = &sl_inst[j];
        if (o == in || !o->actor || o->done) continue;
        if (arrow) { if (kind && sl_is_arrow(o->name)) o->arrows[kind - 1] += gave; }
        else if (sl_rupee(in->name)) { if (sl_rupee(o->name)) o->base += sl_rupee(in->name); }
        else if (!strcmp(o->name, in->name)) o->base += gave;
    }
}
// How much of it (of that arrow) came into our bag since it was last sure to be none of this very thing.
static int32_t sl_gain(const struct SlInst *in, int kind) {
    int32_t has = kind ? pouch_count_of(sl_arrow[kind - 1]) : sl_count(in->name), was = kind ? in->arrows[kind - 1] : in->base;
    int32_t worth = sl_rupee(in->name) ? sl_rupee(in->name) : 1;
    return was >= 0 && has - was >= worth ? has - was : 0;
}
// A partner's record names a thing of our world: it goes from the ground, and the record is given. But we may be taking it
// ourselves right now (the bag moves a moment before its actor goes, or after): the record then waits for sl_things_frame.
static void sl_partner_took(Cpu *c, struct SlInst *in, const SlRec *r) {
    uint64_t now = plat_now_ns();
    sl_purse_frame(now);
    uint64_t u = in_guest(in->actor) ? LD64(in->actor + PROC_UNIT) : 0;
    bool alive = in_guest(u) && LD32(u + UNIT_ID) == in->id && LD64(u + UNIT_ACTOR) == in->actor && LD8(in->actor + PROC_STATE) != 3;
    bool by = !in->held && in->near_ns && now - in->near_ns < 1000000000ull;
    if (!by || (alive && !sl_gain(in, r->kind))) { sl_remove(c, in, "a partner took it for both"); return; }
    in->claimed = true, in->claim_ns = now, in->cfoe = r->foe, in->clife = r->life, in->cord = r->ord, in->ckind = r->kind;
}
static bool sl_claimed(const SlRec *r) {
    for (int i = 0; i < SL_INST; i++) {
        const struct SlInst *in = &sl_inst[i];
        if (in->claimed && in->actor && !in->done && in->cfoe == r->foe && in->clife == r->life && in->cord == r->ord && !strcmp(in->name, r->name)) return true;
    }
    return false;
}
// A partner took a loose rupee: is it one we were paid for, or have here?
static void sl_loose_ev(Cpu *c, const SlRec *r, int origin) {
    uint64_t now = plat_now_ns();
    if (sl_paid_same(sl.paid, r, origin, now)) {
        int k = sl_find(&sl, r->foe, r->life, r->name, r->ord);
        if (k >= 0) sl.r[k].state = SL_KNOWN, sl_twin_mark(&sl, r, true);
        LOG("[seamless] loot: loose %s: the one of that place we have already: not paid twice\n", r->name);
        return;
    }
    bool here = false;
    for (int i = 0; i < SL_INST && !here; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].loose && sl_twin(r, sl_inst[i].name, sl_inst[i].pos, sls.area))
            here = true, sl_partner_took(c, &sl_inst[i], r);
    float p[3];
    sl_where(r, p);
    sl_paid_put(sl.paid, r->name, p, r->modval >> 16, origin, r->ord, here, proc_id_max(), sl_away(), now);
}
static void loot_ev(Cpu *c, const uint8_t *data, int len, int origin) {
    SlWire w;
    if (len != (int)sizeof w || !sl_on() || !sid_trusted(origin)) return;
    memcpy(&w, data, sizeof w);
    if (w.flags & SLF_ASK) {  // (somebody's save was just loaded: one of us answers for all)
        uint32_t others = coop_net_players(5.0) & ~(1u << (origin & 7)) & ~1u;
        int me = coop_net_my_id();
        if (coop_net_is_host() || (origin == 0 && !(others & ((1u << me) - 1)))) sls.send_i = 0, sls.asked[origin & 7] = w.modval;
        return;
    }
    if (w.flags & SLF_END) {
        if (sl.unsure && sls.file_slot < 0 && w.modval && w.modval == sls.ask_no) {
            sl.unsure = false;
            if (sl_begun) sl_begun->b.unsure = false;  // (a save is being written: it has all they told, below)
            sl_late_told();
            LOG("[seamless] loot: player %d told all they have: from now on what we lack is given\n", origin);
        }
        return;
    }
    bool again = w.flags & SLF_AGAIN;
    if (again && sls.file_slot >= 0) return;  // (we do not know yet what our save has: we ask for them once we do)
    SlRec r = {.foe = w.foe, .life = w.life, .ord = w.ord, .kind = w.kind, .alive = w.flags & SLF_ALIVE, .count = w.count, .value = w.value,
               .mod = w.mod, .modval = w.modval};
    memcpy(r.who, w.who, sizeof r.who);
    memcpy(r.name, w.name, sizeof r.name);
    struct WBonus wb = {.kind = r.mod, .value = (int32_t)r.modval};
    if (!memchr(r.name, 0, sizeof r.name) || r.ord == SL_OURS || !sl_thing(r.name) || (r.kind && !sl_is_arrow(r.name)) ||
        (!sl_rupee(r.name) && (r.mod || r.modval) && !wb_ok(&wb))) return;
    bool twin = w.flags & SLF_TWIN && r.mod && sl_rupee(r.name);
    // what they had before that save (written already, or being written now); one we have since is not in it
    SlBook *before[2] = {sl_late ? &sl_late->b : NULL, sl_begun && sl_begun->b.unsure ? &sl_begun->b : NULL};
    for (int i = 0; i < 2; i++) {
        if (!again || !before[i]) continue;
        int k = sl_find(&sl, r.foe, r.life, r.name, r.ord);
        if (k < 0 || sl.r[k].state == SL_KNOWN) sl_take(before[i], &r, twin ? 0 : sl_tag(sid.uid), true), sl_twin_mark(before[i], &r, twin);
    }
    int got = sl_take(&sl, &r, twin ? 0 : sl_tag(sid.uid), again);
    if (got) sl_twin_mark(&sl, &r, twin);
    if (!got) return;
    LOG("[seamless] loot: player %d took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", origin, r.name, r.count, r.ord,
        r.foe, r.life, r.value, r.mod, r.modval, got == 1 ? "ours to get too" : sl.unsure && again ? "older than what we know of our bag: noted" : "from before we came");
    if (got != 1) return;
    if (r.mod && sl_rupee(r.name)) {
        sl_loose_ev(c, &r, origin);
        return;
    }
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && !sl_inst[i].done && sl_inst[i].foe == r.foe && sl_inst[i].life == r.life && sl_inst[i].ord == r.ord &&
            !strcmp(sl_inst[i].name, r.name)) sl_partner_took(c, &sl_inst[i], &r);
}
static void sl_net_frame(uint64_t now) {
    uint32_t players = coop_net_players(3.0);
    if (now >= sls.team_ns) {  // everybody met in this game (kept with the register)
        sls.team_ns = now + 1000000000ull;
        uint32_t here[COOP_MAX_PLAYERS] = {sl_tag(sid.uid)};
        _Static_assert(COOP_MAX_PLAYERS == SL_WHO, "a record names every player");
        for (int p = 0, k = 1; p < COOP_MAX_PLAYERS && k < SL_WHO; p++)
            if (p != coop_net_my_id() && players >> p & 1 && sid_known(p) && sid_trusted(p)) here[k++] = sl_tag(sid_uid_of(p));
        for (int k = 0; k < SL_WHO; k++) sl_met(&sl, here[k], here);
    }
    if (players & ~sls.players && (coop_net_is_host() || !sls.players)) {
        sls.send_i = 0;
        if (coop_net_is_host()) sl_ask();  // (it may be our line that was down: they took things meanwhile)
        LOG("[seamless] loot: a player appeared (%x -> %x): sending our %d records\n", sls.players, players, sl.n);
    }
    uint32_t back = 0;
    sls.met |= players;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (players & ~sls.players & 1u << p) sls.back_ns[p] = now;
        if (!(players >> p & 1)) sls.back_ns[p] = 0;
        else if (sls.back_ns[p] && now - sls.back_ns[p] > SL_BACK_NS) back |= 1u << p, sls.back_ns[p] = 0;
    }
    uint32_t lost = sls.players & ~players;
    if (lost || back) sl_paid_cut(sl.paid, lost, now > 10000000000ull ? now - 10000000000ull : 0, back);  // (3 s unheard, and what was on its way)
    sls.players = players;
    if (!players || sls.file_slot >= 0) return;
    if (sl.unsure && !sls.ask && now - sls.ask_ns > 60000000000ull) sls.ask = true;  // (whoever answered left before the end)
    if (sls.ask) {
        if (!sls.ask_no) sl_ask();
        SlRec q = {.foe = 1, .modval = sls.ask_no};
        if (sl_send(&q, SLF_ASK)) sls.ask = false, sls.ask_ns = now;
    }
    for (int k = 0; k < SL_SEND_PER_FRAME && sls.send_i >= 0; k++) {
        if (sls.send_i >= sl.n) {
            for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
                SlRec e = {.foe = 1, .modval = sls.asked[p]};
                if (!e.modval) continue;
                if (!sl_send(&e, SLF_END)) return;
                sls.asked[p] = 0;
            }
            sls.send_i = -1;
            break;
        }
        const SlRec *r = &sl.r[sls.send_i];  // (a loose rupee two of us took: the other record is the one that pays)
        if (r->ord != SL_OURS && !sl_send(r, SLF_AGAIN)) break;
        sls.send_i++;
    }
}

// ---- our bag
static bool sl_give(Cpu *c, const SlRec *r) {
    if (sl_rupee(r->name)) {
        int32_t before, after = -1;
        if (coop_save_busy() || !sinv_rupee_now(&before) || before < 0) return false;
        sinv_rupee_set(c, before + sl_rupee(r->name), &after);  // (a full wallet stays full, as in the game)
        if (after > before) sl_wallet_moved(after - before);
        LOG("[seamless] loot: our wallet %d -> %d\n", (int)before, (int)after);
        return after > before || before >= 999999;
    }
    if (strncmp(r->name, "Weapon_", 7)) {
        const char *item = r->kind ? sl_arrow[r->kind - 1] : drop_pouch_name(r->name);
        int32_t have = pouch_count_of(item);
        if (have < 0 || have + r->count > 999) return false;
        int32_t got = sinv_pouch_add(c, item, r->count, NULL, 0);
        sinv_sync_other_baselines(item, pouch_count_of(item));
        return got > 0;
    }
    const GameItem *it = items_by_actor(r->name);
    StTrade t = {.type = !strncmp(r->name, "Weapon_Bow_", 11) ? 1 : !strncmp(r->name, "Weapon_Shield_", 14) ? 3 : 0,
                 .count = 1, .value = r->value > 0 ? r->value : it ? it->value : 0, .mod = r->mod, .modval = r->modval};
    snprintf(t.item, sizeof t.item, "%s", r->name);
    return st_put(c, &t);
}
static void sl_give_frame(Cpu *c, uint64_t now) {
    if (now < sls.next_ns || sls.file_slot >= 0 || !sj_free() || sp_busy() || spawn_hold()) return;
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr) || !in_guest(mgr + 0x44800)) return;
    for (int i = 0; i < sl.n; i++) {
        SlRec *r = &sl.r[i];
        if (r->state != SL_PENDING || (sl_rupee(r->name) && !sl_money_on()) || sl_claimed(r)) continue;
        const char *item = r->kind ? sl_arrow[r->kind - 1] : drop_pouch_name(r->name);
        if (!sl_give(c, r)) {  // (no room: the next one may fit; all of them again in a while)
            if (sl_rupee(r->name)) continue;  // (the game is saving: the next frame)
            if (now > sls.full_ns) {
                sls.full_ns = now + 60000000000ull;
                if (strncmp(r->name, "Weapon_", 7))
                    inv_say(now, SAY("Fais de la place : %s t'attend.", "Make room: %s is waiting for you."), st_label(item));
                LOG("[seamless] loot: no room for %s (#%d of %u): it waits\n", r->name, r->ord, r->foe);
            }
            sls.next_ns = now + SL_ROOM_NS;
            continue;
        }
        r->state = SL_HAVE;
        dbag_soon();
        for (int k = 0; k < SL_INST; k++)
            if (sl_inst[k].actor && !sl_inst[k].done) {
                if (sl_rupee(r->name)) break;  // (sl_purse_frame sees to it)
                if (r->kind && sl_is_arrow(sl_inst[k].name)) sl_inst[k].arrows[r->kind - 1] += r->count;
                else if (!r->kind && !strcmp(sl_inst[k].name, r->name)) sl_inst[k].base += r->count;
            }
        LOG("[seamless] loot: %s x%d (#%d of %u, durability %d, bonus %x/%u) is in our bag\n", r->name, r->count, r->ord, r->foe, r->value,
            r->mod, r->modval);
        if (pickup_toast_on() && getdemo_mode() >= 0) getdemo_push_mode(item, 0);
        sls.next_ns = now + 100000000ull;
        return;
    }
}

// (gate.inc) A chest's or a gift's weapon that did not fit in our bag. It used to be put on the ground, without its bonus, and
// was lost once we were far from it: it waits in the register, beside our save, until there is room.
static bool sl_owe(const char *name, const struct WBonus *b) {
    if (!sl_on() || pouch_count_of(name) < 0) return false;
    SlRec r = {.foe = (uint32_t)(plat_now_ns() / 1000) | 1u, .life = 1, .ord = SL_OURS, .state = SL_PENDING, .count = 1, .who = {sl_tag(sid.uid)}};
    if (b) r.mod = b->kind, r.modval = (uint32_t)b->value,
           r.value = b->life > 0 && b->life <= 1000000 ? b->life : 0;
    snprintf(r.name, sizeof r.name, "%s", name);
    if (!sl_ok(&r)) return false;
    while (sl_find(&sl, r.foe, 1, r.name, SL_OURS) >= 0) r.foe += 2;
    sl_put(&sl, &r);
    LOG("[seamless] loot: %s (bonus %x/%u) did not fit in our bag: it waits for room\n", name, r.mod, r.modval);
    return true;
}

// ---- our world
static struct SlInst *sl_inst_of(uint64_t a, uint32_t id) {
    for (int i = 0; i < SL_INST; i++) if (sl_inst[i].actor == a && sl_inst[i].id == id) return &sl_inst[i];
    return NULL;
}
static struct SlInst *sl_inst_add(Cpu *c, uint64_t a, const char *name, uint32_t foe, uint8_t life, bool held) {
    uint32_t id = LD32(a + PROC_ID);
    struct SlInst *in = sl_inst_of(a, id);
    if (in) return in;
    int ord = 0;
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor && sl_inst[i].foe == foe && sl_inst[i].life == life && !strcmp(sl_inst[i].name, name) && sl_inst[i].ord >= ord)
            ord = sl_inst[i].ord + 1;
    int k = sl_inst_next;
    for (int n = 0; n < SL_INST && sl_inst[k].actor && !sl_inst[k].done; n++) k = (k + 1) % SL_INST;
    sl_inst_next = (k + 1) % SL_INST;
    in = &sl_inst[k];
    *in = (struct SlInst){.actor = a, .id = id, .foe = foe, .life = life, .ord = (uint8_t)ord, .held = held};
    snprintf(in->name, sizeof in->name, "%s", name);
    drop_read_pos(a, in->pos);
    if (sl_is_arrow(name)) for (int j = 0; j < 6; j++) in->arrows[j] = pouch_count_of(sl_arrow[j]);
    else in->base = sl_count(name);
    LOG("[seamless] loot: enemy %u (life %d) %s %s #%d\n", foe, life, held ? "holds" : "left", name, ord);
    int r = sl_find(&sl, foe, life, name, ord);
    if (r >= 0 && sl.r[r].state != SL_KNOWN) sl_remove(c, in, "we have it already");
    return in;
}
static struct SlFoe *sl_foe_of(uint32_t hash) {
    for (int i = 0; i < SL_FOES; i++) if (sl_foe[i].hash == hash) return &sl_foe[i];
    struct SlFoe *f = &sl_foe[sl_foe_next++ % SL_FOES];
    *f = (struct SlFoe){.hash = hash};
    return f;
}
static bool sl_big(const char *n) {
    return !strncmp(n, "Enemy_Giant", 11) || !strncmp(n, "Enemy_Golem", 11) || !strncmp(n, "Enemy_Lynel", 11) ||
           !strncmp(n, "Enemy_Sandworm", 14) || !strncmp(n, "Enemy_Guardian", 14);
}
static void sl_foes_frame(Cpu *c, bool hands) {
    for (int i = 0; i < enemy_count; i++) {
        struct Enemy *e = &enemies[i];
        if (!e->actor || !e->unit_id || !e->hash) continue;
        int32_t hp = (int32_t)LD32(e->actor + ENEMY_LIFE);
        struct SlFoe *f = sl_foe_of(e->hash);
        if (f->actor != e->actor || f->id != e->unit_id) {  // set up here (again)
            // known dead, or what the game leaves of one it has already killed (life 1): it has no second loot
            f->ghost = sk_has(e->hash) || (f->dead && hp <= 1);
            int life = f->life && f->ghost ? f->life : sl_life(&sl, e->hash);  // (a partner may have seen its last one end, not we)
            if (life > f->life) f->life = (uint8_t)life;
            for (int k = 0; k < SL_INST; k++)
                if (sl_inst[k].foe == e->hash && sl_inst[k].held) sl_inst[k].actor = 0;  // (its things were set up with it)
            f->actor = e->actor, f->id = e->unit_id, f->hp = hp, f->dead = f->dead && f->ghost;
        }
        if (hands && hp > 0 && !f->ghost)
            for (int k = 0; k < EW_SLOTS; k++) {
                char gn[32];
                uint64_t w = ew_weapon(e->actor, k, gn, sizeof gn);
                if (!w || drop_by_actor(w) || sl_dropped(LD32(w + PROC_ID)) || !sl_name_ok(gn)) continue;
                uint32_t placed = actor_hash(c, w);  // (its own weapons bear the enemy's; one off a stand is the world's: shares)
                if (placed && placed != e->hash) continue;
                sl_inst_add(c, w, gn, e->hash, f->life, true);
            }
        bool died = hp <= 0 && f->hp > 0;
        f->hp = hp;
        if (!died || f->dead) continue;
        f->dead = true;
        if (!f->ghost && sl_died(&sl, e->hash, f->life) && coop_net_players(5.0))  // (the others may not have seen it fall)
            for (int i2 = 0; i2 < sl.n; i2++) if (sl.r[i2].foe == e->hash && sl.r[i2].life == f->life) sl_send(&sl.r[i2], SLF_AGAIN);
        int k = 0;
        while (k < SL_WATCHES && sl_watch[k].used) k++;
        if (k == SL_WATCHES) { LOG("[seamless] loot: %d deaths followed already: %u's loot is not shared\n", k, e->hash); continue; }
        sl_watch[k] = (struct SlWatch){.used = true, .actor = e->actor, .id = e->unit_id, .id_max = proc_id_max(), .foe = e->hash,
                                       .life = f->life, .ghost = f->ghost, .dead_ns = sls.clock, .big = sl_big(e->name)};
        drop_read_pos(e->actor, sl_watch[k].pos);
    }
}
static bool sl_seen_foe(Cpu *c, uint64_t a, const char *name) {
    uint32_t id = LD32(a + PROC_ID);
    if (!sl_thing(name) || drop_by_actor(a) || a == local_held() || sl_dropped(id) || sl_inst_of(a, id)) return true;
    bool weapon = !strncmp(name, "Weapon_", 7);
    for (int k = 0; k < SL_WATCHES; k++) {
        struct SlWatch *w = &sl_watch[k];
        if (!w->used) continue;
        bool gear = weapon && id > w->id && id - w->id <= LOOT_GEAR_IDS;
        if (!gear && id <= w->id_max) continue;
        float p[3];
        if (actor_dist(a, w->pos, p) > (gear ? LOOT_WEAPON_M : w->big ? 9.0f : LOOT_NEAR_M)) continue;
        uint32_t placed = actor_hash(c, a);
        if (placed && !(gear && placed == w->foe)) continue;
        if (weapon && (drop_bone_dist(p) < GEAR_NEAR_M || !loot_resting(a, id, p, sls.clock))) return true;
        if (w->ghost) {
            bool del = despawn_now(c, a, ACTOR_DELETE_REASON);
            LOG("[seamless] loot: enemy %u was dead already, its second %s: %s\n", w->foe, name, del ? "removed" : "could NOT be removed");
        } else sl_inst_add(c, a, name, w->foe, w->life, false);
        return true;
    }
    return false;
}
static void sl_seen(Cpu *c, uint64_t a, const char *name, void *ctx) {
    float p[3];
    if (sl_seen_foe(c, a, name) || !sl_rupee(name) || actor_dist(a, ctx, p) > 12.0f || actor_hash(c, a)) return;
    if (sl_paid_copy(sl.paid, name, p, sls.area, LD32(a + PROC_ID), plat_now_ns())) {
        bool del = despawn_now(c, a, ACTOR_DELETE_REASON);
        LOG("[seamless] loot: loose %s here is the one a partner took for both: %s\n", name, del ? "removed" : "could NOT be removed");
        if (del) return;
    }
    struct SlInst *in = sl_inst_add(c, a, name, arc4random() | 1u, 1, false);  // (one the map placed has a number: its flag shares it)
    in->loose = true;
}
static void sl_taken(struct SlInst *in, int kind, int32_t gave) {
    in->done = true;
    SlRec r = {.foe = in->foe, .life = in->life, .ord = in->ord, .kind = (uint8_t)kind, .count = gave, .alive = !in->loose && !sl_foe_of(in->foe)->dead};
    snprintf(r.name, sizeof r.name, "%s", in->name);
    if (!strncmp(in->name, "Weapon_", 7)) {
        r.count = 1, r.value = in->value > 0 && in->value <= 1000000 ? in->value : 0;
        if (in->wb.kind) r.mod = in->wb.kind, r.modval = (uint32_t)in->wb.value;
    }
    memcpy(r.who, sl.team, sizeof r.who);
    if (sl_rupee(in->name)) sl_wallet_moved(sl_rupee(in->name));
    if (in->loose) {
        uint64_t now = plat_now_ns();
        int me = coop_net_my_id(), ord = sl_paid_ord(sl.paid, in->name, in->pos, sls.area, now);
        r.ord = (uint8_t)(ord > 99 ? 99 : ord);
        sl_place(&r, in->pos, sls.area);
        sl_paid_put(sl.paid, in->name, in->pos, sls.area, me >= 0 ? me & 31 : 31, r.ord, true, 0, sl_away(), now);
    }
    bool fresh = sl_mine(&sl, &r);
    LOG("[seamless] loot: we took %s x%d (#%d of %u, life %d; durability %d, bonus %x/%u): %s\n", r.name, r.count, r.ord, r.foe, r.life,
        r.value, r.mod, r.modval, fresh ? "every player gets it" : "the others have it already");
    if (fresh && coop_net_players(5.0)) sl_send(&r, 0);
}
static void sl_things_frame(Cpu *c, uint64_t now, bool hands) {
    float me[3];
    drop_me(me);
    for (int i = 0; i < SL_INST; i++) {
        struct SlInst *in = &sl_inst[i];
        if (!in->actor || in->done) continue;
        uint64_t u = in_guest(in->actor) ? LD64(in->actor + PROC_UNIT) : 0;
        bool alive = in_guest(u) && LD32(u + UNIT_ID) == in->id && LD64(u + UNIT_ACTOR) == in->actor && LD8(in->actor + PROC_STATE) != 3;
        if (alive) drop_read_pos(in->actor, in->pos);
        float d = dist3(me, in->pos);
        if (in->held && alive) {
            if (!hands || ew_held(in->actor)) continue;
            in->held = false, in->base = sl_count(in->name);  // (out of its hands: knocked down, or the enemy fell)
            int r = sl_find(&sl, in->foe, in->life, in->name, in->ord);
            if (r >= 0 && sl.r[r].state != SL_KNOWN) { sl_remove(c, in, "a partner took it for both while the enemy held it here"); continue; }
        }
        bool weapon = !strncmp(in->name, "Weapon_", 7), arrow = sl_is_arrow(in->name);
        if (alive && weapon) {
            in->value = (int32_t)LD32(in->actor + DROP_LIFE_OFS);
            if (!wb_actor_get(in->actor, in->name, &in->wb)) in->wb = (struct WBonus){0};
        }
        if (alive && drop_by_actor(in->actor)) { in->done = true; continue; }  // (a player's own now)
        // (2026-12-31: what a player takes at a run, or behind the "first one" card, goes from the world a moment after
        // it is in the bag: by then we may be 4 m on. We were by it a second ago: that still counts)
        if (alive && d <= 3.0f) in->near_ns = now;
        bool by = in->near_ns && now - in->near_ns < 1000000000ull;
        if (d > 4.0f && !by) {
            if (!alive) in->done = true;
            else if (in->claimed) sl_remove(c, in, "a partner took it for both"), in->done = true;
            continue;
        }
        if (in->claimed && alive && (!sl_gain(in, in->ckind) || now - in->claim_ns > 30000000000ull)) {  // (what came was another one)
            sl_remove(c, in, "a partner took it for both"), in->done = true;
            continue;
        }
        bool gone = !alive || (weapon && drop_bone_dist(in->pos) < GEAR_NEAR_M);
        int kind = 0;
        int32_t gave = 0;
        for (int k = 0; arrow && k < 6; k++) {
            int32_t has = pouch_count_of(sl_arrow[k]);
            if (gone && has > in->arrows[k] && !gave) kind = k + 1, gave = has - in->arrows[k];
            if (has < in->arrows[k] || !by) in->arrows[k] = has;
        }
        if (!arrow) {
            int32_t has = sl_count(in->name), worth = sl_rupee(in->name);
            if (gone && has > in->base && in->base >= 0 && has - in->base >= worth) gave = has - in->base;
            else if (has < in->base || !by) in->base = has;  // (near it, what comes in may be this very thing)
        }
        if (gave > 0) {
            if (!arrow && gave > 1) gave = 1;
            sl_others_wait(in, kind, gave);  // (the next one of that name counts its own)
            int k = in->claimed ? sl_find(&sl, in->cfoe, in->clife, in->name, in->cord) : -1;
            if (k >= 0 && sl.r[k].state == SL_PENDING) {
                in->done = true, sl.r[k].state = SL_HAVE;
                if (sl_rupee(in->name)) sl_wallet_moved(sl_rupee(in->name));
                LOG("[seamless] loot: %s #%d of %u: just taken by us too: not given twice\n", in->name, in->ord, in->foe);
            } else sl_taken(in, kind, gave > 99 ? 99 : gave);
        } else if (!alive) {  // (the bag may change a moment later)
            if (!in->gone_ns) in->gone_ns = now;
            if (now - in->gone_ns > 1000000000ull) {
                in->done = true;
                if (by || d < 3.0f)
                    LOG("[seamless] loot: %s #%d of %u went beside us (%.1f m), not into our bag (has %d, had %d)\n", in->name, in->ord,
                        in->foe, d, (int)sl_count(in->name), (int)in->base);
            }
        } else in->gone_ns = 0;
    }
}
static char sl_owe_name[48];  // (dev: `coop loot owe <weapon>`, as a partner's chest when our bag is full)
static int sl_owe_dev;
static void sl_frame(Cpu *c, uint64_t now) {
    if (!sl_on()) return;
    sl_file_frame();
    if (__atomic_exchange_n(&sl_owe_dev, 0, __ATOMIC_ACQUIRE)) sl_owe(sl_owe_name, NULL);
    sl_net_frame(now);
    char area[96];
    uint32_t here = local_in_world() ? local_area(area, sizeof area) : 0;
    if (here != sls.area) {
        sls.area = here;
        memset(sl_inst, 0, sizeof sl_inst), memset(sl_watch, 0, sizeof sl_watch);
    }
    if (!here || trial_on()) return;
    if (sls.last_ns && !local_paused()) sls.clock += now - sls.last_ns < 250000000ull ? now - sls.last_ns : 250000000ull;
    sls.last_ns = now;
    sl_purse_frame(now);
    bool hands = now >= sls.hands_ns;
    if (hands) sls.hands_ns = now + 250000000ull;
    sl_foes_frame(c, hands);
    bool any = false;
    for (int k = 0; k < SL_WATCHES; k++) {
        struct SlWatch *w = &sl_watch[k];
        if (!w->used) continue;
        if (!w->gone_ns) {
            struct LootWatch body = {.actor = w->actor, .id = w->id};
            if (loot_body_alive(&body)) drop_read_pos(w->actor, w->pos);
            else w->gone_ns = sls.clock;
        }
        if ((w->gone_ns && sls.clock - w->gone_ns > LOOT_AFTER_NS) || sls.clock - w->dead_ns > LOOT_MAX_NS) w->used = false;
        else any = true;
    }
    float me[3];
    drop_me(me);
    if (any || (now >= sls.loose_ns && sl_money_on())) {
        sls.loose_ns = now + 100000000ull;
        walk_actors(c, any ? sl_want : sl_want_rupee, sl_seen, me);
    }
    sl_things_frame(c, now, hands);
    sl_give_frame(c, now);
    sl_hud_frame(true, now);
}
static void sl_owe_cmd(const char *name) {
    snprintf(sl_owe_name, sizeof sl_owe_name, "%s", name);
    __atomic_store_n(&sl_owe_dev, 1, __ATOMIC_RELEASE);
}
static void sl_cmd(ControlReply *r) {  // coop loot (dev): the register and what lies about, to the log
    static const char *const st[4] = {"?", "known", "PENDING", "have"};
    for (int i = 0; i < sl.n; i++)
        LOG("[seamless] loot record %d: %s x%d #%d of %u life %d: %s\n", i, sl.r[i].name, sl.r[i].count, sl.r[i].ord, sl.r[i].foe, sl.r[i].life,
            st[sl.r[i].state & 3]);
    for (int i = 0; i < SL_INST; i++)
        if (sl_inst[i].actor)
            LOG("[seamless] loot thing: %s #%d of %u life %d at %.1f %.1f %.1f%s%s base %d value %d\n", sl_inst[i].name, sl_inst[i].ord, sl_inst[i].foe,
                sl_inst[i].life, sl_inst[i].pos[0], sl_inst[i].pos[1], sl_inst[i].pos[2], sl_inst[i].held ? " held" : "",
                sl_inst[i].done ? " done" : "", sl_inst[i].base, sl_inst[i].value);
    control_field_num(r, "records", sl.n);
}
RT_ON_RESET(seamless_loot_reset) {
    sl_forget(), free(sl_begun), sl_begun = NULL, free(sl_late), sl_late = NULL;
    memset(sl_own_drop, 0, sizeof sl_own_drop), sl_own_drop_n = 0;
    memset(sl_inst, 0, sizeof sl_inst), memset(sl_foe, 0, sizeof sl_foe), memset(sl_watch, 0, sizeof sl_watch);
    free(sls.solo), memset(&sls, 0, sizeof sls), sls.file_slot = sls.send_i = -1;
}
