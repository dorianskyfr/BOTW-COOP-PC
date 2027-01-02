// Part of runtime/coop.c (included by seamless_progress.inc, same translation unit).
// (BOTW Seamless Coop, CRASHKEEP, SAVEAFTER) The game side of seamless_given.h: what our open acquisition holds is noted in
// <playthrough>/given-<id>.txt while it is gathered, and one of the game's own autosaves is asked for after a reward or a
// purchase. SAVAGEWIND_COOP_CRASHKEEP=0: no notes, a bare step stays bare; SAVAGEWIND_COOP_SAVEAFTER=0: no autosave asked.
static struct {
    CrNotes b;
    char path[720], flag[SJ_FLAG_LEN];  // the notes' file; the step being gathered ("": none)
    bool paid;                          // ... has given something
    uint64_t placed;                    // the load the notes were compared with
    uint64_t next_ns;
    int32_t wallet, things;             // at the last calm look (-1: none)
    float y;
} crn = {.wallet = -1};

// ---- the notes' file, written by a thread of its own: no wait in the game
static pthread_mutex_t cr_file_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned cr_file_no;
struct CrFile { char path[720], text[CR_TEXT]; size_t len; unsigned no; };
static void *cr_file_write(void *p) {
    struct CrFile *f = p;
    pthread_mutex_lock(&cr_file_lock);
    bool ok = f->no != cr_file_no || ss_write_file(f->path, f->text, f->len);  // (a newer one is on its way)
    pthread_mutex_unlock(&cr_file_lock);
    if (!ok) LOG("[seamless] given: the note could NOT be written\n");
    free(f);
    return NULL;
}
static void cr_save_notes(void) {
    struct CrFile *f = crn.path[0] ? malloc(sizeof *f) : NULL;
    if (!f) return;
    snprintf(f->path, sizeof f->path, "%s", crn.path);
    f->len = cr_write(&crn.b, f->text, sizeof f->text, sj_crc);
    // (the number alone under the lock would wait for a write under way: only this thread changes it)
    f->no = __atomic_add_fetch(&cr_file_no, 1, __ATOMIC_ACQ_REL);
    pthread_t t;
    if (pthread_create(&t, NULL, cr_file_write, f)) cr_file_write(f);
    else pthread_detach(t);
}
static void cr_open_notes(const char *path) {
    snprintf(crn.path, sizeof crn.path, "%s", path);
    memset(&crn.b, 0, sizeof crn.b), crn.flag[0] = 0;
    char *t = malloc(CR_TEXT + 1);
    if (!t) return;
    pthread_mutex_lock(&cr_file_lock);
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(t, 1, CR_TEXT, f) : 0;
    if (f) fclose(f);
    pthread_mutex_unlock(&cr_file_lock);
    t[n] = 0;
    if (f && cr_read(&crn.b, t, sj_crc) < 0) LOG("[seamless] given: the notes are damaged: not used\n");
    free(t);
}

// ---- the save just loaded against the notes
static bool cr_to_journal(const SjEntry *e) {
    cb_gone();  // (CRASHBAG: what it gave is in this save)
    if (!seamless_shrine_flag(e->flag, NULL)) return sj_record_who(e->kind, e->flag, e->items, e->n_items, coop_net_my_id(), e->who) >= 0;
    SjItem orb = {.name = "Obj_DungeonClearSeal", .count = 1};
    char name[32];
    bool got = false;
    for (int i = 0; i < e->n_items; i++) got |= !strcmp(e->items[i].name, orb.name);
    int what = sw_shrine_entry(e->flag, got, name);
    return what && sj_record_who(SJ_KIND_FLAG, name, &orb, what == 2, coop_net_my_id(), e->who) >= 0;
}
static void cr_compare(void) {
    if (crn.placed == sj_restored_placed) return;
    crn.placed = sj_restored_placed;
    char path[720];
    snprintf(path, sizeof path, "%s/given-%.8s.txt", splay.dir, splay.id);
    if (strcmp(path, crn.path)) cr_open_notes(path);
    bool any = false;
    for (int i = crn.b.n - 1; i >= 0; i--) {
        SjEntry e = crn.b.e[i];
        if (acq.open && !strcmp(acq.w.flag, e.flag)) continue;
        int k = sj_find(&sj, e.flag, sj_crc);
        int v = seamless_story_flag(e.flag) ? cr_verdict(&e, gdt_get_bool(e.flag), k < 0 ? -1 : sj.e[k].n_items) : CR_DROP;
        if (v == CR_KEEP) continue;
        if (v == CR_JOURNAL && !cr_to_journal(&e)) v = CR_UNSURE;
        if (v != CR_DROP)
            LOG("[seamless] given: %s was on in this save, not in the journal (the game stopped before): %s (%d item kinds)\n", e.flag,
                v == CR_JOURNAL ? "in it now, the others get it" : "its reward was not seen: NOT told", e.n_items);
        cr_drop(&crn.b, e.flag), any = true;
    }
    if (any) cr_save_notes();
}

