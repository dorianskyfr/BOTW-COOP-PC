// Part of runtime/coop.c (included by sharedinv.inc before seamless_onepouch.inc, same translation unit).
// BOTW Seamless Coop, BAGLOG: a player who lost the connection gets what they missed, one change at a time.
//
// Before: what one did while the host had given their place away was told to nobody, and back together each side was
// raised to the other's counts. All that had been used, sold or eaten came back, an armor piece improved meanwhile was
// there twice (the old one and the better one), and a heart or a Korok slot bought meanwhile was free for the other.
// Now every change (things, rupees, dishes, hearts and slots with their price) goes with a number (event 217,
// seamless_baglog.h). Those who meet again say how far they are, send each other what is missing, and only then compare
// their counts as before, which finds nothing left to raise.
// The numbers belong to a pouch: an older save, or a game started again, has another one, and nothing is played back over
// it (ONEPOUCH, or the counts as before). More than BL_LOG changes behind, or no answer: the counts as before, and the log says so.
// The same chest opened by two, or the same heart bought by two, is one: "the same chest twice" in seamless_baglog.h.
// SAVAGEWIND_COOP_BAGLOG=0: off (what the others send is still understood).
#include "seamless_baglog.h"
#define BL_ANSWER_NS 20000000000ull  // no answer and nothing coming in for so long: the counts as before
#define BL_ASK_NS 3000000000ull      // still something missing: asked for again
#define BL_BURST 24                  // changes sent again per frame
#define BL_PAID_NS 60000000000ull    // orbs or seeds given, the heart or slot still to come (as STATUEORBS)
#define BL_SHORT_NS 120000000000ull
static uint64_t sid_seed(void);  // (seamless_identity.inc)
static bool op_behind(int origin, uint64_t now);  // (seamless_onepouch.inc)
static struct BlLog bl_log;
static struct BlPeers bl_known;
static struct {
    uint64_t tag;                          // our pouch (0: not drawn yet)
    uint64_t sess[COOP_MAX_PLAYERS];
    uint64_t since_ns;                     // the last step of the meeting under way
    uint32_t want_last, want_ask;          // the players whose BL_LAST / BL_WANT we wait for
    bool say, back;                        // say: BL_LAST is due; back: changes played back wait in our queues
    struct { bool on; uint32_t next, end; } out[COOP_MAX_PLAYERS];  // what we send again
} bl;
static bool bl_on(void) {
    static int on = -1;
    return sw_on_c(BAGLOG, &on);
}
static struct BlTooks bl_tooks;
static struct { int n; CoopBagTaken t[32]; } bl_new;  // ours, to be told once the change itself is
static struct { int32_t spent, lacked; uint64_t spent_ns, lacked_ns; } bl_pay[2];  // spirit orbs, Korok Seeds
static int32_t bl_slots[3];                           // Hestu's, as last seen (0: not yet)
// Our pouch is another one from here on: nothing of before is played back.
static void bl_new_pouch(void) {
    memset(&bl_tooks, 0, sizeof bl_tooks);
    memset(&bl_new, 0, sizeof bl_new);
    memset(&bl_pay, 0, sizeof bl_pay);
    memset(bl_slots, 0, sizeof bl_slots);
    memset(&bl, 0, sizeof bl);
    memset(&bl_known, 0, sizeof bl_known);
    bl_log.last = bl_log.told = 0;
}
static uint64_t bl_tag(void) {
    if (!bl.tag) bl.tag = sid_seed() | 1;
    return bl.tag;
}
static bool bl_say(int to, int what, int flags, uint64_t tag, uint32_t a, const struct BlOut *o) {
    CoopBagLog m = {.tag = tag, .a = a, .what = (uint8_t)what, .flags = (uint8_t)flags};
    if (o) m.type = o->type, m.len = o->len, memcpy(m.data, o->data, o->len);
    return to < 0 ? coop_net_send_event(COOP_EV_SEAMLESS_BAGLOG, &m, BL_HEAD + m.len)
                  : coop_net_send_event_to(to, COOP_EV_SEAMLESS_BAGLOG, &m, BL_HEAD + m.len);
}
static bool bl_say_last(int to, bool ask) {
    if (!bl_say(to, BL_LAST, ask ? BL_ASKS : 0, bl_tag(), bl_log.last, NULL)) return false;
    bl_log.told = bl_log.last;
    return true;
}
// A change of ours, in place of coop_net_send_event. false: nobody heard it (it is kept for them).
static bool bl_send(uint16_t type, const void *data, int len) {
    if (!bl_on()) return coop_net_send_event(type, data, len);
    bl_tag();
    uint32_t n = bl_add(&bl_log, (uint8_t)type, data, len);
    bool sent = bl_say(-1, BL_ITEM, 0, bl.tag, n, bl_at(&bl_log, n));
    if (sent) bl_log.told = n;
    else bl_fold(&bl_log);
    return sent;
}
// Our whole list goes to player p (ONEPOUCH): all that we did is in it.
static void bl_list_to(int p) {
    bl.out[p].on = false;
    if (bl_on()) bl_say(p, BL_GONE, 0, bl_tag(), bl_log.last + 1, NULL);
}
// The group's list comes in: nothing is played back over it.
static void bl_list_in(void) {
    for (int i = 0; i < BL_PEERS; i++) bl_forgo(&bl_known.p[i], bl_known.p[i].top + 1);
}
static void bl_ask(struct BlPeer *p, uint64_t now) {
    p->ask_ns = now;
    bl_say(p->slot, BL_WANT, 0, p->tag, bl_want(p), NULL);
}
static void bl_lost(int origin, int n) {
    if (n > 0) LOG("[seamless] bag log: %d changes of player %d are too old to be sent again: the counts are compared\n", n, origin);
}
// Can it be kept until it is put in our pouch? (paused for long, or the host's settings not heard yet)
static bool bl_room(const CoopBagLog *m) {
    if (coop_net_share_inv() < 0 || coop_net_share_rupees() < 0) return false;
    if (m->type == COOP_EV_SHAREDINV_DISH) return sinv.dish_q_n < (int)(sizeof sinv.dish_q / sizeof sinv.dish_q[0]);
    return sinv.in_n < SINV_Q_MAX - 8;
}
// A heart, stamina or slot bought while we were apart. We may have bought the same one: its price is paid only if it raises
// ours (SINV_REPLAYED, looked at when it is applied; never on the network).
static void bl_replayed(CoopSharedInv *e, int origin) {
    if (!coop_sharedinv_ok(e)) return;
    int n = sinv.in_n;
    sharedinv_ev((const uint8_t *)e, sizeof *e, origin);
    if (sinv.in_n == n + 1) sinv.in_q[n].pad[0] = SINV_REPLAYED;
}
// ---- the same chest twice (seamless_baglog.h)
static bool bl_takes(void) { return bl_on() && shared_inv_on(); }
static int bl_pay_of(const char *name) { return !strcmp(name, "Obj_DungeonClearSeal") ? 0 : !strcmp(name, "Obj_KorokNuts") ? 1 : -1; }
static void bl_took_by(uint64_t tag, uint32_t met, const CoopBagTaken *t, uint64_t now) {
    CoopSharedInv e = {.kind = t->name[0] ? COOP_SINV_ITEM : COOP_SINV_RUPEE_DELTA, .delta = t->count};
    memcpy(e.name, t->name, sizeof e.name);
    int pay = bl_pay_of(t->name);
    if (!coop_sharedinv_ok(&e) || !shared_inv_on() || (!t->name[0] && !shared_rupees_on())) return;
    if (t->count < 0 && (pay < 0 || !(pay ? sinv_pouch_on() : shared_upgrades_on()))) return;  // (each their own level: each their price)
    CoopBagTaken back;
    if (!bl_took(&bl_tooks, tag, met, t, now, &back)) return;
    memcpy(e.name, back.name, sizeof e.name);
    e.delta = back.count, e.pad[0] = SINV_TWICE;
    bool room = sinv.in_n < SINV_Q_MAX;
    if (room) sinv.in_q[sinv.in_n++] = e;
    LOG("[seamless] bag log: %s %08x %s by two: %s %+d%s\n", t->count < 0 ? "level" : "place", t->key, t->count < 0 ? "bought" : "taken",
        t->name[0] ? t->name : "rupees", back.count, room ? "" : " NOT applied, no room");
}
// Ours came from there. once: it never comes again, else it may grow again.
static void bl_claim(const char *place, const char *name, int32_t count, bool once, uint64_t now) {
    if (!bl_takes() || !count || count < -999 || count > 999) return;
    CoopBagTaken t = {.key = bl_key(place), .count = count, .gen = 1};
    memcpy(t.name, name, sizeof t.name);
    if (!once) t.gen = bl_gen(&bl_tooks, bl_tag(), &t, now);
    if (bl_new.n < (int)(sizeof bl_new.t / sizeof bl_new.t[0])) bl_new.t[bl_new.n++] = t;
    else LOG("[seamless] bag log: too many places at once: %s is not told\n", place);
}
// Behind our own polls: the +1 itself has its number by now.
static void bl_claims_out(uint64_t now) {
    if (!bl_new.n) return;
    if (!bl_takes()) { bl_new.n = 0; return; }
    int w = 0;
    for (int i = 0; i < bl_new.n; i++) {
        CoopBagTaken t = bl_new.t[i];
        int twin = t.count > 0 ? sinv_twin_told(t.name, t.count, now) : 1;
        if (twin < 0) bl_new.t[w++] = t;  // (not known yet whether it stays)
        if (twin <= 0) continue;          // (0: taken back already and never told, SINVTWIN)
        bl_send(BL_TAKEN, &t, sizeof t);
        bl_took_by(bl_tag(), 0, &t, now);
    }
    bl_new.n = w;
}
// We gave orbs or seeds ourselves (a partner's are not seen by the poll).
static void bl_spent(const char *name, int32_t n, uint64_t now) {
    int i = bl_pay_of(name);
    if (i < 0) return;
    if (now - bl_pay[i].spent_ns > BL_PAID_NS) bl_pay[i].spent = 0;
    bl_pay[i].spent += n, bl_pay[i].spent_ns = now;
}
static void bl_level(int i, const char *what, int level, int32_t price, uint64_t now) {
    if (price <= 0 || bl_pay[i].spent < price || now - bl_pay[i].spent_ns > BL_PAID_NS) return;  // (not bought, or not with these)
    bl_pay[i].spent -= price;
    char place[32], name[48] = {0};
    snprintf(place, sizeof place, "%s %d", what, level);
    snprintf(name, sizeof name, "%s", i ? "Obj_KorokNuts" : "Obj_DungeonClearSeal");
    bl_claim(place, name, -price, false, now);  // (a heart sold in Hateno can be bought again)
}
// Our hearts (without the Divine Beasts' containers, each their own) and stamina rose.
static void bl_upgraded(int32_t life0, int beast0, int32_t life, int beast, int32_t stam0, int32_t stam, uint64_t now) {
    if (beast0 >= 0 && beast >= 0) life0 -= 4 * beast0, life -= 4 * beast;
    for (int32_t l = life0 + 4; l <= life; l += 4) bl_level(0, "hearts", l, 4, now);
    for (int32_t s = stam0 + 200; s <= stam; s += 200) bl_level(0, "stamina", s, 4, now);
}
// Hestu's slots at every look, one sale at a time: his price is what went since the last one.
static void bl_slots_look(const int32_t p[3], uint64_t now) {
    static const char *const kind[3] = {"weapon slot", "bow slot", "shield slot"};
    int rose = 0, k = 0;
    for (int i = 0; i < 3 && bl_slots[0]; i++)
        if (p[i] > bl_slots[i]) rose += p[i] - bl_slots[i], k = i;
    if (rose == 1) bl_level(1, kind[k], p[k], bl_pay[1].spent, now);
    if (rose) bl_pay[1].spent = 0;
    memcpy(bl_slots, p, sizeof bl_slots);
}
static void bl_slot_theirs(int i, int32_t by) { if (bl_slots[0]) bl_slots[i] += by; }
// Both prices were taken, and there was not enough for the second: what lacked was never paid, and is not given back.
static void bl_lacked(const char *name, int32_t n, uint64_t now) {
    int i = bl_pay_of(name);
    if (i < 0 || n <= 0) return;
    if (now - bl_pay[i].lacked_ns > BL_SHORT_NS) bl_pay[i].lacked = 0;
    bl_pay[i].lacked += n, bl_pay[i].lacked_ns = now;
}
static int32_t bl_given_back(const char *name, int32_t n, uint64_t now) {
    int i = bl_pay_of(name);
    if (i < 0 || n <= 0 || now - bl_pay[i].lacked_ns > BL_SHORT_NS) return n;
    int32_t k = n < bl_pay[i].lacked ? n : bl_pay[i].lacked;
    bl_pay[i].lacked -= k;
    return n - k;
}
static void baglog_ev(const uint8_t *data, int len, int origin) {
    CoopBagLog m;
    uint64_t now = plat_now_ns();
    if (origin < 0 || origin >= COOP_MAX_PLAYERS || !bl_msg_ok(data, len, &m)) return;
    if (m.what == BL_ITEM) {
        if (bl_on()) {
            struct BlPeer *p = bl_peer(&bl_known, m.tag, false, now);
            bool again = m.flags & BL_AGAIN;
            if (!p) {  // (somebody new: their counts come. What is sent again is for a player who knows them)
                if (again) return;
                p = bl_peer(&bl_known, m.tag, true, now), p->top = m.a - 1, p->met = bl_tooks.seq;
            }
            p->slot = origin;
            if (!again && bl_early(p, m.a)) return;
            if (!bl_room(&m)) {  // (it stays missing, and is asked for again)
                if (m.a > p->top) bl_upto(p, m.a);
                return;
            }
            if (!bl_take(p, m.a)) return;  // (we have it)
            if (again) bl.since_ns = p->ask_ns = now, bl.back = true, p->tries = 0;
            if (m.type == BL_TAKEN) {
                CoopBagTaken t;
                memcpy(&t, m.data, sizeof t);
                bl_took_by(m.tag, p->met, &t, now);
                return;
            }
            CoopSharedInv e;
            if (again && m.type == COOP_EV_SHAREDINV && (memcpy(&e, m.data, sizeof e), e.kind == COOP_SINV_PROG || e.kind == COOP_SINV_POUCH)) {
                bl_replayed(&e, origin);
                return;
            }
        }
        if (m.type == BL_TAKEN || bl_void(&m)) return;
        if (m.type == COOP_EV_SHAREDINV) sharedinv_ev(m.data, m.len, origin);
        else sharedinv_dish_ev(m.data, m.len, origin);
        return;
    }
    if (!bl_on()) return;
    if (m.what == BL_WANT) {
        if (m.tag != bl.tag) return;  // (another player's, or our pouch of before)
        bl.want_ask &= ~(1u << origin), bl.since_ns = now;
        bl.out[origin].on = m.a <= bl_log.last;
        bl.out[origin].next = m.a, bl.out[origin].end = bl_log.last;
        return;
    }
    struct BlPeer *p = bl_peer(&bl_known, m.tag, false, now);
    if (m.what == BL_GONE) {
        if (p) bl_lost(origin, bl_forgo(p, m.a));
        return;
    }
    if (!p) p = bl_peer(&bl_known, m.tag, true, now), p->top = m.a, p->met = bl_tooks.seq;  // (a first meeting: the counts)
    p->slot = origin, p->tries = 0;
    bl_lost(origin, (int)bl_upto(p, m.a));
    if (op_behind(origin, now)) bl_forgo(p, p->top + 1);  // (their pouch is to become ours)
    if (p->missing) LOG("[seamless] bag log: we missed %d changes of player %d\n", p->missing, origin);
    bl.want_last &= ~(1u << origin);
    bl_ask(p, now);
    if (!(m.flags & BL_ASKS) || !bl_say_last(origin, false)) return;
    bl.want_ask |= 1u << origin, bl.since_ns = now;
}
// Every frame: what the others miss goes out, what we miss is asked for again.
static void bl_frame(uint64_t now) {
    if (!bl_on()) return;
    uint32_t there = coop_net_players(5.0);
    int budget = BL_BURST;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (!bl.out[p].on || !(there >> p & 1)) continue;
        uint32_t first = bl_first(&bl_log);
        if (bl.out[p].next < first) {
            if (!bl_say(p, BL_GONE, 0, bl.tag, first, NULL)) continue;
            LOG("[seamless] bag log: player %d is too far behind: %u changes are not kept any more\n", p, first - bl.out[p].next);
            bl.out[p].next = first;
        }
        uint32_t from = bl.out[p].next;
        for (; budget > 0 && bl.out[p].next <= bl.out[p].end; budget--, bl.out[p].next++)
            if (!bl_say(p, BL_ITEM, BL_AGAIN, bl.tag, bl.out[p].next, bl_at(&bl_log, bl.out[p].next))) break;
        if (bl.out[p].next != from) bl.since_ns = now;
        if (bl.out[p].next <= bl.out[p].end) continue;
        bl.out[p].on = false;
        LOG("[seamless] bag log: what player %d missed is sent, up to change %u\n", p, bl.out[p].end);
    }
    for (int i = 0; i < BL_PEERS; i++) {
        struct BlPeer *p = &bl_known.p[i];
        if (!p->missing || now - p->ask_ns < BL_ASK_NS || !(there >> p->slot & 1)) continue;
        if (p->tries++ < 6) { bl_ask(p, now); continue; }
        LOG("[seamless] bag log: %d changes of player %d do not come: the counts are compared\n", p->missing, p->slot);
        bl_forgo(p, p->top + 1);
        sinv.want_inv_snap = true, sinv.send_sync_req |= 1;
    }
}
// true: a meeting is under way, our counts (floors) wait. In front of every sinv_peer_sessions that sends them.
static bool bl_hold(uint64_t now) {
    if (!bl_on()) return false;
    uint32_t there = coop_net_players(5.0);
    if (sinv_peer_sessions(bl.sess)) bl.say = true, sinv.snap_n = sinv.snap_pos = 0;  // (counts on their way are old: they start again)
    if (bl.say) {
        if (!there || !bl_say_last(-1, true)) return true;  // (nobody to compare with yet)
        bl.say = false, bl.since_ns = now, bl.want_last = bl.want_ask = there;
    }
    bool wait = ((bl.want_last | bl.want_ask) & there) != 0;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) wait |= bl.out[p].on && (there >> p & 1);
    for (int i = 0; i < BL_PEERS; i++) wait |= bl_known.p[i].missing && (there >> bl_known.p[i].slot & 1);
    if (!wait) {
        bl.want_last = bl.want_ask = 0;
        if (bl.back && (sinv.in_n || sinv.dish_q_n)) return true;  // (they came, they are not in our pouch yet)
        bl.back = false;
        return false;
    }
    if (now - bl.since_ns < BL_ANSWER_NS) return true;
    LOG("[seamless] bag log: no answer: the counts are compared\n");
    for (int p = 0; p < COOP_MAX_PLAYERS; p++)
        if (bl.out[p].on) bl_list_to(p);  // (what they still miss comes with the counts)
    bl_list_in();
    bl.want_last = bl.want_ask = 0, bl.back = false;
    return false;
}
