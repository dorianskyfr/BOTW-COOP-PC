// Seamless G6: the pouch side of a gift, on the game thread.
//
// Giver: INTENT written -> item taken from the pouch -> ESCROW written -> the game saves -> offered every 3 s until the
// receiver answers. Never before that save: a game that stops comes back with the item, and both would have it.
// Receiver: item put in the pouch -> DELIVERED written -> answered. A repeated offer only gets the same answer again.
// A game that stops in between loses nothing: the pouch only lasts through a save, and each save carries a receipt of the
// ledger it covers. On a load, what that save lacks (a gift received after it) or has in excess (an item given after it)
// is put right here (log.owed), without co-op too (st_solo_frame). An item to take away that is not there yet stays owed.
#include "../coop_trade.h"
#include "seamless_ground.h"

#define ST_ITEM_MODVAL 0x80  // PouchItem weapon data: the bonus's value, then its kind (WeaponModifier bits)
#define ST_ITEM_MOD 0x88

#define ST_OFFER_NS 3000000000ull
#define ST_ROOM_NS 5000000000ull
#define ST_OWED_NS 500000000ull    // what is owed is looked for this often: before the player can do much with it
#define ST_SAVE_NS 60000000000ull  // between two saves asked for a gift
static struct {
    CoopTradeItem list[COOP_TRADE_ROWS], want;
    int n, want_count, want_pid;
    bool pending;                 // want is a request
    uint32_t peers;               // players we can give to
    int waiting;
    bool blocked;                 // the loaded save has no receipt
    char status[160];
} st_ui;                          // (st_ui_lock) shared with the menu
static pthread_mutex_t st_ui_lock = PTHREAD_MUTEX_INITIALIZER;
static int st_dump;               // `coop trade`: write the list to the log at the next scan
static int st_cancel;             // the gifts asked back: those of the ledger's first st_cancel lines still on their way
static uint64_t st_next_offer, st_next_scan, st_next_owed, st_next_room, st_next_back, st_next_save;
static bool st_ask_save;          // a gift of ours waits for a save
static bool st_moved;             // G6 has changed the pouch: the deathbag's copy is taken again at once
static bool dbag_returning(void); // (seamless_deathbag.inc)

static void st_say(uint64_t now, const char *fmt, ...) {
    char s[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&st_ui_lock);
    static uint64_t last;
    bool same = !strcmp(s, st_ui.status) && now - last < 30000000000ull;
    if (!same) last = now;
    snprintf(st_ui.status, sizeof st_ui.status, "%s", s);
    pthread_mutex_unlock(&st_ui_lock);
    if (same) return;
    LOG("[seamless] G6: %s\n", s);
    if (s[0]) inv_say(now, "%s", s);
}

// One pouch entry as a trade (ids left empty). false: not an item of a family that can be given.
static bool st_read(uint64_t item, StTrade *t, bool *equipped) {
    if (!in_guest(item) || !in_guest(item + 0x98) || !LD8(item + 0x25)) return false;
    *t = (StTrade){.type = (int32_t)LD32(item + 0x18), .value = (int32_t)LD32(item + 0x20)};
    uint64_t name = LD64(item + 0x30);
    if (!in_guest(name) || !in_guest(name + ST_ITEM_LEN) ||
        strnlen((const char *)(uintptr_t)name, ST_ITEM_LEN) == ST_ITEM_LEN) return false;
    strcpy(t->item, (const char *)(uintptr_t)name);
    t->count = st_stackable(t->type) ? t->value : 1;
    if (t->type == 0 || t->type == 1 || t->type == 3) t->modval = LD32(item + ST_ITEM_MODVAL), t->mod = LD32(item + ST_ITEM_MOD);
    if (equipped) *equipped = LD8(item + 0x24) != 0;
    return true;
}

static int st_scan(uint64_t mgr, CoopTradeItem *out, int max) {
    uint64_t head = mgr + 0x68, node = LD64(head + 8);
    int n = 0;
    for (int step = 0; step < 420 && in_guest(node) && node != head && n < max; step++, node = LD64(node + 8)) {
        StTrade t;
        bool eq;
        if (!st_read(node - (int32_t)LD32(head + 0x14), &t, &eq) || eq || !st_catalog_match(&t, items_by_actor(t.item))) continue;
        out[n] = (CoopTradeItem){.type = t.type, .count = t.count, .value = t.value, .mod = t.mod, .modval = t.modval};
        strcpy(out[n++].item, t.item);
        if (st_dump) {
            uint64_t item = node - (int32_t)LD32(head + 0x14);
            LOG("[seamless] G6 item %d. %s x%d value %d bonus %x/%u (%x %x %x %x)\n", n, t.item, t.count, t.value, t.mod, t.modval,
                LD32(item + 0x80), LD32(item + 0x84), LD32(item + 0x88), LD32(item + 0x8c));
        }
    }
    return n;
}

