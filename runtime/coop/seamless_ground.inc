// Part of runtime/coop.c (included by seamless_progress.inc after seamless_trade_give.inc, same translation unit).
// BOTW Seamless Coop, DROPLEDGER: what is dropped here and picked up there, in the G6 ledger (rules: seamless_ground.h).
// The drops' code (drops.inc) only notes what happens; it is written from st_give_frame, in order, once the ledger is open and no
// save is running. SAVAGEWIND_COOP_DROPLEDGER=0: off.
static struct { uint8_t op; uint32_t id, gen, kind, play; int32_t left, life, val; char name[ST_ITEM_LEN]; } sg_q[128];
static int sg_n;
static int sg_type(const char *s) {
    if (!strncmp(s, "Weapon_Bow_", 11)) return 1;
    if (!strncmp(s, "Weapon_Shield_", 14)) return 3;
    if (!strncmp(s, "Weapon_", 7)) return 0;
    return !strncmp(s, "Item_", 5) || !strncmp(s, "Animal_Insect_", 14) || !strcmp(s, "BeeHome") ? 7 : -1;
}
static void sg_note(int op, uint32_t id, const char *name, int32_t left, int32_t life, uint32_t kind, int32_t val) {
    if (!sg_on() || !id || shared_inv_on() || !coop_net_on()) return;
    if (trial_on() && (op == SG_DROP || op == SG_GOT)) return;  // (the pouch of a trial is not the one the saves have)
    if (sg_n == (int)(sizeof sg_q / sizeof *sg_q)) {
        LOG("[seamless] ground: too many at once: %s (id %08x) not noted\n", sg_q[0].name, sg_q[0].id);
        memmove(sg_q, sg_q + 1, (size_t)--sg_n * sizeof *sg_q);
    }
    sg_q[sg_n].op = (uint8_t)op, sg_q[sg_n].id = id, sg_q[sg_n].gen = st_load_gen, sg_q[sg_n].kind = kind;
    sg_q[sg_n].play = crc_of(splay.id);
    sg_q[sg_n].left = left, sg_q[sg_n].life = life, sg_q[sg_n].val = val;
    snprintf(sg_q[sg_n++].name, sizeof sg_q[0].name, "%s", name);
    dbag_soon();  // (dying right after: the copy of the pouch is without it, or with it)
}
// (noted before the load, written after it: the loaded pouch has not seen it)
static void sg_owe(StLog *l, const char *tid, int d) {
    if (l->n_owed == ST_OWED_MAX || st_owed_find(l, tid) >= 0) return;
    StOwed *o = &l->owed[l->n_owed++];
    *o = (StOwed){.d = (int8_t)d, .left = 1};
    strcpy(o->tid, tid);
}
static void sg_new(StStore *s, int k, int role, bool saving, int64_t t0) {
    StTrade t = {.role = (uint8_t)role, .type = sg_type(sg_q[k].name), .count = 1, .value = 1};
    if (t.type < 0) return;
    if (t.type != 7) t.value = sg_q[k].life, t.mod = sg_q[k].kind, t.modval = sg_q[k].kind ? (uint32_t)sg_q[k].val : 0;
    snprintf(t.item, sizeof t.item, "%s", sg_q[k].name);
    strcpy(t.giver, role == ST_GIVER ? s->log.owner.uid : ST_NOBODY);
    strcpy(t.receiver, role == ST_GIVER ? ST_NOBODY : s->log.owner.uid);
    sg_tid(t.tid, sg_q[k].id, sg_q[k].left, saving, s->log.owner.uid, t0);
    if (!st_catalog_match(&t, items_by_actor(t.item))) return;
    int rc = st_record(s, &t, role == ST_GIVER ? ST_ESCROW : ST_DELIVERED, t0);
    if (rc != 1) { LOG("[seamless] ground: %s (id %08x) not written (%d)\n", t.item, sg_q[k].id, rc); return; }
    if (sg_q[k].gen != st_load_gen) sg_owe(&s->log, t.tid, role == ST_GIVER ? -1 : 1);
    LOG("[seamless] ground: %s (id %08x) %s, %d in the bag\n", t.item, sg_q[k].id, role == ST_GIVER ? "left on the ground" : "is ours now",
        (int)sg_q[k].left);
}
static void sg_to(StStore *s, int k, int state, int64_t t0) {
    StTrade t = s->log.ledger.t[k];
    if (t.state == state) return;
    int rc = st_record(s, &t, state, t0);
    LOG("[seamless] ground: %s (id %08x) %s%s\n", t.item, sg_drop_of(t.tid),
        (state == ST_DELIVERED) == (t.role == ST_GIVER) ? "is another player's now" : "is ours again", rc == 1 ? "" : " (NOT written)");
}
// (lock held) The oldest copy of a weapon is never more worn than the one that was dropped: a more worn one is another one.
static bool sg_other(Cpu *c, const StTrade *t) {
    if (st_stackable(t->type)) return false;
    uint64_t mgr = LD64(A_POUCH_MGR);
    StTrade e;
    bool eq = false;
    dish_call(c, A_DISH_LOCK, mgr + 0x28, 0);
    uint64_t item = st_entry(mgr, t, false, &eq);
    bool other = !item || (st_read(item, &e, NULL) && e.value < t->value);
    dish_call(c, A_DISH_UNLOCK, mgr + 0x28, 0);
    return other;
}
// One pouch for all: what a save has of it comes from the partners, nothing is owed.
static void sg_shared(StLog *l) {
    int w = 0;
    for (int i = 0; i < l->n_owed; i++) {
        int k = st_find(&l->ledger, l->owed[i].tid);
        if (k < 0 || !st_ground(&l->ledger.t[k])) l->owed[w++] = l->owed[i];
    }
    l->n_owed = w;
}
// (lock held; the ledger is open and nothing is being saved)
static void sg_frame(StStore *s, bool saved_now) {
    int64_t t0 = time(NULL);
    int k = 0;
    for (; k < sg_n && s->log.file; k++) {
        if (sg_q[k].play != crc_of(s->log.owner.play)) continue;  // (noted in another playthrough)
        int g = sg_find(&s->log.ledger, ST_GIVER, sg_q[k].id, t0), r = sg_find(&s->log.ledger, ST_RECEIVER, sg_q[k].id, t0);
        switch (sg_q[k].op) {
            case SG_DROP: if (g < 0) sg_new(s, k, ST_GIVER, saved_now, t0); break;
            case SG_TAKEN: if (g >= 0) sg_to(s, g, ST_DELIVERED, t0); break;
            case SG_GOT:
                if (g >= 0) sg_to(s, g, ST_REVERTED, t0);
                else if (r >= 0) sg_to(s, r, ST_DELIVERED, t0);
                else sg_new(s, k, ST_RECEIVER, saved_now, t0);
                break;
            case SG_BACK:
                if (g >= 0) sg_to(s, g, ST_DELIVERED, t0);
                else if (r >= 0) sg_to(s, r, ST_REVERTED, t0);
                break;
        }
    }
    memmove(sg_q, sg_q + k, (size_t)(sg_n -= k) * sizeof *sg_q);
}
