// Seamless G6, network side. Answers what the ledger already knows; an item to add or to take back waits for
// seamless_trade_give.inc, which owns the pouch.
#include "seamless_trade_wire.h"
_Static_assert(sizeof(StWire) <= COOP_EVENT_DATA, "G6 must fit one reliable event");

static bool sj_restore_checked(void);
#define ST_IN_MAX 8
static struct { StTrade t; int pid; } st_in[ST_IN_MAX];  // offers to put in our pouch, oldest first (more: offered again)
static int st_in_n;
static int st_in_find(const char *tid) {
    int i = 0;
    while (i < st_in_n && strcmp(st_in[i].t.tid, tid)) i++;
    return i;
}
static void st_in_drop(int i) {
    if (i < st_in_n) memmove(st_in + i, st_in + i + 1, (size_t)(--st_in_n - i) * sizeof *st_in);
}
static struct { char tid[ST_ID_LEN]; } st_ret[16];     // gifts the other side will never take: back in our pouch
static int st_ret_n;

// Player `origin`'s durable identity, only while their session is current and unique.
static bool st_peer_owner(int origin, StOwner *out) {
    if (origin < 0 || origin >= COOP_MAX_PLAYERS || origin == coop_net_my_id()) return false;
    const SjPeer *p = &sid_peer[origin];
    if (!p->session || p->session != coop_net_player_session(origin) || p->dup ||
        p->mode < 0 || p->mode != splay.mode || !sj_uid_ok(p->play) || !sj_uid_ok(p->uid)) return false;
    for (int i = 0; i < COOP_MAX_PLAYERS; ++i)
        if (i != origin && i != coop_net_my_id() && sid_peer[i].session &&
            sid_peer[i].session == coop_net_player_session(i) && !strcmp(sid_peer[i].uid, p->uid)) return false;
    *out = (StOwner){.mode = p->mode};
    strcpy(out->uid, p->uid);
    strcpy(out->play, p->play);
    return true;
}
// A gift belongs to one playthrough of the receiver: the end of its id is the start of that playthrough's id.
static bool st_bound(const StTrade *t, const StOwner *to) { return !strncmp(t->tid + 24, to->play, 8); }

static void st_receive(int origin, const uint8_t *data, int len) {
    StOwner peer;
    if (!st_gifts_on() || !seamless_prog_on() || !sj_restore_checked() || len != sizeof(StWire) ||
        !st_peer_owner(origin, &peer)) return;
    StWire reply;
    bool send = false;
    if (!st_enter()) return;  // (the disk is at work: they send it again every few seconds)
    StStore *s = &st_store;
    StLog *l = &s->log;
    if (l->file && !s->frozen && !strcmp(l->owner.uid, sid.uid) &&
        !strcmp(l->owner.play, splay.id) && l->owner.mode == splay.mode) {
        StTrade t;
        int op = st_decode(&t, &peer, &l->owner, data, len);
        int k = op ? st_find(&l->ledger, t.tid) : -1;
        if ((op == ST_SEND_OFFER || op == ST_SEND_CANCEL) && st_bound(&t, &l->owner)) {
            if (op == ST_SEND_CANCEL) st_in_drop(st_in_find(t.tid));
            int result = st_offer(l, peer.uid, &t, op == ST_SEND_CANCEL, false, time(NULL));
            if (result == ST_WAIT && op == ST_SEND_OFFER && k < 0 && st_in_n < ST_IN_MAX && st_in_find(t.tid) == st_in_n)
                st_in[st_in_n].t = t, st_in[st_in_n++].pid = origin;
            if ((result == ST_ACK || result == ST_NACK) && (k = st_find(&l->ledger, t.tid)) >= 0)
                send = st_encode(&reply, &l->owner, &peer, &l->ledger.t[k],
                                 result == ST_ACK ? ST_SEND_ACK : ST_SEND_NACK);
        } else if (k >= 0 && t.state == ST_CANCELLED && st_answer(l, peer.uid, &t, false) == ST_WAIT) {
            int i = 0;
            while (i < st_ret_n && strcmp(st_ret[i].tid, t.tid)) i++;
            if (i == st_ret_n && st_ret_n < 16) strcpy(st_ret[st_ret_n++].tid, t.tid);
        } else if (k >= 0 && st_answer(l, peer.uid, &t, false) == ST_CONFIRM) {
            StTrade local = l->ledger.t[k];
            if (st_record(s, &local, ST_DELIVERED, time(NULL)) == -2)
                LOG("[seamless] G6 stopped: receipt storage failed\n");
        }
    }
    pthread_mutex_unlock(&st_lock);
    // Saturation is safe: a repeated request gets the same durable decision.
    if (send && !coop_net_send_event_to(origin, COOP_EV_SEAMLESS_TRADE, &reply, sizeof reply))
        LOG("[seamless] G6 receipt deferred until peer retry\n");
}