// The entry `t` describes. exact: same durability; else the closest one (an older save's copy was less worn).
static uint64_t st_entry(uint64_t mgr, const StTrade *t, bool exact, bool *equipped) {
    uint64_t head = mgr + 0x68, node = LD64(head + 8), best = 0;
    int64_t bd = INT64_MAX;
    for (int step = 0; step < 420 && in_guest(node) && node != head; step++, node = LD64(node + 8)) {
        uint64_t item = node - (int32_t)LD32(head + 0x14);
        StTrade e;
        bool eq;
        if (!st_read(item, &e, &eq) || e.type != t->type || strcmp(e.item, t->item) || e.mod != t->mod || e.modval != t->modval) continue;
        if (exact && (eq || e.value != t->value)) continue;
        int64_t d = llabs((int64_t)e.value - t->value) * 2 + eq;
        if (d < bd) bd = d, best = item, *equipped = eq;
    }
    return best;
}

// Takes `t` out of the pouch. exact: all of it, unequipped, or nothing. Otherwise what is there of it. How many were taken.
static int32_t st_take(Cpu *c, const StTrade *t, bool exact) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    int32_t have = pouch_count_of(t->item), got = 0;
    if (have <= 0) return 0;
    if (st_stackable(t->type)) {
        if (exact && have < t->count) return 0;
        got = sinv_pouch_remove(c, t->item, have < t->count ? have : t->count);
        if (exact && got > 0 && got < t->count) sinv_pouch_add(c, t->item, got, NULL, 0), got = 0;
    } else {
        bool eq = false;
        dish_call(c, A_DISH_LOCK, mgr + 0x28, 0);
        uint64_t item = st_entry(mgr, t, exact, &eq);
        if (item && !eq) dish_recycle(c, mgr, item), got = 1;
        dish_call(c, A_DISH_UNLOCK, mgr + 0x28, 0);
        uint64_t s = item && eq ? world_safestring(t->item) : 0;
        if (s) {
            int32_t before = pouch_count_of(t->item);
            Cpu saved = *c;
            c->x[0] = s;
            guest_call(c, A_POUCH_REMOVE_EQUIPPED);
            *c = saved;
            got = pouch_count_of(t->item) < before;
        }
    }
    sinv_sync_other_baselines(t->item, pouch_count_of(t->item));  // (a gift is neither a drop nor a find to share)
    st_moved = true;
    return got;
}

// Puts `t` in the pouch with its durability and bonus, or changes nothing.
static bool st_put(Cpu *c, const StTrade *t) {
    if (!st_catalog_match(t, items_by_actor(t->item))) return false;
    uint64_t mgr = LD64(A_POUCH_MGR);
    bool ok = false;
    if (st_stackable(t->type)) {
        int32_t have = pouch_count_of(t->item);
        if (have < 0 || have + t->count > 999) return false;
        int32_t got = sinv_pouch_add(c, t->item, t->count, NULL, 0);
        ok = got == t->count;
        if (!ok && got > 0) sinv_pouch_remove(c, t->item, got);
    } else {
        int32_t have = pouch_count_of(t->item);
        dish_call(c, A_DISH_LOCK, mgr + 0x28, 0);
        // (as dish_add: the last-added pointer tells which entry is new; a full pouch leaves it clear)
        uint64_t previous = LD64(mgr + 0x44488);
        ST64(mgr + 0x44488, 0);
        sinv_pouch_add(c, t->item, 1, NULL, 0);  // (its bonus is written below)
        uint64_t added = LD64(mgr + 0x44488);
        StTrade e;
        if (added && pouch_count_of(t->item) == have + 1 && st_read(added, &e, NULL) && e.type == t->type && !strcmp(e.item, t->item)) {
            ST32(added + 0x20, (uint32_t)t->value);
            ST32(added + ST_ITEM_MOD, t->mod);
            ST32(added + ST_ITEM_MODVAL, t->modval);
            dish_call(c, A_DISH_SAVE, mgr, mgr + 0x68);
            ok = true;
        } else if (added && pouch_count_of(t->item) > have) {
            dish_recycle(c, mgr, added);
        }
        if (!ok) ST64(mgr + 0x44488, previous);
        dish_call(c, A_DISH_UNLOCK, mgr + 0x28, 0);
    }
    sinv_sync_other_baselines(t->item, pouch_count_of(t->item));
    st_moved = true;
    return ok;
}

