// Seamless G6: the pouch side of a gift, on the game thread.
//
// Giver: INTENT written -> item taken from the pouch -> ESCROW written -> offered every 3 s until the receiver answers.
// Receiver: item put in the pouch -> DELIVERED written -> answered. A repeated offer only gets the same answer again.
// A game that stops in between loses nothing: the pouch only lasts through a save, and each save carries a receipt of the
// ledger it covers. On a load, what that save lacks (a gift received after it) or has in excess (an item given after it)
// is put right here (log.owed).
#include "../coop_trade.h"

#define ST_ITEM_MODVAL 0x80  // PouchItem weapon data: the bonus's value, then its kind (WeaponModifier bits)
#define ST_ITEM_MOD 0x88

static bool st_accept;     // `coop trade accept`
#define ST_OFFER_NS 3000000000ull
#define ST_ROOM_NS 5000000000ull
static struct {
    CoopTradeItem list[COOP_TRADE_ROWS], want;
    int n, want_count, want_pid;
    bool pending;                 // want is a request
    uint32_t peers;               // players we can give to
    int waiting;
    char status[160];
} st_ui;                          // (st_ui_lock) shared with the menu
static pthread_mutex_t st_ui_lock = PTHREAD_MUTEX_INITIALIZER;
static int st_dump;               // `coop trade`: write the list to the log at the next scan
static bool st_cancel;            // ask for every gift still on its way back
static uint64_t st_next_offer, st_next_scan, st_next_owed, st_next_back;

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

// Takes `t` out of the pouch. exact: all of it, unequipped, or nothing. Otherwise what is there of it.
static bool st_take(Cpu *c, const StTrade *t, bool exact) {
    uint64_t mgr = LD64(A_POUCH_MGR);
    bool ok = false;
    if (st_stackable(t->type)) {
        int32_t have = pouch_count_of(t->item);
        if (have <= 0 || (exact && have < t->count)) return false;
        int32_t want = have < t->count ? have : t->count, got = sinv_pouch_remove(c, t->item, want);
        ok = got == want;
        if (!ok && exact && got > 0) sinv_pouch_add(c, t->item, got, NULL, 0);
    } else {
        bool eq = false;
        dish_call(c, A_DISH_LOCK, mgr + 0x28, 0);
        uint64_t item = st_entry(mgr, t, exact, &eq);
        if (item && !eq) dish_recycle(c, mgr, item), ok = true;
        dish_call(c, A_DISH_UNLOCK, mgr + 0x28, 0);
        uint64_t s = item && eq ? world_safestring(t->item) : 0;
        if (s) {
            int32_t before = pouch_count_of(t->item);
            Cpu saved = *c;
            c->x[0] = s;
            guest_call(c, A_POUCH_REMOVE_EQUIPPED);
            *c = saved;
            ok = pouch_count_of(t->item) < before;
        }
    }
    sinv_sync_other_baselines(t->item, pouch_count_of(t->item));  // (a gift is neither a drop nor a find to share)
    return ok;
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
    st_say(now, SAY("Don envoyé à %s : %s.", "Gift sent to %s: %s."), who, st_label(t.item));
    st_next_offer = 0;
}

static void st_give_frame(Cpu *c, uint64_t now) {
    if (!st_enabled()) return;
    uint64_t mgr = LD64(A_POUCH_MGR);
    bool pouch = sj_free() && !spawn_hold() && sj_restore_checked() && in_guest(mgr) && in_guest(mgr + 0x44800);
    pthread_mutex_lock(&st_lock);
    StStore *s = &st_store;
    StLog *l = &s->log;
    bool ready = l->file && !s->frozen && !s->epoch && !strcmp(l->owner.uid, sid.uid) && !strcmp(l->owner.play, splay.id) &&
                 l->owner.mode == splay.mode;
    bool shared = shared_prog_on();  // (one common pouch: there is nothing to give)
    CoopTradeItem want;
    int count = 0, pid = -1;
    pthread_mutex_lock(&st_ui_lock);
    if (st_ui.pending && (!ready || shared || pouch)) want = st_ui.want, count = st_ui.want_count, pid = st_ui.want_pid, st_ui.pending = false;
    pthread_mutex_unlock(&st_ui_lock);
    if (pid >= 0 && shared) st_say(now, SAY("L'inventaire est déjà partagé dans cette partie.", "The inventory is already shared in this game."));
    else if (pid >= 0 && s->failed) st_say(now, SAY("Dons bloqués : cette sauvegarde n'a pas de reçu (coop trade accept).", "Gifts blocked: this save has no receipt (coop trade accept)."));
    else if (pid >= 0 && !ready) st_say(now, SAY("Sauvegarde d'abord une fois pour pouvoir donner.", "Save once first to be able to give."));
    if (ready && !shared && pouch) {
        // 1. What the loaded save lacks or has in excess.
        if (l->n_owed && now >= st_next_owed) {
            StOwed o = l->owed[0];
            StTrade t = l->ledger.t[st_find(&l->ledger, o.tid)];
            bool ok = o.d > 0 ? st_put(c, &t) : st_take(c, &t, false);
            LOG("[seamless] G6: loaded save, trade %s: %s x%d %s: %s\n", o.tid, t.item, t.count, o.d > 0 ? "put back in the pouch"
                : "taken out (given after this save)", ok ? "done" : o.d > 0 ? "no room yet" : "not in this save");
            memmove(l->owed, l->owed + 1, (size_t)--l->n_owed * sizeof *l->owed);
            if (!ok && o.d > 0) {
                l->owed[l->n_owed++] = o;
                st_next_owed = now + ST_ROOM_NS;
                st_say(now, SAY("Fais de la place : %s t'attend.", "Make room: %s is waiting for you."), st_label(t.item));
            }
        }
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
    int waiting = 0;
    if (ready) {
        bool send = now >= st_next_offer;
        if (send) st_next_offer = now + ST_OFFER_NS;
        for (int i = 0; i < l->ledger.n; i++) {
            const StTrade *t = &l->ledger.t[i];
            if (t->role != ST_GIVER || t->state != ST_ESCROW) continue;
            waiting++;
            if (send) st_send(l, t, st_cancel ? ST_SEND_CANCEL : ST_SEND_OFFER);
        }
        if (!waiting) st_cancel = false;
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
        st_ui.peers = peers, st_ui.waiting = waiting;
        pthread_mutex_unlock(&st_ui_lock);
    }
    pthread_mutex_unlock(&st_lock);
}

// ---- the menu (render thread; coop_trade.h)
bool coop_trade_enabled(void) { return st_enabled() && seamless_prog_on() && coop_net_on(); }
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
    st_cancel = true, st_next_offer = 0;
    pthread_mutex_unlock(&st_lock);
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
        pthread_mutex_lock(&st_lock);
        bool blocked = st_store.failed;
        if (blocked) st_accept = true, st_shutdown(&st_store);
        pthread_mutex_unlock(&st_lock);
        control_field_str(r, "state", blocked ? "this save is accepted as it is" : "nothing is blocked");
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
