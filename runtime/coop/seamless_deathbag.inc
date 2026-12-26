// Seamless DEATHBAG: with personal pouches, a death takes nothing away.
//
// Found by the natural run of 2026-12-24: the host picked a club and a shield up, drowned and came back next to the
// partner with the pouch of the last save, while the world keeps those things taken (RELOADSYNC, gate.inc): lost for
// good. SINVRELOAD (sharedinv.inc) solves it for a shared pouch only. Here the player's own pouch, dishes and rupees go
// back to what they were at the death: got since the save comes back, used or sold since the save does not.
// A load the player chooses from the menu is not touched. SAVAGEWIND_COOP_DEATHBAG=0: off.
#include "../coop_deathbag.h"

static struct {
    BagItem item[BAG_MAX];
    CoopDish dish[COOP_DISH_MAX];
    int n, dn;
    int32_t rupees;
    bool have, rupees_ok;
    int state;  // 0: alive, 1: died, 2: the older save loads
    uint64_t next_ns;
} dbag;

static void dbag_forget(void) { dbag.state = 0, dbag.have = false, dbag.next_ns = 0; }
static void dbag_soon(void) { dbag.next_ns = 0; }  // (a share was taken: copied again before we can die)
static bool dbag_returning(void) { return dbag.state != 0; }  // (a death: the pouch comes back from here, not from the journal)
// Things there is one of, given by a scene or a chest whose flag comes back with the world's after a death: the game would
// not give them again (the paraglider, the Master Sword, the Thunder Helm to bring back, Hestu's maracas and thanks).
static bool dbag_single(const char *name) {
    static const char *const one[] = {"PlayerStole2", "Weapon_Sword_070", "Obj_Armor_115_Head", "Obj_Maracas", "Obj_ProofKorok"};
    for (int i = 0; i < (int)(sizeof one / sizeof *one); i++)
        if (!strcmp(name, one[i])) return true;
    return false;
}
static int dbag_read(BagItem *out) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr)) return -1;
    uint64_t head = mgr + 0x68, node = LD64(head + 8);
    int n = 0;
    for (int step = 0; step < 1000 && in_guest(node) && node != head; step++, node = LD64(node + 8)) {
        uint64_t item = node - (int32_t)LD32(head + 0x14);
        StTrade t;
        if (!st_read(item, &t, NULL) || !(sharedinv_handles_name(t.item) || dbag_single(t.item))) continue;
        if (n == BAG_MAX) return -1;
        out[n] = (BagItem){.type = t.type, .value = t.value, .mod = t.mod, .modval = t.modval};
        snprintf(out[n].name, sizeof out[n].name, "%s", t.item);
        out[n].count = bag_equipment(&out[n]) || dbag_single(t.item) ? 1 : t.value;
        n++;
    }
    return n;
}
static StTrade dbag_trade(const BagItem *b) {
    StTrade t = {.type = b->type, .count = b->count, .value = b->value, .mod = b->mod, .modval = b->modval};
    snprintf(t.item, sizeof t.item, "%s", b->name);
    return t;
}
static bool dbag_put(Cpu *c, const BagItem *b) {
    if (bag_equipment(b)) {
        StTrade t = dbag_trade(b);
        if (st_put(c, &t)) return true;
    }
    bool ok = sinv_pouch_add(c, b->name, b->count, NULL, 0) == b->count;  // (stacks, armour)
    sinv_sync_other_baselines(b->name, pouch_count_of(b->name));
    return ok;
}
static bool dbag_take(Cpu *c, const BagItem *b) {
    if (bag_equipment(b)) {
        StTrade t = dbag_trade(b);
        return st_take(c, &t, false);
    }
    bool ok = sinv_pouch_remove(c, b->name, b->count) == b->count;
    sinv_sync_other_baselines(b->name, pouch_count_of(b->name));
    return ok;
}
static void dbag_restore(Cpu *c) {
    static BagItem cur[BAG_MAX], add[BAG_MAX], del[BAG_MAX];
    int an = 0, dn = 0, bad = 0;
    {
        int cn = dbag_read(cur), dead = dbag.n;
        if (shared_inv_on() && cn >= 0) {  // (one pouch for all comes back from the partners, SINVRELOAD: not these)
            int w = 0;
            for (int i = 0; i < cn; i++) if (dbag_single(cur[i].name)) cur[w++] = cur[i];
            cn = w, w = 0;
            for (int i = 0; i < dead; i++) if (dbag_single(dbag.item[i].name)) dbag.item[w++] = dbag.item[i];
            dead = dbag.n = w;  // (the copy may serve again: a second death on the way back)
        }
        if (cn < 0) {
            LOG("[seamless] deathbag: the pouch cannot be read: left as the save has it\n");
            return;
        }
        bag_diff(dbag.item, dead, cur, cn, add, &an, del, &dn);
        if (bag_doubtful(cur, cn, del, dn)) {
            LOG("[seamless] deathbag: %d kinds of %d used up since the save, not believed: nothing is taken\n", dn, cn);
            dn = 0;
        }
        for (int i = 0; i < dn; i++) {  // (first: room for the rest)
            bool ok = dbag_take(c, &del[i]);
            bad += !ok;
            LOG("[seamless] deathbag: %s x%d used since the save: taken%s\n", del[i].name, del[i].count, ok ? "" : " (FAILED)");
        }
        for (int i = 0; i < an; i++) {
            bool ok = dbag_put(c, &add[i]);
            bad += !ok;
            LOG("[seamless] deathbag: %s x%d got since the save: back%s\n", add[i].name, add[i].count, ok ? "" : " (FAILED)");
        }
    }
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!shared_dish_on() && dbag.dn >= 0 && in_guest(mgr)) {
        CoopDish cur_d[COOP_DISH_MAX];
        bool used[COOP_DISH_MAX] = {false};
        int cn = sinv_dish_read(cur_d), added = 0, gone = 0;
        for (int i = 0; i < cn; i++) {
            int j = 0;
            while (j < dbag.dn && (used[j] || !dish_same(&cur_d[i], &dbag.dish[j]))) j++;
            if (j < dbag.dn) used[j] = true;
            else if (dish_remove(c, mgr, &cur_d[i])) gone++;
        }
        for (int j = 0; j < dbag.dn && cn >= 0; j++)
            if (!used[j] && dish_add(c, mgr, &dbag.dish[j])) added++;
        sharedinv_dish_resync();
        if (added || gone) LOG("[seamless] deathbag: %d dishes back, %d eaten since the save taken\n", added, gone);
    }
    int32_t r = 0;
    if (!shared_rupees_on() && dbag.rupees_ok && sinv_rupee_now(&r) && r != dbag.rupees) {
        sinv_rupee_to(c, dbag.rupees);
        LOG("[seamless] deathbag: rupees %d -> %d\n", (int)r, (int)dbag.rupees);
    }
    LOG("[seamless] deathbag: back from a death: %d kinds back, %d taken, %d failed\n", an, dn, bad);
}
static bool dbag_owed(void) {  // (G6 puts the loaded save right itself first)
    if (!st_enabled()) return false;
    pthread_mutex_lock(&st_lock);
    bool o = st_store.log.n_owed != 0;
    pthread_mutex_unlock(&st_lock);
    return o;
}
static void dbag_frame(Cpu *c, uint64_t now) {
    static int on_c = -1;
    if (!sw_on_c(DEATHBAG, &on_c)) return;
    if (dbag.state == 0) {
        if (revive.pending) {
            if (dbag.have) dbag.state = 1;
            return;
        }
        if (trial_on() || framepace_in_event()) return;  // (TRIALBAG: the copy of before stays)
        if (now < dbag.next_ns || !local_in_world() || !downed_is_alive() || !sj_restore_checked()) return;
        uint64_t pi = player_info_ptr(), a = pi ? LD64(pi + 0x60) : 0;
        if (!in_guest(a) || (int32_t)LD32(a + 0x848) <= 0) return;
        dbag.next_ns = now + 250000000ull;
        dbag.n = dbag_read(dbag.item);
        dbag.dn = sinv_dish_read(dbag.dish);
        dbag.rupees_ok = sinv_rupee_now(&dbag.rupees);
        dbag.have = dbag.n >= 0;
        return;
    }
    if (dbag.state == 1) {
        if (!last_local.world_since_ns) dbag.state = 2;
        else if (!revive.pending) dbag.state = 0;  // (helped up by the partner: nothing was loaded)
        return;
    }
    // (not after revive.pending: the way back to the partner takes ten seconds, and what is picked up meanwhile would count
    // as "used since". The copy is kept until then: a second death on the way loses nothing either.)
    if (!last_local.world_since_ns || !last_local.placed_since_ns || !sj_free() || spawn_hold() || !sj_restore_checked() ||
        now - last_local.placed_since_ns < 1000000000ull || dbag_owed()) return;
    dbag.state = 0;
    dbag_restore(c);
}

// Every frame co-op is not running. A save loaded alone is another game: no chest flag, pouch or waiting share of the
// session is put over it once co-op is back. And a pouch that was on its way back after a death when the connection went
// is given back now, with the flags it goes with: an hour later it would undo that hour.
static void shares_idle(Cpu *c) {
    static bool seen;
    static uint64_t calm_ns;
    uint64_t gsm = LD64(SV_GSM_PTR), now = plat_now_ns();
    if (!in_guest(gsm)) return;
    bool scene = LD32(HS_SCENE_STATE) != 0;
    if (!scene) seen = false;
    else if (!seen && LD32(gsm + HS_GSM_STATE) == 5) {
        seen = true;
        shares_forget();
    }
    if (dbag.state != 2 || scene || !local_in_world() || local_paused() || event_running() || spawn_hold()) { calm_ns = 0; return; }
    if (!calm_ns) calm_ns = now;
    if (now - calm_ns < 3000000000ull) return;
    calm_ns = 0;
    LOG("[seamless] deathbag: co-op ended while we came back from a death: finished now\n");
    revive.pending = false;
    reloadsync_apply(c, now);
    dbag.state = 0;
    dbag_restore(c);
}
