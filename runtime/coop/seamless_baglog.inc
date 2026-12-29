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
// SAVAGEWIND_COOP_BAGLOG=0: off (what the others send is still understood).
#include "seamless_baglog.h"
#define BL_ANSWER_NS 20000000000ull  // no answer and nothing coming in for so long: the counts as before
#define BL_ASK_NS 3000000000ull      // still something missing: asked for again
#define BL_BURST 24                  // changes sent again per frame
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
// Our pouch is another one from here on: nothing of before is played back.
static void bl_new_pouch(void) {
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
                p = bl_peer(&bl_known, m.tag, true, now), p->top = m.a - 1;
            }
            p->slot = origin;
            if (!again && bl_early(p, m.a)) return;
            if (!bl_room(&m)) {  // (it stays missing, and is asked for again)
                if (m.a > p->top) bl_upto(p, m.a);
                return;
            }
            if (!bl_take(p, m.a)) return;  // (we have it)
            if (again) bl.since_ns = p->ask_ns = now, bl.back = true, p->tries = 0;
            CoopSharedInv e;
            if (again && m.type == COOP_EV_SHAREDINV && (memcpy(&e, m.data, sizeof e), e.kind == COOP_SINV_PROG || e.kind == COOP_SINV_POUCH)) {
                bl_replayed(&e, origin);
                return;
            }
        }
        if (bl_void(&m)) return;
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
    if (!p) p = bl_peer(&bl_known, m.tag, true, now), p->top = m.a;  // (a first meeting: the counts)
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
