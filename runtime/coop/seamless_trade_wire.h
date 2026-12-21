// Seamless G6. One directed reliable event, never a native struct dump.
// The endpoint fingerprint detects stale routing across saves. It is not authentication.
#ifndef SEAMLESS_TRADE_WIRE_H
#define SEAMLESS_TRADE_WIRE_H
#include "seamless_trade_log.h"
#include "../update_crypto.h"

enum { ST_SEND_OFFER = 1, ST_SEND_CANCEL, ST_SEND_ACK, ST_SEND_NACK };
typedef struct {
    uint8_t version, op, mode, type;
    char tid[32], item[40];
    uint8_t words[12], endpoints[28];
} StWire;
_Static_assert(sizeof(StWire) == 116, "G6 event size");

static bool st_route(StWire *w, const StOwner *src, const StOwner *dst) {
    if (!st_id_ok(src->uid) || !st_id_ok(dst->uid) || !strcmp(src->uid, dst->uid) ||
        !st_id_ok(src->play) || !st_id_ok(dst->play) || src->mode != dst->mode ||
        (src->mode != 0 && src->mode != 1)) return false;
    UcSha256 h;
    uint8_t hash[32];
    uc_sha256_init(&h);
    uc_sha256_update(&h, src->uid, 32);
    uc_sha256_update(&h, src->play, 32);
    uc_sha256_update(&h, dst->uid, 32);
    uc_sha256_update(&h, dst->play, 32);
    uc_sha256_final(&h, hash);
    memcpy(w->endpoints, hash, sizeof w->endpoints);
    return true;
}

static bool st_encode(StWire *w, const StOwner *src, const StOwner *dst, const StTrade *t, int op) {
    if (op < ST_SEND_OFFER || op > ST_SEND_NACK || !st_owned(src, t) ||
        t->role != (op <= ST_SEND_CANCEL ? ST_GIVER : ST_RECEIVER) ||
        t->state != (op <= ST_SEND_CANCEL ? ST_ESCROW : op == ST_SEND_ACK ? ST_DELIVERED : ST_CANCELLED) ||
        strcmp(dst->uid, t->role == ST_GIVER ? t->receiver : t->giver)) return false;
    *w = (StWire){.version = 1, .op = op, .mode = src->mode, .type = t->type};
    memcpy(w->tid, t->tid, 32);
    memcpy(w->item, t->item, strlen(t->item));
    uint32_t v[] = {(uint32_t)t->value, t->mod, t->modval};
    for (int i = 0; i < 12; i++) w->words[i] = (uint8_t)(v[i / 4] >> (8 * (i % 4)));
    return st_route(w, src, dst);
}

static int st_decode(StTrade *out, const StOwner *src, const StOwner *dst, const void *data, size_t len) {
    if (len != sizeof(StWire) || !data) return 0;
    StWire w, expected;
    memcpy(&w, data, len);
    if (w.item[39] || !st_route(&expected, src, dst)) return 0;
    bool offer = w.op <= ST_SEND_CANCEL;
    StTrade t = {.role = offer ? ST_GIVER : ST_RECEIVER, .type = w.type,
                 .state = offer ? ST_ESCROW : w.op == ST_SEND_ACK ? ST_DELIVERED : ST_CANCELLED};
    memcpy(t.tid, w.tid, 32);
    memcpy(t.item, w.item, 40);
    strcpy(t.giver, offer ? src->uid : dst->uid);
    strcpy(t.receiver, offer ? dst->uid : src->uid);
    uint32_t v[3] = {0};
    for (int i = 0; i < 12; i++) v[i / 4] |= (uint32_t)w.words[i] << (8 * (i % 4));
    t.value = (int32_t)v[0], t.mod = v[1], t.modval = v[2];
    t.count = st_stackable(t.type) ? t.value : 1;
    if (!st_encode(&expected, src, dst, &t, w.op) || memcmp(&expected, &w, len)) return 0;
    *out = t;
    return w.op;
}
#endif
