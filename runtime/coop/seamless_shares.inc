// Part of runtime/coop.c (included by gate.inc before world_event, same translation unit).
// (BOTW Seamless Coop, SHAREPARK) A partner's chest, placed item or shrine clear, with what it gave: all of it here, or
// nothing of it. Tests: tests/test_coop_share_idempotency.c (s2 to s8).
//
// The flag ("this chest is open") was set at once and the item queued while we stood in a menu, a scene or a shrine. A save
// made in between had the chest open without its item (lost for good), and an older save loaded in between had the chest
// shut and got the item (opened again: twice). The share now waits whole: flag and items go in in the same frame.
// SAVAGEWIND_COOP_SHAREPARK=0: off, as before.
#define SP_MAX 256
static bool dbag_returning(void);  // (seamless_deathbag.inc: the pouch of before a death is not back yet)
static int sinv_reload;  // (sharedinv.inc)
static void dbag_forget(void), dbag_soon(void);
static bool hostsave_on(void);  // (hostsave.inc)
static void sp_twin_item(const EvItem *it, int origin);
static struct SharePark {
    bool used, orb;            // orb: a shrine's clear, had while we are in a shrine
    int origin, n;
    uint32_t seq;
    int32_t had;               // orb: the orbs we came in with (-1: another shrine's)
    EvWorld w;
    EvItem it[ACQ_ITEMS + 2];  // (+ rupees, small keys)
} sp_q[SP_MAX];
static int sp_n, sp_rx[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // (the held share each player's next items belong to)
static uint32_t sp_seq;
static uint64_t sp_calm_ns;
static int sp_twin_rx[8];  // (1 + the sp_twin each player's next items belong to)
static bool sp_replaying;  // (its distance was checked when it came)
static bool sp_on(void) {
    static int on = -1;
    return sw_on_c(SHAREPARK, &on) && menushare_on();
}
// A player's next share: the items to come are no longer the last one's. (-1: a Korok of ours put back, nobody's.)
static void sp_next_share(int origin) {
    if (origin < 0) return;
    if (!sp_replaying) sp_rx[origin & 7] = -1;
    sp_twin_rx[origin & 7] = 0;
}
// (not while creations alone are held back after a refusal: we walk about then, and what the partner took would still lie here)
static bool sp_busy(void) { return local_paused() || (spawn_hold() && event_running()) || dbag_returning() || !downed_is_alive() || trial_on(); }
// The shrine we stand in was cleared by a partner, its flag waits (gate.inc leave_follow)
static bool sp_waits(const char *flag) {
    for (int k = 0; k < SP_MAX && sp_n; k++)
        if (sp_q[k].used && !strcmp(sp_q[k].w.flag, flag)) return true;
    return false;
}
// Fewer orbs than when we came in (a trade at a statue, an older save): what our own scene gives counts from there.
static void sp_orbs_now(int32_t orbs) {
    for (int k = 0; k < SP_MAX && sp_n; k++)
        if (sp_q[k].used && sp_q[k].had > orbs) sp_q[k].had = orbs;
}
static bool sp_hold(const EvWorld *w, int origin, const char *area) {
    if (origin < 0 || sp_replaying || !sp_on()) return false;
    bool orb = !w->hashid && !strncmp(w->flag, "Clear_Dungeon", 13) && !strncmp(area, "CDungeon/", 9) && sw_on(ORBWAIT) &&
               !shared_inv_on();
    if (!orb && !(w->hashid && sp_busy())) return false;
    bool same = orb && !strcmp(w->flag + 6, area + 9);
    if (orb && !same && sp_n >= SP_MAX / 2) return false;  // (a whole list of cleared shrines, Shared progression)
    int k = 0;
    while (k < SP_MAX && sp_q[k].used) k++;
    if (k == SP_MAX) {
        LOG("[seamless] share %s from player %d: %d wait already: taken at once\n", w->flag, origin, sp_n);
        return false;
    }
    sp_q[k] = (struct SharePark){.used = true, .orb = orb, .origin = origin, .seq = ++sp_seq, .w = *w,
                                 .had = !same ? -1 : orb_enter.area == crc_of(area) ? orb_enter.had
                                                                               : pouch_count_of("Obj_DungeonClearSeal")};
    sp_n++, sp_rx[origin & 7] = k;
    LOG("[seamless] share %s from player %d waits with its items (%s)\n", w->flag, origin,
        orb ? "we are in a shrine" : local_paused() ? "menu open" : "busy");
    return true;
}
static bool sp_item(const EvItem *it, int origin) {  // (its name with a weapon's bonus behind it, as it came)
    int k = origin < 0 || sp_replaying ? -1 : sp_rx[origin & 7];
    if (k < 0) {
        sp_twin_item(it, origin);
        return false;
    }
    struct SharePark *p = &sp_q[k];
    if (p->n < (int)(sizeof p->it / sizeof *p->it)) p->it[p->n++] = *it;
    else LOG("[seamless] share %s: %.40s x%d NOT kept with it\n", p->w.flag, it->name, it->count);
    return true;
}
static void world_event_from(Cpu *c, uint16_t type, const uint8_t *data, int len, int origin);
static void give_shared_item(Cpu *c, const char *name, int count);
static void sp_replay(Cpu *c, int k, int32_t orbs) {
    struct SharePark p = sp_q[k];
    int o = p.origin & 7;
    bool last = sp_rx[o] == k;  // (an item of it still on its way goes the usual way after this)
    bool taken = peer_ev_taken[o], chest = peer_ev_chest[o], done = peer_ev_clear_done[o], map = peer_ev_map[o];
    char name[16];
    memcpy(name, peer_ev_clear_name[o], sizeof name);
    if (last) sp_rx[o] = -1;
    sp_q[k].used = false, sp_n--;
    char area[96];
    for (int i = 0; i < p.n; i++)
        if (!strcmp(p.it[i].name, FOUND_KEY_NAME) && p.w.area != local_area(area, sizeof area)) {
            LOG("[seamless] share %s: its small key counts only there and we left: that chest stays shut here\n", p.w.flag);
            return;
        }
    int flag = gdt_get_bool(p.w.flag);
    bool own_orb = flag == 1 && p.orb && p.had >= 0 && orbs > p.had, orb_done = own_orb;
    LOG("[seamless] share %s from player %d: taken now, %d items%s%s\n", p.w.flag, p.origin, p.n,
        flag == 1 ? " (its flag is on here already)" : "", own_orb ? " (our own scene gave our orb)" : "");
    sp_replaying = true;
    world_event_from(c, EV_WORLD, (const uint8_t *)&p.w, (int)sizeof p.w, p.origin);
    for (int i = 0; i < p.n; i++) {
        if (p.orb && !strcmp(p.it[i].name, "Obj_DungeonClearSeal")) {
            // (the flag may have come on by the shared progress alone: then its orb is still owed)
            if (own_orb || (flag == 1 && p.had < 0)) continue;
            orb_done = true;
            orbcatch_orb(p.w.flag + 6);
            give_shared_item(c, p.it[i].name, p.it[i].count);
            continue;
        }
        world_event_from(c, EV_ITEM, (const uint8_t *)&p.it[i], (int)sizeof p.it[i], p.origin);
    }
    sp_replaying = false;
    for (int i = 0; i < SP_MAX && orb_done; i++)  // (another partner's clear of the same shrine: one orb in all)
        if (sp_q[i].used && sp_q[i].orb && !strcmp(sp_q[i].w.flag, p.w.flag)) {
            sp_q[i].used = false, sp_n--;
            for (int r = 0; r < 8; r++)
                if (sp_rx[r] == i) sp_rx[r] = -1;
        }
    if (last) return;
    peer_ev_taken[o] = taken, peer_ev_chest[o] = chest, peer_ev_clear_done[o] = done, peer_ev_map[o] = map;
    memcpy(peer_ev_clear_name[o], name, sizeof name);
}
static void sp_frame(Cpu *c, uint64_t now) {
    if (!sp_n) return;
    char area[96];
    if (!local_in_world() || sp_busy() || coop_save_busy()) { sp_calm_ns = 0; return; }
    if (!sp_calm_ns) sp_calm_ns = now;
    if (now - sp_calm_ns < MENU_SHARE_SETTLE_NS) return;
    local_area(area, sizeof area);
    bool shrine = !strncmp(area, "CDungeon", 8);
    int32_t orbs = pouch_count_of("Obj_DungeonClearSeal");
    for (int done = 0; done < 16; done++) {  // (in the order they came)
        int k = -1;
        for (int i = 0; i < SP_MAX; i++)
            if (sp_q[i].used && !(sp_q[i].orb && shrine) && (k < 0 || sp_q[i].seq < sp_q[k].seq)) k = i;
        if (k < 0) return;
        sp_replay(c, k, orbs);
    }
}
// The flag of each player's last share taken here: the small key that comes with it is the save's, like its chest.
static char sp_last_flag[8][80];
static void sp_note_flag(const char *flag, int origin) { snprintf(sp_last_flag[origin & 7], sizeof sp_last_flag[0], "%s", flag), dbag_soon(); }
static void sp_keys_from(int origin) { session_flag_keys(sp_last_flag[origin & 7]); }

// ---- One pouch for all (Shared inventory): a chest two players open at the same moment gives its content once. Each game
// gave its own and passed it on: everyone had it twice. The player with the higher number puts theirs back. (Armor is
// paired by ARMORTWIN already.)
#define SP_TWIN_NS 60000000000ull
static struct { uint32_t hid; uint64_t ns; bool ours; int n, tn; EvItem it[ACQ_ITEMS], their[ACQ_ITEMS]; } sp_twin[8];
static int sp_twin_next;
static int32_t sinv_pouch_remove(Cpu *c, const char *name, int32_t count);  // (sharedinv.inc)
static int sp_twin_of(uint32_t hid, uint64_t now) {
    for (int i = 0; i < 8; i++)
        if (sp_twin[i].hid == hid && now - sp_twin[i].ns < SP_TWIN_NS) return i;
    int i = sp_twin_next;
    sp_twin_next = (i + 1) % 8;
    memset(&sp_twin[i], 0, sizeof sp_twin[i]);
    sp_twin[i].hid = hid, sp_twin[i].ns = now;
    return i;
}
static void sp_chest_ours(const EvWorld *w, const EvItem *items, int n) {
    if (!w->hashid || !strstr(w->flag, "_TBox_") || !shared_inv_on() || !sp_on()) return;
    int t = sp_twin_of(w->hashid, plat_now_ns());
    sp_twin[t].ours = true, sp_twin[t].n = n;
    memcpy(sp_twin[t].it, items, sizeof *items * (size_t)n);
}
static void sp_chest_theirs(const EvWorld *w, int origin) {
    if (!w->hashid || !strstr(w->flag, "_TBox_") || !shared_inv_on() || !sp_on() || origin < 0 || origin >= coop_net_my_id()) return;
    sp_twin_rx[origin & 7] = 1 + sp_twin_of(w->hashid, plat_now_ns());
}
// (what both chests gave, not what we picked up beside ours meanwhile)
static void sp_twin_item(const EvItem *it, int origin) {
    int t = origin < 0 ? 0 : sp_twin_rx[origin & 7];
    if (!t || sp_twin[t - 1].tn >= ACQ_ITEMS) return;
    struct WBonus b[WB_MAX];
    EvItem *to = &sp_twin[t - 1].their[sp_twin[t - 1].tn++];
    *to = *it;
    wb_unpack(to->name, sizeof to->name, b);
}
static void sp_reset(void) {
    memset(sp_q, 0, sizeof sp_q);
    memset(sp_twin, 0, sizeof sp_twin);
    memset(sp_twin_rx, 0, sizeof sp_twin_rx);
    sp_n = 0, sp_calm_ns = 0;
    for (int o = 0; o < 8; o++) sp_rx[o] = -1;
}
static void sp_twin_frame(Cpu *c) {
    for (int i = 0; i < 8; i++) {
        if (!sp_twin[i].ours || !sp_twin[i].tn || !local_in_world() || sp_busy() || framepace_in_event()) continue;
        for (int k = 0; k < sp_twin[i].n; k++) {
            struct WBonus b[WB_MAX];
            EvItem it = sp_twin[i].it[k];
            wb_unpack(it.name, sizeof it.name, b);
            if (!sharedinv_handles_name(it.name) || !strncmp(it.name, "Armor_", 6)) continue;
            int t = 0;
            while (t < sp_twin[i].tn && strcmp(sp_twin[i].their[t].name, it.name)) t++;
            if (t == sp_twin[i].tn || it.count <= 0) continue;
            sp_twin[i].it[k].count = 0;  // (once)
            int32_t took = sinv_pouch_remove(c, it.name, it.count < sp_twin[i].their[t].count ? it.count : sp_twin[i].their[t].count);
            LOG("[seamless] chest %u opened by two at once, one pouch: our %s x%d put back\n", sp_twin[i].hid, it.name, took);
        }
    }
}

// A save the player (or the host) chose to load, not a Game Over's: what was taken since is not to be put back over it
// after a later death (a chest set open whose item that save does not hold), and an item still queued belongs to a flag
// this save may not have (the journal gives a quest step back with its reward).
static void shares_save_loaded(void) {
    if (revive.pending && !revive.since_ns) return;  // (since_ns: back from it already, this load is another one)
    // (what waits is dropped whole: its chest or shrine is still to be done here. With one pouch for all its content is ours)
    // (with one pouch too when the host's save is everybody's: the pouch goes back with it)
    if (!shared_inv_on() || hostsave_on()) sp_reset();
    if (session_world_flag_n || menu_share_n || orb_wait.count || orb_wait.other)
        LOG("[seamless] a save is loaded: %d flags of this session and %d queued items forgotten\n", session_world_flag_n,
            menu_share_n);
    session_world_flag_n = 0, session_korok_max = -1, session_beast_loc = 0;
    dbag_forget();  // (a pouch still on its way back from a death is not for this save)
    sinv_reload = 0, revive.pending = false;  // (nor the shared one, nor the way back to the partner)
    menu_share_n = 0;
    memset(&orb_wait, 0, sizeof orb_wait);
    orb_enter.area = 0;
    memset(sp_twin, 0, sizeof sp_twin);
    memset(sp_twin_rx, 0, sizeof sp_twin_rx);
}
// Another game from here on (a restart, a save loaded with co-op off): nothing of the session is to be put over it.
static void shares_forget(void) {
    revive.pending = false;
    dbag_forget();
    trial_reset();
    sp_reset();
    shares_save_loaded();
}