static const char *st_label(const char *item) {
    const GameItem *it = items_by_actor(item);
    return it && it->name ? it->name : item;
}

static void st_send(const StLog *l, const StTrade *t, int op) {
    for (int pid = 0; pid < COOP_MAX_PLAYERS; pid++) {
        StOwner peer;
        StWire w;
        if (!st_peer_owner(pid, &peer) || strcmp(peer.uid, op <= ST_SEND_CANCEL ? t->receiver : t->giver)) continue;
        if (op <= ST_SEND_CANCEL && !st_bound(t, &peer)) return;  // (another save of theirs is loaded: it waits)
        if (st_encode(&w, &l->owner, &peer, t, op)) coop_net_send_event_to(pid, COOP_EV_SEAMLESS_TRADE, &w, sizeof w);
        return;
    }
}

static bool sg_other(Cpu *c, const StTrade *t);  // (seamless_ground.inc)
static void sg_shared(StLog *l);
// (lock held) Pays what the loaded save is owed.
struct StPay { Cpu *c; uint64_t now; bool full; };
static int32_t st_owed_move(void *ctx, const StOwed *o, const StTrade *t) {
    struct StPay *p = ctx;
    if (st_ground(t)) {
        int what = sg_settle(t, o->d, pouch_count_of(t->item));
        if (what == SG_WAIT) return time(NULL) - t->time < SG_OLD_S ? 0 : t->count;  // (nobody took it for weeks)
        if (what == SG_MOVE && o->d < 0 && sg_other(p->c, t)) what = SG_WAIVE;
        if (what == SG_WAIVE) {
            LOG("[seamless] ground: loaded save, %s (id %08x): nothing to %s\n", t->item, sg_drop_of(t->tid), o->d > 0 ? "put back" : "take out");
            return t->count;
        }
        if (o->d < 0) {
            int32_t got = st_take(p->c, t, false);
            LOG("[seamless] ground: loaded save, %s (id %08x) taken out (another player has it): %d\n", t->item, sg_drop_of(t->tid), got);
            if (got) st_say(p->now, SAY("%s x%d quitte ton sac : déjà donné.", "%s x%d leaves your bag: already given away."), st_label(t->item), (int)got);
            return t->count;  // (not there: never one of the same name found later)
        }
    }
    if (o->d > 0) {
        if (o->tried && p->now < st_next_room) return 0;
        bool ok = st_put(p->c, t);
        if (ok || !o->tried) LOG("[seamless] G6: loaded save, trade %s: %s x%d put back in the pouch: %s\n", o->tid, t->item, t->count, ok ? "done" : "no room yet");
        if (ok) return t->count;
        p->full = true;
        st_say(p->now, SAY("Fais de la place : %s t'attend.", "Make room: %s is waiting for you."), st_label(t->item));
        return 0;
    }
    int32_t got = st_take(p->c, t, false);
    if (got || !o->tried) LOG("[seamless] G6: loaded save, trade %s: %s x%d taken out (given after this save): %d now%s\n", o->tid,
                              t->item, t->count, got, got < t->count ? ", the rest when it is found again" : "");
    if (got) st_say(p->now, SAY("%s x%d quitte ton sac : déjà donné.", "%s x%d leaves your bag: already given away."), st_label(t->item), (int)got);
    return got;
}
static void st_pay(Cpu *c, uint64_t now) {
    if (!st_store.log.n_owed) return;
    struct StPay p = {c, now, false};
    st_settle(&st_store.log, st_owed_move, &p);
    if (p.full) st_next_room = now + ST_ROOM_NS;
}

