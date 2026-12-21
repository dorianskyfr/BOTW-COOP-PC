// Seamless G6. Only service existing receipts. No new grants until the native
// pouch adapter and a durable peer playthrough binding are both available.
#include "seamless_trade_wire.h"
_Static_assert(sizeof(StWire) <= COOP_EVENT_DATA, "G6 must fit one reliable event");

static bool sj_restore_checked(void);
static void st_receive(int origin, const uint8_t *data, int len) {
    if (!st_enabled() || !seamless_prog_on() || !sj_restore_checked() || len != sizeof(StWire) ||
        origin < 0 || origin >= COOP_MAX_PLAYERS || origin == coop_net_my_id()) return;
    const SjPeer *p = &sid_peer[origin];
    if (!p->session || p->session != coop_net_player_session(origin) || p->dup ||
        p->mode < 0 || p->mode != splay.mode || !sj_uid_ok(p->play) || !sj_uid_ok(p->uid)) return;
    for (int i = 0; i < COOP_MAX_PLAYERS; ++i)
        if (i != origin && i != coop_net_my_id() && sid_peer[i].session &&
            sid_peer[i].session == coop_net_player_session(i) && !strcmp(sid_peer[i].uid, p->uid)) return;
    StOwner peer = {.mode = p->mode};
    strcpy(peer.uid, p->uid);
    strcpy(peer.play, p->play);
    StWire reply;
    bool send = false;
    pthread_mutex_lock(&st_lock);
    StStore *s = &st_store;
    StLog *l = &s->log;
    if (l->file && !s->frozen && !strcmp(l->owner.uid, sid.uid) &&
        !strcmp(l->owner.play, splay.id) && l->owner.mode == splay.mode) {
        StTrade t;
        int op = st_decode(&t, &peer, &l->owner, data, len);
        int k = op ? st_find(&l->ledger, t.tid) : -1;
        if (k >= 0 && (op == ST_SEND_OFFER || op == ST_SEND_CANCEL)) {
            int result = st_offer(l, peer.uid, &t, op == ST_SEND_CANCEL, false, time(NULL));
            if (result == ST_ACK || result == ST_NACK)
                send = st_encode(&reply, &l->owner, &peer, &l->ledger.t[k],
                                 result == ST_ACK ? ST_SEND_ACK : ST_SEND_NACK);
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
