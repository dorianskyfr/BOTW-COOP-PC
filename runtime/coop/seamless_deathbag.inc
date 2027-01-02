// Seamless DEATHBAG: with personal pouches, a death takes nothing away.
//
// Found by the natural run of 2026-12-24: the host picked a club and a shield up, drowned and came back next to the
// partner with the pouch of the last save, while the world keeps those things taken (RELOADSYNC, gate.inc): lost for
// good. SINVRELOAD (sharedinv.inc) solves it for a shared pouch only. Here the player's own pouch, dishes and rupees go
// back to what they were at the death: got since the save comes back, used or sold since the save does not.
// A load the player chooses from the menu is not touched. SAVAGEWIND_COOP_DEATHBAG=0: off.
#include "../coop_deathbag.h"
#include "../coop_eatback.h"

static void hs_back_forget(void);  // (hostsave.inc)
static struct {
    BagItem item[BAG_MAX];
    CoopDish dish[COOP_DISH_MAX];
    int n, dn;
    int32_t rupees;
    bool have, rupees_ok;
    int state;  // 0: alive, 1: died, 2: the older save loads
    uint64_t next_ns;
} dbag;

// What the pouch and the rupees went into, or came from, once: a house's furniture, the great fairies, a villager's thanks.
// The save forgets it at a death: paid again, or given again. (Personal: the quests' own flags come back with RELOADSYNC.)
#include "seamless_paid.inc"
#define PAID_N ((int)(sizeof paid_flags / sizeof *paid_flags))
static struct {
    bool on[PAID_N];
    uint32_t crc[PAID_N], at[PAID_N];
    int32_t num[4];  // paid_num at the death (-1: not readable)
    BagPaid orb[BAG_PAID_MAX], seed[BAG_PAID_MAX];
    int orb_n, seed_n;
    BagPaidSeen orbs, seeds;
} paid = {.orbs = {.count = -1}, .seeds = {.count = -1}};
// Kilton's own money, the horse gear bought from him; the great fairies: how many, and what the next one asks.
static const char *const paid_num[4] = {"CurrentMamo", "Npc_MamonoShop_GameRomHorseReins_04", "Npc_MamonoShop_GameRomHorseSaddle_04",
                                        "FairyRevivalNum"};
static int32_t paid_fairy_price;
static void dbag_paid_forget(void) { paid.orb_n = paid.seed_n = 0, paid.orbs = paid.seeds = (BagPaidSeen){.count = -1}; }