// The deathbag gives back the pouch of the moment of the death: what was owed then is owed again, not what the loaded save lacked.
static StOwed st_owed_was[ST_OWED_MAX];
static int st_owed_was_n = -1;
static void st_owed_note(void) {  // (with its copy of the pouch)
    if (!st_enter()) { st_owed_was_n = -1; return; }  // (as while the save is under way: nothing is known)
    const StLog *l = &st_store.log;
    st_owed_was_n = l->file && !st_store.frozen ? l->n_owed : -1;
    if (st_owed_was_n > 0) memcpy(st_owed_was, l->owed, (size_t)l->n_owed * sizeof *l->owed);
    pthread_mutex_unlock(&st_lock);
}
static void st_owed_back(void) {  // (the pouch is that copy again)
    if (!st_enabled()) return;
    st_disk_wait();
    pthread_mutex_lock(&st_lock);
    if (!st_store.stream && !st_store.failed && !st_none) st_open_profile(false);
    StLog *l = &st_store.log;
    if (st_owed_was_n >= 0 && l->file && !st_store.frozen) {
        l->n_owed = st_owed_was_n;
        if (l->n_owed) memcpy(l->owed, st_owed_was, (size_t)l->n_owed * sizeof *l->owed);
    }
    pthread_mutex_unlock(&st_lock);
}

// A gift only leaves once a save is without the item: the game is asked for one of its autosaves.
static void st_save_frame(Cpu *c, uint64_t now) {
    if (!st_ask_save || now < st_next_save) return;
    uint64_t gsm = LD64(SV_GSM_PTR), ksm = LD64(SV_KSM_PTR);
    bool ok = false;
    if (!hostsave_guest()) {  // (there only the host saves, and its next save is ours too)
        if (hsv.kind || hs_busy(gsm, ksm)[0]) return;
        if (gdt_get_bool("SaveProhibition") != 1 && gdt_get_bool("AutoSaveOnOff") != 0) {
            Cpu saved = *c;
            c->x[0] = gsm, c->x[1] = 0;
            guest_call(c, SV_FN_AUTOSAVE);
            ok = (c->x[0] & 1) != 0;
            *c = saved;
        }
    }
    LOG("[seamless] G6: autosave for a gift: %s\n", ok ? "started" : "not now");
    if (!ok) st_say(now, SAY("Le don partira à la prochaine sauvegarde.", "The gift will leave at the next save."));
    st_next_save = now + ST_SAVE_NS;
}

// (lock held) a request of the menu or the command
static void st_give(Cpu *c, uint64_t now, const CoopTradeItem *it, int count, int pid) {
    StStore *s = &st_store;
    StOwner peer;
    char who[COOP_NAME_LEN] = "", salt[ST_ID_LEN];
    if (!st_peer_owner(pid, &peer)) { st_say(now, SAY("Ce joueur ne peut rien recevoir pour l'instant.", "This player cannot receive anything right now.")); return; }
    coop_net_player_name(pid, who, sizeof who);
    StTrade t = {.role = ST_GIVER, .type = it->type, .value = it->value, .mod = it->mod, .modval = it->modval, .count = 1};
    if (st_stackable(t.type)) t.count = t.value = count;
    snprintf(t.item, sizeof t.item, "%s", it->item);
    strcpy(t.giver, s->log.owner.uid);
    strcpy(t.receiver, peer.uid);
    sj_uid_make(sid_seed(), now ^ ((uint64_t)s->log.end << 40), salt);
    snprintf(t.tid, sizeof t.tid, "%.24s%.8s", salt, peer.play);
    if (!st_trade_ok(&t) || !st_catalog_match(&t, items_by_actor(t.item)) || st_find(&s->log.ledger, t.tid) >= 0 ||
        st_record(s, &t, ST_INTENT, time(NULL)) != 1) { st_say(now, SAY("Cet objet ne peut pas être donné.", "This item cannot be given.")); return; }
    if (!st_take(c, &t, true)) {
        st_record(s, &t, ST_CANCELLED, time(NULL));
        st_say(now, SAY("Cet objet n'est plus dans ton sac.", "This item is no longer in your bag."));
        return;
    }
    if (st_record(s, &t, ST_ESCROW, time(NULL)) != 1) {  // (the disk refused: the item stays ours)
        LOG("[seamless] G6: ledger write failed, item back: %s\n", st_put(c, &t) ? "yes" : "NO");
        st_say(now, SAY("Don annulé : le registre n'a pas pu être écrit.", "Gift cancelled: the register could not be written."));
        return;
    }
    LOG("[seamless] G6: gave %s x%d value %d bonus %x/%u to player %d, trade %s\n", t.item, t.count, t.value, t.mod, t.modval, pid, t.tid);
    st_say(now, SAY("Don pour %s : %s. Il part dès que le jeu a sauvegardé.", "Gift for %s: %s. It leaves once the game has saved."), who, st_label(t.item));
    st_next_offer = st_next_save = 0;
    st_ask_save = true;
}