// ---- what is being gathered (gate.inc: acq)
static bool cr_gathered(SjEntry *e) {
    if (!acq.open || acq.keys > 0 || trial_on() || attempt_result(acq.w.flag) || !seamless_story_flag(acq.w.flag) ||
        (acq.w.hashid && !seamless_world_flag(acq.w.flag))) return false;  // (as seamless_note_local)
    memset(e, 0, sizeof *e);
    e->kind = SJ_KIND_FLAG, e->origin = -1, e->time = (int64_t)time(NULL);
    snprintf(e->flag, sizeof e->flag, "%s", acq.w.flag);
    snprintf(e->who, sizeof e->who, "%s", sid.uid);
    for (int i = 0; i < acq.n && e->n_items < SJ_ITEMS; i++) {
        struct WBonus b[WB_MAX];
        EvItem it = acq.items[i];
        int bn = wb_unpack(it.name, sizeof it.name, b);
        if (it.count <= 0) continue;
        SjItem *to = &e->items[e->n_items++];
        sw_name_bonus(to->name, sizeof to->name, it.name, bn > 0 ? b[0].kind : 0, bn > 0 ? b[0].value : 0);
        to->count = it.count;
    }
    if (acq.rupees > 0 && e->n_items < SJ_ITEMS && foundrupees_on()) {
        SjItem *to = &e->items[e->n_items++];
        snprintf(to->name, sizeof to->name, "%s", FOUND_RUPEE_NAME);
        to->count = acq.rupees > 999 ? 999 : acq.rupees;
    }
    return true;
}
static void cr_notes_frame(uint64_t now) {
    static int on = -1;
    if (!sw_on_c(CRASHKEEP, &on) || !splay.id[0] || !sj_restore_checked() || sj_unread) return;
    cr_compare();
    SjEntry e;
    bool have = cr_gathered(&e);
    if (crn.flag[0] && !(have && !strcmp(e.flag, crn.flag))) {  // (sent, and in the journal, by acq_send; or not one to tell)
        if (cr_drop(&crn.b, crn.flag)) cr_save_notes();
        if (crn.paid) cr_save_want(&cr_save, now);
        crn.flag[0] = 0;
    }
    if (!have) return;
    snprintf(crn.flag, sizeof crn.flag, "%s", e.flag), crn.paid = e.n_items > 0;
    if (cr_put(&crn.b, &e)) cr_save_notes();
}

// ---- the autosave
static void cr_save_begin(void) { cr_save_begun(&cr_save, plat_now_ns()); }  // (hostsave.inc: a save, whoever asked for it)
static void cr_want(void) { cr_save_want(&cr_save, plat_now_ns()); }
static void cr_saved(void) { cr_save_done(&cr_save); }
static void cr_save_frame(Cpu *c, uint64_t now) {
    static int on = -1;
    if (now < crn.next_ns || !sw_on_c(SAVEAFTER, &on)) return;
    crn.next_ns = now + 500000000ull;
    bool calm = sj_calm() && sj_restore_checked() && !dbag_returning() && !revive.pending && downed_is_alive();
    if (!calm) crn.wallet = crn.wallet < 0 || !sj_restore_checked() || dbag_returning() ? -1 : crn.wallet;
    else {  // (a purchase: less in the wallet and more in the pouch since the last calm look, the shop's scene between the two)
        static struct PouchCount all[POUCH_MAX];
        int32_t wallet = -1, things = 0;
        int n = pouch_read(all);
        for (int i = 0; i < n; i++) things += all[i].count;
        if (n < 0 || !sinv_rupee_now(&wallet)) wallet = -1;
        if (wallet >= 0 && crn.wallet > wallet && things > crn.things) cr_save_want(&cr_save, now);
        crn.wallet = wallet, crn.things = things;
    }
    float p[3];
    bool still = calm && player_pos(p) && fabsf(p[1] - crn.y) < 1.0f;  // (not in a fall: the save keeps where we are)
    if (calm && player_pos(p)) crn.y = p[1];
    uint64_t gsm = LD64(SV_GSM_PTR), ksm = LD64(SV_KSM_PTR);
    // (an open acquisition goes in the journal first. A gift asks for its own save: seamless_trade_give.inc)
    bool can = still && !acq.open && !st_ask_save && !spawn_hold() && !hostsave_guest() && !hsv.kind && !hs_busy(gsm, ksm)[0] &&
               !attempt_running() && gdt_get_bool("SaveProhibition") != 1 && gdt_get_bool("AutoSaveOnOff") != 0;
    if (can && cr_save.first_ns && sb_save_waits(c, now)) can = false;  // (SAFEBACK: not beside an enemy)
    if (!cr_save_due(&cr_save, now, can)) return;
    Cpu saved = *c;
    c->x[0] = gsm, c->x[1] = 0;
    guest_call(c, SV_FN_AUTOSAVE);
    bool ok = (c->x[0] & 1) != 0;
    *c = saved;
    cr_save_asked(&cr_save, now, ok);
    LOG("[seamless] given: autosave after a reward or a purchase: %s\n", ok ? "started" : "refused, asked again later");
}
static void cr_frame(Cpu *c, uint64_t now) {
    cr_notes_frame(now);
    cr_save_frame(c, now);
}
static void cr_cmd(int argc, char **argv, ControlReply *r) {  // coop given [save] (dev): the notes; save: as if just rewarded
    if (argc >= 3 && !strcmp(argv[2], "save")) cr_save_want(&cr_save, plat_now_ns());
    for (int i = 0; i < crn.b.n; i++) LOG("[seamless] given note %d: %s, %d item kinds\n", i, crn.b.e[i].flag, crn.b.e[i].n_items);
    control_field_num(r, "notes", crn.b.n);
    control_field_num(r, "bare", cr_bare.n);
    control_field_num(r, "save_wanted", cr_save.first_ns != 0);
}
RT_ON_RESET(seamless_given_reset) {
    memset(&crn, 0, sizeof crn), crn.wallet = -1;
    memset(&cr_bare, 0, sizeof cr_bare), memset(&cr_save, 0, sizeof cr_save);
}