// A bool flag whose place in the game's list (42 000 long) is remembered: gdt_get_bool looks through all of it.
static int gdt_get_bool_at(uint32_t *at, uint32_t crc, const char *name) {
    uint64_t mgr = LD64(A_GDT_MGR), tp = in_guest(mgr) ? LD64(mgr + 0xc00) : 0;
    uint64_t ptrs = in_guest(tp) ? LD64(tp + 0x10) : 0;
    if (!in_guest(ptrs)) return -1;
    uint32_t count = LD32(tp + 0x08);
    if (count > FLAG_MAX) count = FLAG_MAX;
    uint64_t f = *at < count ? LD64(ptrs + 8ull * *at) : 0;
    if (!in_guest(f) || LD32(f + 0xc) != crc) {
        uint32_t i = 0;
        for (; i < count; i++)
            if (in_guest(f = LD64(ptrs + 8ull * i)) && LD32(f + 0xc) == crc) break;
        if (i == count) return -1;
        *at = i;
    }
    const struct GdtQ *q = gdtq_n ? gdtq_find(name, false) : NULL;
    return q ? q->val : LD8(f + 0xb) & 1;
}
static void dbag_paid_find(void) {  // all of them in one look
    static uint8_t some[8192];
    uint64_t mgr = LD64(A_GDT_MGR), tp = in_guest(mgr) ? LD64(mgr + 0xc00) : 0;
    uint64_t ptrs = in_guest(tp) ? LD64(tp + 0x10) : 0;
    if (paid.crc[0] || !in_guest(ptrs)) return;
    for (int k = 0; k < PAID_N; k++) paid.crc[k] = crc_of(paid_flags[k]), some[paid.crc[k] & 8191] = 1;
    uint32_t count = LD32(tp + 0x08);
    for (uint32_t i = 0; i < count && i < FLAG_MAX; i++) {
        uint64_t f = LD64(ptrs + 8ull * i);
        uint32_t crc = in_guest(f) ? LD32(f + 0xc) : 0;
        if (!some[crc & 8191]) continue;
        for (int k = 0; k < PAID_N; k++) if (paid.crc[k] == crc) { paid.at[k] = i; break; }
    }
}
static int32_t paid_level(bool seed) {  // hearts and stamina wheels' fifths, or pouch slots; -1: not readable
    int32_t a = 0, b = 0, d = 0;
    if (seed) return gdt_get_s32("WeaponPorchStockNum", &a) && gdt_get_s32("BowPorchStockNum", &b) &&
                     gdt_get_s32("ShieldPorchStockNum", &d) ? a + b + d : -1;
    float stam = 0;
    return gdt_get_s32("MaxHartValue", &a) && sinv_gdt_get_f32("StaminaMax", &stam) ? a / 4 + (int32_t)lroundf(stam / 200) : -1;
}
static void dbag_paid_watch(uint64_t now) {
    int32_t orbs = pouch_count_of("Obj_DungeonClearSeal"), seeds = pouch_count_of("Obj_KorokNuts");
    int32_t ol = paid_level(false), sl = paid_level(true);
    if (orbs < 0 || seeds < 0 || ol < 0 || sl < 0) return;
    bag_paid_note(paid.orb, &paid.orb_n, &paid.orbs, orbs, ol, 4, true, now);  // (a partner's payment too: never more than the price)
    bag_paid_note(paid.seed, &paid.seed_n, &paid.seeds, seeds, sl, 0, !shared_inv_on(), now);
}
static void dbag_paid_died(void) {
    dbag_paid_find();
    for (int i = 0; i < PAID_N; i++) paid.on[i] = gdt_get_bool_at(&paid.at[i], paid.crc[i], paid_flags[i]) == 1;
    for (int i = 0; i < 4; i++) if (!gdt_get_s32(paid_num[i], &paid.num[i])) paid.num[i] = -1;
    if (!gdt_get_s32("AmountRupeeForNextRevivalFountain", &paid_fairy_price)) paid_fairy_price = -1;
}
static void dbag_paid_back(Cpu *c) {
    int n = 0;
    int32_t v = 0;
    for (int i = 0; i < PAID_N; i++)
        if (paid.on[i] && gdt_get_bool_at(&paid.at[i], paid.crc[i], paid_flags[i]) == 0 && gdt_set_bool(c, paid_flags[i], true)) n++;
    for (int i = 0; i < 4; i++) {
        if (paid.num[i] < 0 || !gdt_get_s32(paid_num[i], &v) || v == paid.num[i] || (i == 3 && v > paid.num[i])) continue;
        gdt_set_s32(c, paid_num[i], paid.num[i]), n++;
        if (i == 3 && paid_fairy_price >= 0) gdt_set_s32(c, "AmountRupeeForNextRevivalFountain", paid_fairy_price);
    }
    if (n) LOG("[seamless] deathbag: %d things paid for or given once since the save: still so\n", n);
}
// The copy of the death gets back what was paid for upgrades the save does not have. One pouch for all: it goes into that
// one, the others are told as of anything we find.
static void dbag_paid_refund(Cpu *c, const char *name, BagPaid *p, int *pn, bool seed) {
    int32_t level = paid_level(seed), back = *pn && level >= 0 ? bag_paid_back(p, pn, level) : 0;
    BagRefund to = bag_refund(shared_inv_on(), sinv_restored, seed ? sinv_pouch_on() : shared_prog_on(), coop_net_players(5.0) > 0);
    if (!back || to == BAG_REFUND_NONE) return;
    if (to == BAG_REFUND_SHARED) sinv_pouch_add(c, name, back, NULL, 0);
    else {
        int i = 0;
        while (i < dbag.n && strcmp(dbag.item[i].name, name)) i++;
        if (i == BAG_MAX) return;
        if (i == dbag.n) {
            dbag.item[dbag.n++] = (BagItem){.type = 9};
            snprintf(dbag.item[i].name, sizeof dbag.item[i].name, "%s", name);
        }
        dbag.item[i].count += back;
    }
    LOG("[seamless] deathbag: %s x%d paid for an upgrade the save does not have: back\n", name, (int)back);
}
static void cb_back_forget(void);  // (seamless_crashbag.inc)
static void dbag_forget(void) { cb_back_forget(), dbag.state = 0, dbag.have = false, dbag.next_ns = 0, dbag_paid_forget(); }
// (seamless_onepouch.inc) A save we choose loads and we stay with the group's pouch: what was paid for with it stays paid, and
// what is ours alone comes back, as after a death. begins: the flags are still those of before.
static void dbag_load_begins(void) { if (!dbag.state) dbag_paid_died(); }
static void dbag_load_chosen(void) { if (dbag.have) dbag.state = 2; }
static void dbag_soon(void) { dbag.next_ns = 0; }  // (a share was taken: copied again before we can die)
static bool dbag_returning(void) { return dbag.state != 0; }  // (a death: the pouch comes back from here, not from the journal)
// Things there is one of, given by a scene or a chest whose flag comes back with the world's after a death: the game would
// not give them again (the paraglider, the Master Sword, the Thunder Helm to bring back, Hestu's maracas and thanks).
static bool dbag_single(const char *name) {
    static const char *const one[] = {"PlayerStole2", "Weapon_Sword_070", "Obj_Armor_115_Head", "Obj_Maracas", "Obj_ProofKorok",
                                      "Obj_ProofBook", "Obj_ProofGiantKiller", "Obj_ProofGolemKiller",
                                      "Obj_ProofSandwormKiller", "Get_TwnObj_DLC_MemorialPicture_A_01"};
    for (int i = 0; i < (int)(sizeof one / sizeof *one); i++)
        if (!strcmp(name, one[i])) return true;
    return false;
}
// (not in the shared pouch either: the wood Hudson and others ask for)
static bool dbag_own(const char *name) { return dbag_single(name) || !strcmp(name, "Obj_FireWoodBundle"); }
static int dbag_read(BagItem *out) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    if (!in_guest(mgr)) return -1;
    uint64_t head = mgr + 0x68, node = LD64(head + 8);
    int n = 0;
    for (int step = 0; step < 1000 && in_guest(node) && node != head; step++, node = LD64(node + 8)) {
        uint64_t item = node - (int32_t)LD32(head + 0x14);
        StTrade t;
        if (!st_read(item, &t, NULL) || !(sharedinv_handles_name(t.item) || dbag_own(t.item))) continue;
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
// (EATBACK, coop_eatback.h) The pouch as counts by name, its dishes too: the ingredients in any order are the same dish.
static struct {
    BagItem ate[BAG_MAX], last[BAG_MAX], loaded[BAG_MAX];
    int an, ln, dn;
    uint8_t seq;
} dback;
static bool dback_on(void) { static int on = -1; return sw_on_c(EATBACK, &on); }
static void dback_dish_key(const CoopDish *d, char out[64]) {
    CoopDish x = *d;
    for (int i = 1; i < COOP_DISH_INGREDIENTS; i++)
        for (int j = i; j > 0 && x.ingredient[j - 1] > x.ingredient[j]; j--) {
            __typeof__(x.ingredient[0]) t = x.ingredient[j];
            x.ingredient[j] = x.ingredient[j - 1], x.ingredient[j - 1] = t;
        }
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < sizeof x; i++) h = (h ^ ((const uint8_t *)&x)[i]) * 1099511628211ull;
    snprintf(out, 64, "dish:%016llx", (unsigned long long)h);
}
static int dback_list(BagItem *out, const BagItem *item, int n, const CoopDish *dish, int dn) {
    int w = 0;
    for (int i = 0; i < n && w < BAG_MAX; i++) if (bag_edible(item[i].name)) out[w++] = item[i];
    for (int i = 0; i < dn && w < BAG_MAX; i++) out[w] = (BagItem){.count = 1}, dback_dish_key(&dish[i], out[w++].name);
    return w;
}
static void dback_look(void) {  // (with each new copy of the pouch)
    static BagItem cur[BAG_MAX];
    if (!dback_on() || dbag.n < 0 || dbag.dn < 0) return;
    int n = dback_list(cur, dbag.item, dbag.n, dbag.dish, dbag.dn);
    bag_ate_note(dback.ate, &dback.an, dback.last, dback.ln, cur, n, (uint8_t)(eat_tx.seq - dback.seq));
    memcpy(dback.last, cur, sizeof cur), dback.ln = n, dback.seq = eat_tx.seq;
}
static void dback_saved(void) { dback.an = 0; }  // (the new save is without them)
static void dback_loaded(void) {  // (the older save's pouch, before anything is done with it)
    static BagItem raw[BAG_MAX];
    CoopDish d[COOP_DISH_MAX];
    if (dback.dn >= 0 || !dback_on()) return;
    int n = dbag_read(raw), dn = sinv_dish_read(d);
    if (n >= 0 && dn >= 0) dback.dn = dback_list(dback.loaded, raw, n, d, dn);
}
static void cr_want(void);  // (seamless_given.inc)
static void dbag_restore(Cpu *c) {
    static BagItem cur[BAG_MAX], add[BAG_MAX], del[BAG_MAX];
    int an = 0, dn = 0, bad = 0;
    dbag_paid_back(c);
    dbag_paid_refund(c, "Obj_DungeonClearSeal", paid.orb, &paid.orb_n, false);
    dbag_paid_refund(c, "Obj_KorokNuts", paid.seed, &paid.seed_n, true);
    paid.orbs = paid.seeds = (BagPaidSeen){.count = -1};  // (counted from the pouch as it is after this)
    {
        int cn = dbag_read(cur), dead = dbag.n;
        if (shared_inv_on() && cn >= 0) {  // (one pouch for all comes back from the partners, SINVRELOAD: not these)
            int w = 0;
            for (int i = 0; i < cn; i++) if (dbag_own(cur[i].name)) cur[w++] = cur[i];
            cn = w, w = 0;
            for (int i = 0; i < dead; i++) if (dbag_own(dbag.item[i].name)) dbag.item[w++] = dbag.item[i];
            dead = dbag.n = w;  // (the copy may serve again: a second death on the way back)
        }
        if (cn < 0) {
            LOG("[seamless] deathbag: the pouch cannot be read: left as the save has it\n");
            return;
        }
        for (int i = 0; dback.dn > 0 && i < dead; i++)  // (EATBACK: eaten since the load)
            if (bag_first(dbag.item, i)) {
                int32_t d = bag_gone_since(dback.loaded, dback.dn, cur, cn, dbag.item[i].name);
                dbag.item[i].count = d < dbag.item[i].count ? dbag.item[i].count - d : 0;
            }
        bag_diff(dbag.item, dead, cur, cn, add, &an, del, &dn);
        if (bag_doubtful(dbag.item, dead, cur, cn)) {
            LOG("[seamless] deathbag: %d kinds of %d used up since the save, not believed: nothing is taken\n", dn, cn);
            dn = 0;
        }
        for (int i = 0; i < dn; i++) {  // (first: room for the rest)
            int32_t keep = dback_on() ? bag_ate_keep(dback.ate, dback.an, del[i].name, del[i].count) : 0;
            if (keep) LOG("[seamless] deathbag: %s x%d eaten since the save: back, as in the game\n", del[i].name, keep);
            if (!(del[i].count -= keep)) continue;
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
        int cn = sinv_dish_read(cur_d), added = 0, gone = 0, kept = 0, failed = 0;
        static BagItem now_l[BAG_MAX];
        int nl = cn >= 0 ? dback_list(now_l, NULL, 0, cur_d, cn) : 0;
        char key[64];
        for (int i = 0; i < cn; i++) {
            int j = 0;
            while (j < dbag.dn && (used[j] || !dish_same(&cur_d[i], &dbag.dish[j]))) j++;
            dback_dish_key(&cur_d[i], key);
            if (j < dbag.dn) used[j] = true;
            else if (dback_on() && bag_ate_keep(dback.ate, dback.an, key, 1)) kept++;
            else if (dish_remove(c, mgr, &cur_d[i])) gone++;
        }
        for (int j = 0; j < dbag.dn && cn >= 0; j++) {
            if (used[j]) continue;
            dback_dish_key(&dbag.dish[j], key);
            if (dback.dn > 0 && bag_gone_since(dback.loaded, dback.dn, now_l, nl, key) > 0) {  // (EATBACK: eaten since the load)
                bag_count_add(now_l, &nl, key, 1);
                continue;
            }
            if (dish_add(c, mgr, &dbag.dish[j])) added++;
            else failed++, LOG("[seamless] deathbag: dish %s (effect %d) could not be given back\n", dbag.dish[j].name, (int)dbag.dish[j].effect);
        }
        bad += failed;
        sharedinv_dish_resync();
        if (added || gone || kept || failed)
            LOG("[seamless] deathbag: %d dishes back, %d eaten since the save kept, %d given or thrown since taken, %d failed\n",
                added, kept, gone, failed);
    }
    int32_t r = 0;
    if (!shared_rupees_on() && dbag.rupees_ok && sinv_rupee_now(&r) && r != dbag.rupees) {
        sinv_rupee_to(c, dbag.rupees);
        LOG("[seamless] deathbag: rupees %d -> %d\n", (int)r, (int)dbag.rupees);
    }
    dback.an = dback.ln = 0, dback.dn = -1, dback.seq = eat_tx.seq;
    st_owed_back();
    if (an || dn || dbag.dn > 0) cr_want();  // (what is back is in no save yet)
    LOG("[seamless] deathbag: back from a death: %d kinds back, %d taken, %d failed\n", an, dn, bad);
}
static bool dbag_owed(void) {  // (G6 puts the loaded save right itself first; what it cannot yet does not hold us up)
    if (!st_enabled() || shared_inv_on()) return false;
    if (!st_enter()) return true;  // (the ledger's receipt is being written: next frame)
    bool o = false;
    for (int i = 0; i < st_store.log.n_owed; i++) o |= !st_store.log.owed[i].tried;
    pthread_mutex_unlock(&st_lock);
    return o;
}
static void dg_pouch(const BagItem *now_l, int n);
static void cb_note(uint64_t now), cb_give(Cpu *c, uint64_t now), cb_idle(bool world, uint64_t now), cb_load(int slot);  // (seamless_crashbag.inc)
static bool cb_coming(void), cb_ready(uint64_t now);
static void dbag_frame(Cpu *c, uint64_t now) {
    static int on_c = -1;
    if (!sw_on_c(DEATHBAG, &on_c)) return;
    if (dbag.state == 0) {
        if (revive.pending) {
            if (dbag.have) dbag.state = 1, dbag_paid_died();
            return;
        }
        if (trial_on() || framepace_in_event() || reload_guard()) return;  // (TRIALBAG: the copy of before stays; the save's pouch already)
        if (st_moved) dbag.next_ns = 0, st_moved = false;
        if (now < dbag.next_ns || !local_in_world() || !downed_is_alive() || !sj_restore_checked()) return;
        uint64_t pi = player_info_ptr(), a = pi ? LD64(pi + 0x60) : 0;
        if (!in_guest(a) || (int32_t)LD32(a + 0x848) <= 0) return;
        dbag.next_ns = now + 250000000ull;
        dbag.n = dbag_read(dbag.item);
        dbag_paid_watch(now);
        dbag.dn = sinv_dish_read(dbag.dish);
        dbag.rupees_ok = sinv_rupee_now(&dbag.rupees);
        dbag.have = dbag.n >= 0;
        if (st_enabled()) st_owed_note();
        dback_look(), dback.dn = -1;
        dg_pouch(dbag.item, dbag.n);  // (seamless_diag.inc)
        cb_note(now);
        return;
    }
    if (dbag.state == 1) {
        if (!last_local.world_since_ns) dbag.state = 2;
        else if (!revive.pending) dbag.state = 0;  // (helped up by the partner: nothing was loaded)
        return;
    }
    if (last_local.world_since_ns && local_in_world() && sj_restore_checked()) dback_loaded();
    // (not after revive.pending: the way back to the partner takes ten seconds, and what is picked up meanwhile would count
    // as "used since". The copy is kept until then: a second death on the way loses nothing either.)
    if (!last_local.world_since_ns || !last_local.placed_since_ns || !sj_free() || spawn_hold() || !sj_restore_checked() ||
        now - last_local.placed_since_ns < 1000000000ull || dbag_owed() ||
        op_load || (sinv_reload && shared_inv_on()) || (cb_coming() && (coop_save_busy() || !cb_ready(now)))) return;  // (one pouch for all comes back first)
    cb_give(c, now);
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
        cb_load((int)LD32(gsm + HS_GSM_SLOT)), sl_loaded((int)LD32(gsm + HS_GSM_SLOT)), sm_forget(), fk_forget(), hs_back_forget();
    }
    cb_idle(!scene && local_in_world(), now);
    if (dbag.state != 2 || scene || !local_in_world() || local_paused() || event_running() || spawn_hold()) { calm_ns = 0; return; }
    if (!calm_ns) calm_ns = now;
    if (now - calm_ns < 3000000000ull) return;
    calm_ns = 0;
    LOG("[seamless] deathbag: co-op ended while we came back from a death: finished now\n");
    revive.pending = false;
    reloadsync_apply(c, now);
    if (cb_coming() && !cb_ready(now)) { dbag_forget(); return; }
    cb_give(c, now);
    dbag.state = 0;
    dbag_restore(c);
}