static void st_give_frame(Cpu *c, uint64_t now) {
    if (!st_enabled()) return;
    uint64_t mgr = LD64(A_POUCH_MGR);
    static uint64_t saving_ns;  // (what is noted while a save is written, or right after, may be in it or not)
    if (__atomic_load_n(&st_disk, __ATOMIC_ACQUIRE)) { saving_ns = now; return; }
    bool pouch = sj_free() && !spawn_hold() && sj_restore_checked() && in_guest(mgr) && in_guest(mgr + 0x44800);
    if (!st_enter()) { saving_ns = now; return; }
    StStore *s = &st_store;
    StLog *l = &s->log;
    bool ready = l->file && !s->frozen && !s->epoch && !strcmp(l->owner.uid, sid.uid) && !strcmp(l->owner.play, splay.id) &&
                 l->owner.mode == splay.mode;
    bool shared = shared_inv_on();  // (one common pouch: there is nothing to give)
    // (dying: the deathbag has its copy already, what moves now would be undone or come back)
    bool bag = pouch && !dbag_returning() && !revive.pending && downed_is_alive() && lw_link_life() > 0;
    CoopTradeItem want;
    int count = 0, pid = -1;
    pthread_mutex_lock(&st_ui_lock);
    if (st_ui.pending && (!ready || shared || bag)) want = st_ui.want, count = st_ui.want_count, pid = st_ui.want_pid, st_ui.pending = false;
    pthread_mutex_unlock(&st_ui_lock);
    if (pid >= 0 && shared) st_say(now, SAY("L'inventaire est déjà partagé dans cette partie.", "The inventory is already shared in this game."));
    else if (pid >= 0 && s->failed) st_say(now, SAY("Dons bloqués : cette sauvegarde n'a pas de reçu. Débloque-les dans le menu Co-op.", "Gifts blocked: this save has no receipt. Unblock them in the Co-op menu."));
    else if (pid >= 0 && !ready) st_say(now, SAY("Sauvegarde d'abord une fois pour pouvoir donner.", "Save once first to be able to give."));
    // 1. What the loaded save lacks or has in excess (before our own gift: it may be of the same kind).
    if (s->epoch) saving_ns = now;
    if (s->failed) sg_n = sg_held_n = 0;  // (what it says would go in the ledger of a later load)
    if (ready && shared && l->n_owed) sg_shared(l);
    if (ready && !shared && sg_held_n) sg_frame(s, sg_held, &sg_held_n, true);  // (a held save's, first: they are older)
    if (ready && !shared) sg_frame(s, sg_q, &sg_n, saving_ns && now - saving_ns < 3000000000ull);
    if (ready && !shared && pouch && (now >= st_next_owed || pid >= 0)) st_next_owed = now + ST_OWED_NS, st_pay(c, now);
    if (ready && !shared && bag) {
        // 2. A gift that never left (the game stopped at that very moment): still in the pouch.
        for (int i = 0; i < l->ledger.n && l->file; i++)
            if (l->ledger.t[i].role == ST_GIVER && l->ledger.t[i].state == ST_INTENT) {
                StTrade t = l->ledger.t[i];
                st_record(s, &t, ST_CANCELLED, time(NULL));
            }
        // 3. An offer to us.
        if (st_in_n) {
            StTrade t = st_in[0].t;
            int from = st_in[0].pid;
            t.role = ST_RECEIVER;
            st_in_drop(0);
            char who[COOP_NAME_LEN] = "";
            coop_net_player_name(from, who, sizeof who);
            if (st_find(&l->ledger, t.tid) >= 0) {
                // (answered meanwhile)
            } else if (!st_put(c, &t)) {  // (it is offered again in 3 s; the others are not held up)
                st_say(now, SAY("Pas de place pour le don de %s : %s.", "No room for the gift from %s: %s."), who, st_label(t.item));
            } else if (st_record(s, &t, ST_DELIVERED, time(NULL)) != 1) {
                LOG("[seamless] G6: ledger write failed, item given back: %s\n", st_take(c, &t, true) ? "yes" : "NO");
            } else {
                LOG("[seamless] G6: received %s x%d value %d bonus %x/%u from player %d, trade %s\n", t.item, t.count, t.value,
                    t.mod, t.modval, from, t.tid);
                st_say(now, SAY("Reçu de %s : %s.", "Received from %s: %s."), who, st_label(t.item));
                int k = st_find(&l->ledger, t.tid);
                st_send(l, &l->ledger.t[k], ST_SEND_ACK);
            }
        }
        // 4. A gift the other side will never take.
        if (st_ret_n && now >= st_next_back) {
            int k = st_find(&l->ledger, st_ret[0].tid);
            StTrade t = k >= 0 ? l->ledger.t[k] : (StTrade){0};
            if (k < 0 || t.state != ST_ESCROW) st_ret_n--, memmove(st_ret, st_ret + 1, (size_t)st_ret_n * sizeof *st_ret);
            else if (!st_put(c, &t)) {
                st_next_back = now + ST_ROOM_NS;
                st_say(now, SAY("Fais de la place : %s te revient.", "Make room: %s is coming back to you."), st_label(t.item));
            } else if (st_record(s, &t, ST_REVERTED, time(NULL)) != 1) {
                LOG("[seamless] G6: ledger write failed, return undone: %s\n", st_take(c, &t, true) ? "yes" : "NO");
            } else {
                st_say(now, SAY("Don annulé : %s est de retour dans ton sac.", "Gift cancelled: %s is back in your bag."), st_label(t.item));
            }
        }
        // 5. Our own gift.
        if (pid >= 0) st_give(c, now, &want, count, pid);
    }
    int waiting = 0, unsaved = 0;
    if (ready) {
        bool send = now >= st_next_offer;
        if (send) st_next_offer = now + ST_OFFER_NS;
        for (int i = 0; i < l->ledger.n; i++) {
            const StTrade *t = &l->ledger.t[i];
            if (t->role != ST_GIVER || t->state != ST_ESCROW || st_ground(t)) continue;
            waiting++;
            unsaved += t->end > l->covered;
            if (!send) continue;
            if (i < st_cancel) st_send(l, t, ST_SEND_CANCEL);  // (moves nothing by itself: safe before a save)
            else if (st_may_offer(l, t)) st_send(l, t, ST_SEND_OFFER);
        }
        if (!waiting) st_cancel = 0;
        st_ask_save = unsaved > 0;  // (also one taken out again after a load: it left that save in excess)
    }
    if (now >= st_next_scan) {
        st_next_scan = now + 500000000ull;
        uint32_t peers = 0;
        StOwner o;
        for (int i = 0; i < COOP_MAX_PLAYERS; i++)
            if (ready && !shared && st_peer_owner(i, &o)) peers |= 1u << i;
        bool world = local_in_world() && in_guest(mgr) && in_guest(mgr + 0x44800);
        pthread_mutex_lock(&st_ui_lock);
        if (world) dish_call(c, A_DISH_LOCK, mgr + 0x28, 0);
        st_ui.n = world ? st_scan(mgr, st_ui.list, COOP_TRADE_ROWS) : 0;
        if (world) dish_call(c, A_DISH_UNLOCK, mgr + 0x28, 0);
        if (st_dump) LOG("[seamless] G6 items: %d\n", st_ui.n), st_dump = 0;
        st_ui.peers = peers, st_ui.waiting = waiting, st_ui.blocked = s->failed;
        pthread_mutex_unlock(&st_ui_lock);
    }
    pthread_mutex_unlock(&st_lock);
    if (ready && bag) st_save_frame(c, now);
}

