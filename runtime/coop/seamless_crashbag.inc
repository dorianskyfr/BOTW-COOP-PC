// Part of runtime/coop.c (included by seamless_progress.inc after seamless_loot.inc, same translation unit).
// (BOTW Seamless Coop, CRASHBAG) The game side of seamless_crashbag.h: the deathbag's copy of the pouch in a file, used when
// the game crashed. Nothing is waited for in the game: a thread writes, one file at a time. SAVAGEWIND_COOP_CRASHBAG=0: off.
#include "seamless_crashbag.h"
#define CB_CALM_NS 1200000000ull  // an item can come up to a second before its flag (gate.inc: recent_gains; longer: cb_moving)
_Static_assert(PAID_N <= CB_PAID && COOP_DISH_MAX <= CB_DISHES, "the copy holds them all");
struct CbFile { CbSnap s; char path[720], reg[720]; SlBook *book; unsigned no, ask; };
static struct {
    CbSnap snap;             // what the next file would say
    uint64_t snap_ns, sig;   // since when nothing has moved under it (0: none yet)
    CbPace pace;
    int64_t base, newest;    // when the save we come from was written (0: not known: nothing is written); the latest of all
    int slot;
    bool there;              // a file was written since the last drop
    bool seen, fresh;        // a save was loaded in this process; it is the first one, not compared yet
    bool left;               // it was played without being compared: the crash's copy is not for what follows
    uint64_t late_ns;        // since when it is played so, co-op on
    CbSnap *back;            // the crash's copy, on its way to the pouch
    char *reg_text;          // its loot register
    uint64_t reg_sig;
    uint32_t reg, reg_made;
    uint64_t idle_ns, wait_ns, ask_ns;
    unsigned ask;            // (cb_ask)
} cb;
static bool attempt_running(void);  // (seamless_attempts.inc)
static pthread_mutex_t cb_io = PTHREAD_MUTEX_INITIALIZER;  // (held while the disk works: never waited for in the game)
static unsigned cb_no = 1;   // (atomic) a file begun under another number is not to be there any more
static char cb_file[720];    // (cb_io) the file there is ("": none), and its number
static unsigned cb_file_no;
static unsigned cb_done;     // (atomic) the last question (cb.ask) a written copy answers
static unsigned cb_clean = 1;  // (atomic) no file of before this drop is left
static int cb_busy;
static bool cb_on(void) { static int on = -1; return sw_on_c(CRASHBAG, &on); }
static bool cb_path(char *out, size_t cap, uint32_t reg) {
    if (!splay.id[0]) return false;
    return reg ? snprintf(out, cap, "%s/bag-%.8s-%u.txt", splay.dir, splay.id, reg % 2) < (int)cap
               : snprintf(out, cap, "%s/bag-%.8s.bin", splay.dir, splay.id) < (int)cap;
}
static uint64_t cb_reg_sum(uint32_t reg) { return 0x43420000ull << 32 | reg; }
static void cb_from(int slot) {  // the save we come from from here on
    cb.base = cb.newest = 0, cb.slot = slot;
    for (int i = 0; i < HS_SLOTS; i++) {
        char path[1024];
        struct stat s;
        sl_save_path(path, sizeof path, i);
        int64_t at = !stat(path, &s) ? (int64_t)s.st_mtime : 0;
        if (i == slot) cb.base = at;
        if (at > cb.newest) cb.newest = at;
    }
}
static void cb_wipe(void) {  // (cb_io) a file of before the last drop goes
    unsigned no = __atomic_load_n(&cb_no, __ATOMIC_ACQUIRE);
    if (cb_file[0] && cb_file_no != no) {
        if (remove(cb_file) && errno != ENOENT) return;  // (held by something else: tried again at the next one)
        cb_file[0] = 0;
    }
    __atomic_store_n(&cb_clean, no, __ATOMIC_RELEASE);
}
static void *cb_wipe_run(void *p) {
    (void)p;
    pthread_mutex_lock(&cb_io);
    cb_wipe();
    pthread_mutex_unlock(&cb_io);
    return NULL;
}
static void *cb_write(void *p) {
    struct CbFile *f = p;
    bool ok = true;
    if (f->book) {  // (first: the copy names it. The one before it stays until the copy does not name that one any more)
        char *t = malloc(SL_TEXT);
        ok = t && ss_write_file(f->reg, t, sl_write(f->book, cb_reg_sum(f->s.reg), t, SL_TEXT));
        free(t);
    }
    f->s.wall = (int64_t)time(NULL);
    cb_seal(&f->s);
    pthread_mutex_lock(&cb_io);
    if (ok && f->no == __atomic_load_n(&cb_no, __ATOMIC_ACQUIRE)) {
        ok = ss_write_file(f->path, (const char *)&f->s, sizeof f->s);
        if (ok) snprintf(cb_file, sizeof cb_file, "%s", f->path), cb_file_no = f->no, __atomic_store_n(&cb_done, f->ask, __ATOMIC_RELEASE);
    }
    cb_wipe();
    pthread_mutex_unlock(&cb_io);
    static bool told;
    if (!ok && !told) told = true, LOG("[seamless] crashbag: the copy of the pouch could NOT be written\n");
    free(f->book), free(f);
    __atomic_store_n(&cb_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}
static void cb_drop(bool now) {  // what the file says is over. now: the game ends, it is waited for
    __atomic_add_fetch(&cb_no, 1, __ATOMIC_ACQ_REL);
    cb.snap_ns = 0, cb.pace = (CbPace){0}, cb.there = false;
    pthread_t t;
    if (now || pthread_create(&t, NULL, cb_wipe_run, NULL)) cb_wipe_run(NULL);
    else pthread_detach(t);
}
// A dish goes to a partner, with no ledger to say so: a copy that still has it must not come back. Or the journal notes the
// reward of a step that was done here long before: after the copy, yet already in it.
static void cb_gone(void) { if (cb.there) cb_drop(false); }
// A dish on its way to a partner: it leaves once a copy without it is on the disk. The game may stop at any moment then: before,
// the dish is still ours and was not sent; after, it is theirs only, whatever our save says.
static void cb_ask(uint64_t now) {
    cb.ask++, cb.ask_ns = now, cb.snap_ns = 0, cb.pace = (CbPace){0}, dbag.next_ns = 0;
    if (cb_on() && !cb.base && cb.newest) cr_want();  // (played alone since the last save: no copy before the next one)
}
static bool cb_safe(uint64_t now) {  // (false and no longer asking: it is not to be sent)
    if (!cb.ask_ns) return true;
    bool used = cb_on() && !shared_inv_on() && !shared_rupees_on();
    bool written = __atomic_load_n(&cb_done, __ATOMIC_ACQUIRE) == cb.ask;
    if (!written && dish_newest_without) {  // (the save does not have it. The copy of before still does: it goes first)
        cb_gone();
        written = __atomic_load_n(&cb_clean, __ATOMIC_ACQUIRE) == __atomic_load_n(&cb_no, __ATOMIC_ACQUIRE);
    }
    int way = cb_dish_way(used, written, cb.base, cb.newest, now - cb.ask_ns);
    if (way == CB_SEND && !used) cb_gone();  // (no copy now: no older one either)
    if (way != CB_WAIT) cb.ask_ns = 0;
    return way == CB_SEND;
}
static bool cb_asking(void) { return cb.ask_ns != 0; }
static void cb_dish_away(void) { cb.snap_ns = 0, cb_gone(); }
static void cb_dish_home(void) { cr_want(); }  // (a save was made while it was away: one that has it again)
static void cb_back_forget(void) { free(cb.back), cb.back = NULL, free(cb.reg_text), cb.reg_text = NULL, cb.wait_ns = 0; }
// Something in the pouch may still get its flag, its step or its line in the ledger: no copy now.
static bool cb_moving(uint64_t now) {
    return (rupee_buf_ns && now - rupee_buf_ns <= 2100000000ull) || now - event_end_ns < 2100000000ull || sg_n || sg_held_n || sj_held_n || sj_unsaved;
}
// What must not move while a copy is being settled: an item and its flag, its step, its record come one after the other.
static uint64_t cb_loot_sig(void) {
    if (!sl_on() || sls.file_slot >= 0) return 1;
    uint64_t h = cb_hash(0, &sl.n, sizeof sl.n);
    h = cb_hash(h, &sl.unsure, sizeof sl.unsure);
    uint32_t sum = 0;
    for (int i = 0; i < sl.n; i++) sum = sum * 31 + sl.r[i].state + (uint32_t)sl.r[i].count * 4 + sl.r[i].foe;
    return cb_hash(h, &sum, sizeof sum);
}
static uint64_t cb_sig(uint64_t loot) {
    uint64_t h = cb_hash(loot, &acq.open, sizeof acq.open);
    h = cb_hash(h, &acq.opened_ns, sizeof acq.opened_ns);
    h = cb_hash(h, &acq.n, sizeof acq.n);
    for (int i = 0; acq.open && i < acq.n; i++) h = cb_hash(h, &acq.items[i].count, sizeof acq.items[i].count);
    h = cb_hash(h, &acq.rupees, sizeof acq.rupees);
    h = cb_hash(h, &sj.n, sizeof sj.n);
    if (st_enabled()) {
        if (!st_enter()) return h ^ plat_now_ns();  // (its receipt is being written: not calm)
        const StLedger *l = &st_store.log.ledger;
        h = cb_hash(h, &l->n, sizeof l->n);
        for (int i = l->n > CB_TRADES ? l->n - CB_TRADES : 0; i < l->n; i++) h = cb_hash(h, &l->t[i].state, sizeof l->t[i].state);
        pthread_mutex_unlock(&st_lock);
    }
    return cb_hash(h, &session_world_flag_n, sizeof session_world_flag_n);
}
static bool cb_take(CbSnap *s) {  // (right after the deathbag's own copy: dbag, st_owed_was)
    if (dbag.n < 0 || dbag.dn < 0 || session_world_flag_n - session_flag_since > CB_FLAGS) return false;
    memset(s, 0, offsetof(CbSnap, sum));
    snprintf(s->play, sizeof s->play, "%s", splay.id), snprintf(s->uid, sizeof s->uid, "%s", sid.uid);
    s->at = (int64_t)time(NULL), s->saving = hsv.kind && (hsv.froze || hs_pouch_copied());
    s->mode = splay.mode, s->base = cb.base, s->newest = cb.newest, s->slot = cb.slot;
    s->sj_n = sj.n;
    for (int i = sj.n > CB_STEPS ? sj.n - CB_STEPS : 0; i < sj.n; i++)
        s->sj_step[i % CB_STEPS] = sj.e[i].crc, s->sj_items[i % CB_STEPS] = sj.e[i].n_items;
    s->n = dbag.n, s->dn = dbag.dn, s->rupees = dbag.rupees, s->rupees_ok = dbag.rupees_ok;
    memcpy(s->item, dbag.item, (size_t)dbag.n * sizeof s->item[0]);
    memcpy(s->dish, dbag.dish, (size_t)dbag.dn * sizeof s->dish[0]);
    // (being gathered: its step is in no journal yet, it is undone after a load and can be done again)
    for (int i = 0; acq.open && i < acq.n; i++) cb_loss(s, acq.items[i].name, acq.items[i].count);
    if (acq.open && acq.rupees > 0) s->rupees -= acq.rupees;
    dbag_paid_find();
    for (int i = 0; i < PAID_N; i++) s->paid[i] = gdt_get_bool_at(&paid.at[i], paid.crc[i], paid_flags[i]) == 1;
    for (int i = 0; i < 4; i++) if (!gdt_get_s32(paid_num[i], &s->paid_num[i])) s->paid_num[i] = -1;
    if (!gdt_get_s32("AmountRupeeForNextRevivalFountain", &s->paid_price)) s->paid_price = -1;
    memcpy(s->orb, paid.orb, sizeof s->orb), s->orb_n = paid.orb_n;
    memcpy(s->seed, paid.seed, sizeof s->seed), s->seed_n = paid.seed_n;
    for (int i = session_flag_since; i < session_world_flag_n; i++) {
        const struct SessionFlag *f = &session_world_flags[i];
        CbFlag *o = &s->flag[s->flag_n++];
        snprintf(o->flag, sizeof o->flag, "%s", f->flag);
        o->hashid = f->hashid, o->area = f->area, o->keys = f->keys, o->money = f->money;
    }
    s->owed_n = -1;
    if (!st_enabled()) return true;
    s->ledger = 1;
    if (st_owed_was_n > CB_OWED || !st_enter()) return false;  // (the ledger's receipt is being written: the next look)
    const StLedger *l = &st_store.log.ledger;
    if (!st_store.log.file || st_store.epoch || (st_store.frozen && l->n)) {  // (a save is being written, or it is not read yet)
        pthread_mutex_unlock(&st_lock);
        return false;
    }
    s->trade_n = l->n;
    for (int i = l->n > CB_TRADES ? l->n - CB_TRADES : 0; i < l->n; i++) s->trade[i % CB_TRADES] = (int8_t)st_balance(&l->t[i]);
    pthread_mutex_unlock(&st_lock);
    s->owed_n = st_owed_was_n;
    if (s->owed_n > 0) memcpy(s->owed, st_owed_was, (size_t)s->owed_n * sizeof s->owed[0]);
    return true;
}
static void cb_exit(void) { cb_drop(true); }
void coop_crashbag_closed(void) { cb_drop(true); }  // (control.c: `exit`, which runs no exit handler)  // (the game was closed, not stopped short)
static bool cb_leave(void) {  // the copy of before this process goes unused (false: tried again)
    char path[720];
    if (!cb_path(path, sizeof path, 0) || pthread_mutex_trylock(&cb_io)) return false;
    if (!cb_file[0]) snprintf(cb_file, sizeof cb_file, "%s", path), cb_file_no = __atomic_load_n(&cb_no, __ATOMIC_ACQUIRE);
    pthread_mutex_unlock(&cb_io);
    cb_drop(false);
    return true;
}
static void cb_note(uint64_t now) {
    // (the journal could not be read at once: what is gathered from here on is not in the copy, which would take it away)
    if (cb_on() && cb.fresh) {
        if (!cb.late_ns) cb.late_ns = now;
        else if (now - cb.late_ns > 3000000000ull) cb.fresh = false, cb.left = true;
    }
    if (cb_on() && cb.left) {
        if (cb_leave()) cb.left = false;
        return;
    }
    if (!cb_on() || !cb.base || cb.fresh || cb.back || attempt_running()) return;
    // (one pouch for all: the partners have it. And a ledger that failed would not say what we gave)
    if (shared_inv_on() || shared_rupees_on() || (st_enabled() && __atomic_load_n(&st_store.failed, __ATOMIC_RELAXED))) { cb_gone(); return; }
    if (cb_moving(now)) { cb.snap_ns = 0; return; }
    uint64_t loot = cb_loot_sig(), sig = cb_sig(loot);
    if (cb.snap_ns && sig != cb.sig) cb.snap_ns = 0;
    if (!cb.snap_ns) {
        if (!cb_take(&cb.snap)) return;
        cb.snap.reg = !sl_on() ? 0 : loot == cb.reg_sig ? cb.reg : cb_reg_next(cb.reg, arc4random());
        uint64_t all = cb_hash(0, cb.snap.item, (size_t)cb.snap.n * sizeof cb.snap.item[0]);
        if (!cb_due(&cb.pace, cb_things(&cb.snap), all, now)) return;
        cb.snap_ns = now, cb.sig = sig;
        return;
    }
    if (now - cb.snap_ns < CB_CALM_NS || __atomic_load_n(&cb_busy, __ATOMIC_ACQUIRE)) return;
    cb.snap_ns = 0;
    struct CbFile *f = calloc(1, sizeof *f);
    if (!f) return;
    f->s = cb.snap;
    if (!cb_path(f->path, sizeof f->path, 0) || (f->s.reg && !cb_path(f->reg, sizeof f->reg, f->s.reg))) { free(f); return; }
    if (f->s.reg && f->s.reg != cb.reg) {
        if (!(f->book = malloc(sizeof *f->book))) { free(f); return; }
        *f->book = sl;
        cb.reg = f->s.reg, cb.reg_sig = loot;
    }
    cb.pace = (CbPace){cb_things(&f->s), cb_hash(0, f->s.item, (size_t)f->s.n * sizeof f->s.item[0]), now};
    f->no = cb_no, f->ask = cb.ask, cb.there = true;
    static bool hooked;
    if (!hooked) hooked = true, atexit(cb_exit);
    __atomic_store_n(&cb_busy, 1, __ATOMIC_RELEASE);
    pthread_t t;
    if (pthread_create(&t, NULL, cb_write, f)) cb_write(f);
    else pthread_detach(t);
}

// ---- saves and loads (hostsave.inc)
static void cb_save_start(void) { session_flag_begun = session_world_flag_n, dish_save_begun(); }
static void cb_save_end(int slot) {
    if (slot < 0 || slot >= HS_SLOTS) return;
    cb_from(slot);
    session_flag_since = session_flag_begun, cb.snap_ns = 0;
    dish_saved(slot);
}
static void cb_load(int slot) {  // (co-op on or off)
    bool first = !cb.seen;
    cb.seen = true, cb.snap_ns = 0;
    if (revive.pending && dbag.have) return;  // (a death: the file still says what the pouch was)
    dish_loaded(slot);
    cb_from(slot), session_flag_since = session_flag_begun = session_world_flag_n;
    cb.left |= cb.fresh, cb.fresh = first && cb_on(), cb.idle_ns = cb.late_ns = 0;
    cb_back_forget();
    if (!first) cb_drop(false);
}
static void cb_idle(bool world, uint64_t now) {  // (every frame co-op is not running: what is done alone is not in the copy)
    uint64_t gsm = LD64(SV_GSM_PTR);  // (a save starts: as st_solo_frame sees it, just after this)
    uint32_t st = in_guest(gsm) ? LD32(gsm + HS_GSM_STATE) : 0;
    if (st_enabled() && hsv.have && !hsv.kind && !hsv.gsm_st && (st == 1 || st == 8) && in_guest(LD64(SV_KSM_PTR))) sl_solo_begin();
    if (!world) { cb.idle_ns = 0; return; }
    if (!cb.idle_ns) cb.idle_ns = now;
    if (now - cb.idle_ns < 3000000000ull) return;
    if (cb.base || cb.fresh) cb.left |= cb.fresh, cb_drop(false), cb.base = 0, cb.fresh = false, cb.snap_ns = 0;
}
// The loaded save has been placed and its playthrough is known, nothing of the journal is set again yet.
static void cb_decide(void) {
    if (!cb.fresh) return;
    cb.fresh = false;
    char path[720];
    FILE *f = cb_path(path, sizeof path, 0) ? fopen(path, "rb") : NULL;
    if (!f) return;
    CbSnap *s = malloc(sizeof *s);
    size_t got = s ? fread(s, 1, sizeof *s, f) : 0;
    fclose(f);
    pthread_mutex_lock(&cb_io);  // (nothing was written yet in this process)
    snprintf(cb_file, sizeof cb_file, "%s", path), cb_file_no = cb_no, cb.there = true;  // (ours to remove)
    pthread_mutex_unlock(&cb_io);
    const char *why = !s || !cb_whole(s, got) ? "not whole" : cb_refused(s, splay.id, sid.uid, splay.mode, shared_inv_on() || shared_rupees_on(), cb.slot, cb.base, sj.n);
    if (!why && s->reg) {
        cb_path(path, sizeof path, s->reg);
        cb.reg_text = sl_text(path);
        if (!cb.reg_text || sl_of(cb.reg_text) != cb_reg_sum(s->reg)) free(cb.reg_text), cb.reg_text = NULL, why = "its loot register is missing";
    }
    if (why) {
        LOG("[seamless] crashbag: a copy of the pouch is there, not used: %s\n", why);
        free(s), cb_drop(false);
        return;
    }
    cb.reg = s->reg, cb.reg_sig = 0;
    int late = 0;
    for (int i = 0; i < sj.n; i++) {  // (steps, or their rewards, of after the copy)
        const SjEntry *e = &sj.e[i];
        int had = cb_step_had(s, i, e->crc);
        for (int m = had < 0 ? e->n_items : had; m < e->n_items; m++) {
            char item[SJ_ITEM_LEN];
            uint32_t kind;
            int32_t value;
            snprintf(item, sizeof item, "%s", e->items[m].name);
            bool bonus = sw_name_split(item, &kind, &value);
            if (!strcmp(e->items[m].name, FOUND_KEY_NAME)) continue;
            if (!strcmp(e->items[m].name, FOUND_RUPEE_NAME)) s->rupees += e->items[m].count;
            else if (ss_item_single(item) && bag_total(s->item, s->n, item)) continue;
            else {
                int was = s->n;
                cb_gain(s, item, e->items[m].count);
                const GameItem *it = items_by_actor(item);
                for (int k = was; it && k < s->n; k++) {  // (new, as a partner's share is)
                    if (!bag_equipment(&s->item[k])) continue;
                    s->item[k].value = it->value;
                    if (bonus) s->item[k].mod = kind, s->item[k].modval = value;
                }
            }
            late++;
        }
    }
    cb.back = s;
    dbag.n = s->n, dbag.dn = s->dn, dbag.have = true, dbag.state = 2;
    LOG("[seamless] crashbag: the game stopped short: the pouch of then comes back (%d kinds, %d dishes, %d rupees, %d flags, %d rewards "
        "since)\n", s->n, s->dn, (int)s->rupees, s->flag_n, late);
}
static bool cb_coming(void) { return cb.back != NULL; }
// The ledger of the gifts says what left us or came after the copy: it is read first. Without it nothing is given back.
static bool cb_ready(uint64_t now) {
    if (!cb.wait_ns) cb.wait_ns = now;
    bool ok = !cb.back->ledger;
    if (!ok && st_enabled() && st_enter()) {
        const StLedger *l = &st_store.log.ledger;
        ok = st_store.log.file && !st_store.epoch && !(st_store.frozen && l->n) && l->n >= cb.back->trade_n;
        pthread_mutex_unlock(&st_lock);
    }
    if (ok || now - cb.wait_ns < 20000000000ull) return ok;
    LOG("[seamless] crashbag: the ledger of the gifts cannot be read: the pouch stays the save's\n");
    cb_back_forget();
    dbag.state = 0, dbag.have = false;
    return false;
}
static char *cb_register(uint64_t *sum) {  // (seamless_loot.inc: the register of that moment, not the save's. malloc)
    char *t = cb.reg_text;
    cb.reg_text = NULL;
    if (t) *sum = cb_reg_sum(cb.reg);
    return t;
}
// Just before the pouch is made that copy again.
static void cb_give(Cpu *c, uint64_t now) {
    CbSnap *s = cb.back;
    if (!s) return;
    cb.back = NULL;
    cb.wait_ns = 0;
    if (s->ledger) {
        st_disk_wait();  // (cb_ready: nothing at work)
        pthread_mutex_lock(&st_lock);
        const StLedger *l = &st_store.log.ledger;
        for (int i = s->trade_n > CB_TRADES ? s->trade_n - CB_TRADES : 0; i < l->n; i++) {
            const StTrade *t = &l->t[i];
            int d = cb_trade_moved(s, i, st_balance(t));
            if (!d) continue;
            LOG("[seamless] crashbag: %s x%d %s after the copy\n", t->item, t->count, d > 0 ? "came" : "left");
            if (d < 0) cb_loss(s, t->item, t->count);
            else if (s->n < BAG_MAX) {
                BagItem *b = &s->item[s->n++];
                *b = (BagItem){.type = t->type, .count = t->count, .value = t->value, .mod = t->mod, .modval = t->modval};
                snprintf(b->name, sizeof b->name, "%s", t->item);
            }
        }
        pthread_mutex_unlock(&st_lock);
    }
    memcpy(dbag.item, s->item, (size_t)s->n * sizeof s->item[0]), dbag.n = s->n;
    memcpy(dbag.dish, s->dish, (size_t)s->dn * sizeof s->dish[0]), dbag.dn = s->dn;
    dbag.rupees = s->rupees, dbag.rupees_ok = s->rupees_ok;
    for (int i = 0; i < PAID_N; i++) paid.on[i] = s->paid[i];
    memcpy(paid.num, s->paid_num, sizeof paid.num), paid_fairy_price = s->paid_price;
    // (shared upgrades: the partners bring the heart or the slot itself back, sooner or later. Not its price as well)
    memcpy(paid.orb, s->orb, sizeof paid.orb), paid.orb_n = shared_prog_on() ? 0 : s->orb_n;
    memcpy(paid.seed, s->seed, sizeof paid.seed), paid.seed_n = sinv_pouch_on() ? 0 : s->seed_n;
    st_owed_was_n = s->owed_n;
    if (s->owed_n > 0) memcpy(st_owed_was, s->owed, (size_t)s->owed_n * sizeof s->owed[0]);
    for (int i = 0; i < s->flag_n; i++) {  // (what was taken stays taken)
        session_flag_record(s->flag[i].flag, s->flag[i].hashid, s->flag[i].area);
        if (s->flag[i].keys) session_flag_keys(s->flag[i].flag);
        if (s->flag[i].money) session_flag_money(s->flag[i].flag);
    }
    reloadsync_apply(c, now);
    korok_recount_ns = plat_now_ns();
    free(s);
}

RT_ON_RESET(seamless_crashbag_reset) {
    if (cb.there) cb_drop(true);  // (back to the start screen: no crash)
    cb_back_forget();
    unsigned ask = cb.ask;  // (cb_done answers by number: none is used twice)
    memset(&cb, 0, sizeof cb);
    cb.ask = ask;
}
