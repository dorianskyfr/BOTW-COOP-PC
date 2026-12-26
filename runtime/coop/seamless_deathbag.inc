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

static bool dbag_returning(void) { return dbag.state != 0; }  // (a death: the pouch comes back from here, not from the journal)
static int dbag_read(BagItem *out) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr)) return -1;
    uint64_t head = mgr + 0x68, node = LD64(head + 8);
    int n = 0;
    for (int step = 0; step < 1000 && in_guest(node) && node != head; step++, node = LD64(node + 8)) {
        uint64_t item = node - (int32_t)LD32(head + 0x14);
        StTrade t;
        // (the paraglider: its flag comes back with the world's after a death, so the king would not give it again)
        if (!st_read(item, &t, NULL) || !(sharedinv_handles_name(t.item) || !strcmp(t.item, "PlayerStole2"))) continue;
        if (n == BAG_MAX) return -1;
        out[n] = (BagItem){.type = t.type, .value = t.value, .mod = t.mod, .modval = t.modval};
        snprintf(out[n].name, sizeof out[n].name, "%s", t.item);
        out[n].count = bag_equipment(&out[n]) || !strcmp(t.item, "PlayerStole2") ? 1 : t.value;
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
    if (!shared_inv_on()) {
        int cn = dbag_read(cur);
        if (cn < 0) {
            LOG("[seamless] deathbag: the pouch cannot be read: left as the save has it\n");
            return;
        }
        bag_diff(dbag.item, dbag.n, cur, cn, add, &an, del, &dn);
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