// Every frame co-op is not running (hostsave.inc hostsave_idle): the saves made alone get their receipts, and what a save
// loaded alone lacks or has in excess is put right. Nothing is done for a playthrough that never had a ledger.
static void sl_solo_saved(int slot);  // (seamless_loot.inc)
static void st_solo_frame(Cpu *c) {
    static bool seen;
    static uint64_t next, calm;
    if (!st_enabled()) return;
    uint64_t gsm = LD64(SV_GSM_PTR), ksm = LD64(SV_KSM_PTR), now = plat_now_ns();
    if (!in_guest(gsm) || !in_guest(ksm)) return;
    uint32_t st = LD32(gsm + HS_GSM_STATE), kb = LD32(ksm + HS_KSM_BUSY), scene = LD32(HS_SCENE_STATE);
    if (!hsv.have) hsv.have = true, hsv.gsm_st = st, hsv.ksm_st = kb, hsv.scene = scene;
    // (as hostsave_frame, with its own state: a save can start alone and end with co-op on, or the other way round)
    if (st != hsv.gsm_st && hsv.gsm_st == 0 && (st == 1 || st == 8) && !hsv.kind) {
        st_game_begin();
        hsv.kind = st == 1 ? COOP_HOSTSAVE_MANUAL : COOP_HOSTSAVE_AUTO, hsv.kind_ns = now, hsv.cur_id = 0, hsv.wrote = false;
    }
    if (hsv.kind && (kb == 2 || st == 2 || st == 11 || st == 28 || st == 29)) hsv.wrote = true;
    if (hsv.kind && st == 0 && hsv.gsm_st != 0 && hsv.wrote) {
        st_game_finish((int)LD32(gsm + HS_GSM_SLOT));
        sl_solo_saved((int)LD32(gsm + HS_GSM_SLOT));
        hsv.kind = 0, hsv.cur_id = 0, hsv.wrote = false;
    }
    if (hsv.kind && st == 0 && kb == 0 && now - hsv.kind_ns > 30000000000ull) hsv.kind = 0, hsv.cur_id = 0, st_game_drop();
    if (!scene) seen = false;
    else if (!seen && st == 5) seen = true, st_game_load((int)LD32(gsm + HS_GSM_SLOT));
    hsv.gsm_st = st, hsv.ksm_st = kb;

    if (now < next) return;
    next = now + 250000000ull;
    // (co-op's own watchers do not run: the player's place is read here. AutoSaveOnOff is off in the challenges that put the
    // pouch aside, seamless_trial.inc)
    uint64_t pi = player_info_ptr(), mgr = LD64(A_POUCH_MGR);
    float pos[3] = {0};
    if (pi) memcpy(pos, (const void *)(uintptr_t)(pi + 0x88), sizeof pos);
    if (st || kb || scene || !pi || !in_guest(LD64(pi + 0x60)) || fabsf(pos[0]) + fabsf(pos[1]) + fabsf(pos[2]) <= 1 ||
        !in_guest(mgr) || !in_guest(mgr + 0x44800) || local_paused() || event_running() || framepace_in_event() ||
        framepace_loading_ui() || dbag_returning() || lw_link_life() <= 0 || gdt_get_bool("SaveProhibition") == 1 ||
        gdt_get_bool("AutoSaveOnOff") == 0) { calm = 0; return; }
    if (!calm) calm = now;
    if (now - calm < 5000000000ull || !st_enter()) return;
    StStore *s = &st_store;
    if (!s->stream && !s->failed && !st_none) st_open_start(false);  // (looked at again in 250 ms)
    else if (s->log.file && !s->frozen && !s->epoch) st_pay(c, now);
    pthread_mutex_unlock(&st_lock);
}

