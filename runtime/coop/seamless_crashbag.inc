// Part of runtime/coop.c (included by seamless_progress.inc after seamless_loot.inc, same translation unit).
// (BOTW Seamless Coop, CRASHBAG) The game side of seamless_crashbag.h: the deathbag's copy of the pouch in a file, used when
// the game crashed. Nothing is waited for in the game: a thread writes, one file at a time. SAVAGEWIND_COOP_CRASHBAG=0: off.
#include "seamless_crashbag.h"
#define CB_CALM_NS 1200000000ull  // an item can come up to a second before its flag (gate.inc: recent_gains)
_Static_assert(PAID_N <= CB_PAID && COOP_DISH_MAX <= CB_DISHES, "the copy holds them all");
struct CbFile { CbSnap s; char path[720], reg[720]; SlBook *book; unsigned no; };
static struct {
    CbSnap snap;             // what the next file would say
    uint64_t snap_ns, sig;   // since when nothing has moved under it (0: none yet)
    CbPace pace;
    int64_t base;            // when the save we come from was written (0: not known: nothing is written)
    int flag_base, flag_begun;
    bool seen, fresh;        // a save was loaded in this process; it is the first one, not compared yet
    int64_t loaded;
    CbSnap *back;            // the crash's copy, on its way to the pouch
    char *reg_text;          // its loot register
    uint64_t reg_sig;
    uint32_t reg, reg_made;
    uint64_t idle_ns;
} cb;
static bool attempt_running(void);  // (seamless_attempts.inc)
static pthread_mutex_t cb_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned cb_no;       // (lock) a file begun before this number is not to be written any more
static char cb_file[720];    // (lock) the file there is ("": none)
static int cb_busy;
static bool cb_on(void) { static int on = -1; return sw_on_c(CRASHBAG, &on); }
static bool cb_path(char *out, size_t cap, uint32_t reg) {
    if (!splay.id[0]) return false;
    return reg ? snprintf(out, cap, "%s/bag-%.8s-%u.txt", splay.dir, splay.id, reg % 2) < (int)cap
               : snprintf(out, cap, "%s/bag-%.8s.bin", splay.dir, splay.id) < (int)cap;
}
static uint64_t cb_reg_sum(uint32_t reg) { return 0x43420000ull << 32 | reg; }
static int64_t cb_written(int slot) {
    char path[1024];
    struct stat s;
    sl_save_path(path, sizeof path, slot);
    return slot >= 0 && slot < HS_SLOTS && !stat(path, &s) ? (int64_t)s.st_mtime : 0;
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
    pthread_mutex_lock(&cb_lock);
    if (ok && f->no == cb_no) {
        ok = ss_write_file(f->path, (const char *)&f->s, sizeof f->s);
        if (ok) snprintf(cb_file, sizeof cb_file, "%s", f->path);
    }
    pthread_mutex_unlock(&cb_lock);
    static bool told;
    if (!ok && !told) told = true, LOG("[seamless] crashbag: the copy of the pouch could NOT be written\n");
    free(f->book), free(f);
    __atomic_store_n(&cb_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}
static void cb_drop(void) {  // no crash: what the file says is over
    pthread_mutex_lock(&cb_lock);
    cb_no++;
    if (cb_file[0]) remove(cb_file), cb_file[0] = 0;
    pthread_mutex_unlock(&cb_lock);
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
    return cb_hash(h, &session_world_flag_n, sizeof session_world_flag_n);
}
static bool cb_take(CbSnap *s) {  // (right after the deathbag's own copy: dbag, st_owed_was)
    if (dbag.n < 0 || dbag.dn < 0 || session_world_flag_n - cb.flag_base > CB_FLAGS) return false;
    memset(s, 0, offsetof(CbSnap, sum));
    snprintf(s->play, sizeof s->play, "%s", splay.id), snprintf(s->uid, sizeof s->uid, "%s", sid.uid);
    s->mode = splay.mode, s->shared = shared_inv_on(), s->base = cb.base;
    s->sj_n = sj.n;
    for (int i = sj.n > CB_STEPS ? sj.n - CB_STEPS : 0; i < sj.n; i++) s->sj_items[i % CB_STEPS] = sj.e[i].n_items;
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
    for (int i = cb.flag_base; i < session_world_flag_n; i++) {
        const struct SessionFlag *f = &session_world_flags[i];
        CbFlag *o = &s->flag[s->flag_n++];
        snprintf(o->flag, sizeof o->flag, "%s", f->flag);
        o->hashid = f->hashid, o->area = f->area, o->keys = f->keys, o->money = f->money;
    }
    s->owed_n = -1;
    if (!st_enabled()) return true;
    if (st_owed_was_n > CB_OWED || !st_enter()) return false;  // (the ledger's receipt is being written: the next look)
    const StLedger *l = &st_store.log.ledger;
    s->trade_n = l->n;
    for (int i = l->n > CB_TRADES ? l->n - CB_TRADES : 0; i < l->n; i++) s->trade[i % CB_TRADES] = (int8_t)st_balance(&l->t[i]);
    pthread_mutex_unlock(&st_lock);
    s->owed_n = st_owed_was_n;
    if (s->owed_n > 0) memcpy(s->owed, st_owed_was, (size_t)s->owed_n * sizeof s->owed[0]);
    return true;
}
static void cb_exit(void) { cb_drop(); }  // (the game was closed, not stopped short)
static void cb_note(uint64_t now) {
    if (!cb_on() || !cb.base || cb.fresh || cb.back || attempt_running()) return;
    uint64_t loot = cb_loot_sig(), sig = cb_sig(loot);
    if (cb.snap_ns && sig != cb.sig) cb.snap_ns = 0;
    if (!cb.snap_ns) {
        if (!cb_take(&cb.snap)) return;
        cb.snap.reg = !sl_on() ? 0 : loot == cb.reg_sig ? cb.reg : cb.reg + 1;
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
    pthread_mutex_lock(&cb_lock);
    f->no = cb_no;
    pthread_mutex_unlock(&cb_lock);
    static bool hooked;
    if (!hooked) hooked = true, atexit(cb_exit);
    __atomic_store_n(&cb_busy, 1, __ATOMIC_RELEASE);
    pthread_t t;
    if (pthread_create(&t, NULL, cb_write, f)) cb_write(f);
    else pthread_detach(t);
}

// ---- saves and loads (hostsave.inc)
static void cb_save_start(void) { cb.flag_begun = session_world_flag_n; }
static void cb_save_end(int slot) {
    int64_t at = cb_written(slot);
    if (at) cb.base = at, cb.flag_base = cb.flag_begun, cb.snap_ns = 0;
}
static void cb_load(int slot) {  // (co-op on or off)
    bool first = !cb.seen;
    cb.seen = true, cb.snap_ns = 0;
    if (revive.pending && dbag.have) return;  // (a death: the file still says what the pouch was)
    cb.loaded = cb.base = cb_written(slot), cb.flag_base = cb.flag_begun = session_world_flag_n;
    cb.fresh = first && cb_on(), cb.idle_ns = 0;
    free(cb.back), cb.back = NULL, free(cb.reg_text), cb.reg_text = NULL;
    if (!first) cb_drop();
}
static void cb_idle(bool world, uint64_t now) {  // (every frame co-op is not running: what is done alone is not in the copy)
    if (!world) { cb.idle_ns = 0; return; }
    if (!cb.idle_ns) cb.idle_ns = now;
    if (now - cb.idle_ns < 3000000000ull) return;
    if (cb.base || cb.fresh) cb_drop(), cb.base = 0, cb.fresh = false, cb.snap_ns = 0;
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
    pthread_mutex_lock(&cb_lock);
    snprintf(cb_file, sizeof cb_file, "%s", path);  // (ours to remove)
    pthread_mutex_unlock(&cb_lock);
    const char *why = !s || !cb_whole(s, got) ? "not whole" : cb_refused(s, splay.id, sid.uid, splay.mode, shared_inv_on(), cb.loaded, sj.n);
    if (!why && s->reg) {
        cb_path(path, sizeof path, s->reg);
        cb.reg_text = sl_text(path);
        if (!cb.reg_text || sl_of(cb.reg_text) != cb_reg_sum(s->reg)) free(cb.reg_text), cb.reg_text = NULL, why = "its loot register is missing";
    }
    if (why) {
        LOG("[seamless] crashbag: a copy of the pouch is there, not used: %s\n", why);
        free(s), cb_drop();
        return;
    }
    cb.reg = s->reg, cb.reg_sig = 0;
    int late = 0;
    for (int i = s->sj_n > CB_STEPS ? s->sj_n - CB_STEPS : 0; i < sj.n; i++) {  // (steps, or their rewards, of after the copy)
        const SjEntry *e = &sj.e[i];
        for (int m = i < s->sj_n ? s->sj_items[i % CB_STEPS] : 0; m < e->n_items; m++) {
            if (!strcmp(e->items[m].name, FOUND_KEY_NAME)) continue;
            if (!strcmp(e->items[m].name, FOUND_RUPEE_NAME)) s->rupees += e->items[m].count;
            else cb_gain(s, e->items[m].name, e->items[m].count);
            late++;
        }
    }
    cb.back = s;
    dbag.n = s->n, dbag.dn = s->dn, dbag.have = true, dbag.state = 2;
    LOG("[seamless] crashbag: the game stopped short: the pouch of then comes back (%d kinds, %d dishes, %d rupees, %d flags, %d rewards "
        "since)\n", s->n, s->dn, (int)s->rupees, s->flag_n, late);
}
static bool cb_coming(void) { return cb.back != NULL; }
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
    if (st_enabled() && st_enter()) {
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
    st_owed_was_n = s->owed_n;
    if (s->owed_n > 0) memcpy(st_owed_was, s->owed, (size_t)s->owed_n * sizeof s->owed[0]);
    for (int i = 0; i < s->flag_n; i++) {  // (what was taken stays taken)
        session_flag_record(s->flag[i].flag, s->flag[i].hashid, s->flag[i].area);
        if (s->flag[i].keys) session_flag_keys(s->flag[i].flag);
        if (s->flag[i].money) session_flag_money(s->flag[i].flag);
    }
    reloadsync_apply(c, now);
    free(s);
}
RT_ON_RESET(seamless_crashbag_reset) {
    free(cb.back), free(cb.reg_text);
    memset(&cb, 0, sizeof cb);
}