// ---- the menu (render thread; coop_trade.h)
bool coop_trade_enabled(void) { return st_gifts_on() && seamless_prog_on() && coop_net_on(); }
int coop_trade_list(CoopTradeItem *out, int max) {
    pthread_mutex_lock(&st_ui_lock);
    int n = st_ui.n < max ? st_ui.n : max;
    memcpy(out, st_ui.list, (size_t)n * sizeof *out);
    pthread_mutex_unlock(&st_ui_lock);
    return n;
}
bool coop_trade_can_give(int pid) {
    pthread_mutex_lock(&st_ui_lock);
    bool ok = pid >= 0 && pid < COOP_MAX_PLAYERS && (st_ui.peers >> pid & 1) && !st_ui.pending;
    pthread_mutex_unlock(&st_ui_lock);
    return ok;
}
bool coop_trade_request(int pid, const CoopTradeItem *it, int count) {
    if (!coop_trade_enabled() || pid < 0 || pid >= COOP_MAX_PLAYERS || count < 1 || count > it->count) return false;
    pthread_mutex_lock(&st_ui_lock);
    bool ok = !st_ui.pending;
    if (ok) st_ui.want = *it, st_ui.want_count = count, st_ui.want_pid = pid, st_ui.pending = true, st_ui.status[0] = 0;
    pthread_mutex_unlock(&st_ui_lock);
    return ok;
}
int coop_trade_waiting(void) {
    pthread_mutex_lock(&st_ui_lock);
    int n = st_ui.waiting;
    pthread_mutex_unlock(&st_ui_lock);
    return n;
}
void coop_trade_cancel_all(void) {
    pthread_mutex_lock(&st_lock);
    st_cancel = st_store.log.ledger.n, st_next_offer = 0;
    pthread_mutex_unlock(&st_lock);
}
bool coop_trade_blocked(void) {
    pthread_mutex_lock(&st_ui_lock);
    bool b = st_ui.blocked;
    pthread_mutex_unlock(&st_ui_lock);
    return b;
}
bool coop_trade_accept(void) {
    pthread_mutex_lock(&st_lock);
    StStore *s = &st_store;
    bool blocked = s->failed;
    if (blocked) {
        // (blocked by the disk while we played: what we knew then is compared with the ledger once it is open again)
        st_free(&st_before.ledger);
        if (s->verified) st_before = s->log, st_before.file = NULL, s->log.ledger = (StLedger){0};
        st_accept = true;
        st_shutdown(s);
    }
    pthread_mutex_unlock(&st_lock);
    pthread_mutex_lock(&st_ui_lock);
    st_ui.blocked = false;
    pthread_mutex_unlock(&st_ui_lock);
    return blocked;
}
const char *coop_trade_status(void) {
    static char out[160];  // (render thread only)
    pthread_mutex_lock(&st_ui_lock);
    memcpy(out, st_ui.status, sizeof out);
    pthread_mutex_unlock(&st_ui_lock);
    return out;
}

// `coop trade [filter]` / `coop trade give <player> <n> [count]` / `coop trade cancel` / `coop trade accept`
static void st_trade_cmd(int argc, char **argv, ControlReply *r) {
    if (!coop_trade_enabled()) { control_fail(r, "Trades are off (SAVAGEWIND_COOP_SEAMLESS_TRADE=1 turns them on)"); return; }
    static CoopTradeItem list[COOP_TRADE_ROWS];  // (control thread only)
    int n = coop_trade_list(list, COOP_TRADE_ROWS);
    if (argc >= 5 && !strcmp(argv[2], "give")) {
        int pid = atoi(argv[3]), k = atoi(argv[4]) - 1, count = argc > 5 ? atoi(argv[5]) : 1;
        if (k < 0 || k >= n || !coop_trade_can_give(pid) || !coop_trade_request(pid, &list[k], count))
            control_fail(r, "No such item or player, or not that many");
        else control_field_str(r, "queued", list[k].item);
        return;
    }
    if (argc == 3 && !strcmp(argv[2], "cancel")) { coop_trade_cancel_all(); control_field_str(r, "state", "queued"); return; }
    if (argc == 3 && !strcmp(argv[2], "accept")) {
        control_field_str(r, "state", coop_trade_accept() ? "this save is accepted as it is" : "nothing is blocked");
        return;
    }
    st_dump = 1;
    for (int i = 0; i < n; i++)
        if (argc < 3 || strstr(list[i].item, argv[2]))
            control_text(r, "%d. %s x%d value %d bonus %x/%u", i + 1, list[i].item, list[i].count, list[i].value, list[i].mod, list[i].modval);
    pthread_mutex_lock(&st_lock);
    const StLog *l = &st_store.log;
    LOG("[seamless] G6 state: %s%s, %d trades, %d owed to this save\n", st_store.failed ? "blocked" : st_store.frozen ? "waits for a save" : "ready",
        l->file ? "" : " (closed)", l->ledger.n, l->n_owed);
    for (int i = l->ledger.n > 8 ? l->ledger.n - 8 : 0; i < l->ledger.n; i++)
        LOG("[seamless] G6 trade %s %s %s x%d value %d: %s\n", l->ledger.t[i].tid, l->ledger.t[i].role ? "received" : "given",
            l->ledger.t[i].item, l->ledger.t[i].count, l->ledger.t[i].value, st_state_name(l->ledger.t[i].state));
    pthread_mutex_unlock(&st_lock);
    control_field_int(r, "waiting", coop_trade_waiting());
    control_field_str(r, "status", coop_trade_status());
}
