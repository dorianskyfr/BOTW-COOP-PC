// Part of runtime/coop.c (included by sharedinv.inc before sharedinv_frame, same translation unit).
// (BOTW Seamless Coop, ONEPOUCH) Shared inventory: a player whose game is behind the group's takes the group's pouch,
// the group never takes theirs. Rules without the game: runtime/coop_onepouch.h, tests/test_seamless_onepouch.c.
//
// - A save chosen from the menu: what we had got since was sent to everybody as used up, and its chests opened again.
//   It now goes as after a death: the pouch of before comes back, the session's chests stay open.
// - A game that crashed and comes back with an older save: each side was raised to the other's counts, so all that the
//   group had used, sold or eaten since came back for everyone, and the session's chests gave their things again.
//   Everybody says who they are, and the tag of their pouch, before anything of that pouch is sent (OP_HERE). Those who
//   knew that player with another tag do not take their counts, and send their own list and chests. A player who only
//   lost the connection has the same tag: both kept playing, the counts are raised as before. So they are at a first
//   meeting, and between players who all start from a save (nobody is "the group" for the first 10 s).
//   Who starts keeps their pouch to themselves until everybody has answered (OP_ANSWER_NS at most), and who knew them says
//   so to all (OP_BEHIND): a player who joined meanwhile took the old counts and passed them on.
// Older versions drop these messages and do as before. SAVAGEWIND_COOP_ONEPOUCH=0: off.
#include "../coop_onepouch.h"
#define OP_BACK_NS 180000000000ull   // the counts of who comes back are not taken for so long, or until OP_DONE
#define OP_SETTLE_NS 10000000000ull
#define OP_PART_NS 15000000000ull
#define OP_ANSWER_NS 8000000000ull
#define OP_OWN_NS 180000000000ull    // a save played on alone for so long (its load too) is not just an older one
static bool op_switch(void) {
    static int on = -1;
    return sw_on_c(ONEPOUCH, &on);
}
static bool op_on(void) { return op_switch() && shared_inv_on(); }
static const char *sid_uid_of(int slot);  // (seamless_identity.inc)
static void sid_load(void);
static uint64_t sid_seed(void);
static OpSeen op_seen;
static struct { uint64_t id, tag, session, back_ns; bool send, flags, tell; int flag_pos; } op_peer[COOP_MAX_PLAYERS];
static struct {
    int to, pos, dish_pos;  // to -1: nothing on its way
    int n, dish_n;
    int32_t rupees;
    uint64_t since_ns;
    bool begun, rupees_sent;
    struct PouchCount it[POUCH_MAX];
    struct WbSnap wb;
    CoopDish dish[COOP_DISH_MAX];
} op_out = {.to = -1};
static struct {
    int from, n, want, dish_n;  // from -1: no list is coming in
    int32_t rupees;
    uint64_t ns;
    struct PouchCount it[POUCH_MAX];
    struct WbSnap wb;
    CoopDish dish[COOP_DISH_MAX];
} op_in = {.from = -1};
static struct {
    uint64_t tag, had, born_ns, meet_ns, off_ns, sess[COOP_MAX_PLAYERS];  // had: the tag whose list came
    uint64_t asked_ns, behind_ns;                                // behind: the group's list is to come, ours stays here
    uint32_t answers;
    int here, tries;                                             // here: OP_HERE to say, 1: and asks theirs, 2: an answer
    bool settled, done_say, answer;
} op_me;
static bool op_load;    // a save we chose is loading
static bool op_keep;    // it was, and the group's pouch comes back after it, whoever is still there

static bool op_say(int to, int what, int32_t v, const char *name) {
    CoopSharedInv ev = {.kind = COOP_SINV_GROUP, .orb_delta = (int8_t)what, .delta = v};
    if (name) snprintf(ev.name, sizeof ev.name, "%s", name);
    if (what == OP_ITEM) {
        static const struct WbSnap none;
        wb_note_gain(ev.name, sizeof ev.name, &op_out.wb, &none, false);
    }
    if (!coop_sharedinv_ok(&ev)) return true;  // (nothing the other side would take: not again)
    return to < 0 ? coop_net_send_event(COOP_EV_SHAREDINV, &ev, sizeof ev)
                  : coop_net_send_event_to(to, COOP_EV_SHAREDINV, &ev, sizeof ev);
}
static bool op_say_tag(int to, int what, int32_t v, uint64_t tag) {
    char t[17];
    snprintf(t, sizeof t, "%016llx", (unsigned long long)tag);
    return op_say(to, what, v, t);
}
// Our pouch is a save's from here on, with nobody of the group there: it is another one for them.
static void op_new_pouch(void) {
    op_me.tag = 0, op_me.settled = op_me.done_say = false, op_me.meet_ns = 0, op_me.born_ns = plat_now_ns();
    op_me.asked_ns = op_me.behind_ns = 0, op_me.answers = 0, op_keep = false;
    bl_new_pouch();  // (BAGLOG)
    if (!op_switch()) return;
    sinv.inv_was_on = false, sinv.prev_n = -1;  // (or the save's difference would go out as things used up)
    sinv.rupees_was_on = false, sinv.prev_rupees = -1;
    sinv.dish_base_have = false;
    memset(&sinv_short, 0, sizeof sinv_short);
    sinv.snap_n = sinv.snap_pos = 0;
    memset(sinv.inv_peer_sess, 0, sizeof sinv.inv_peer_sess);  // (to be put together with theirs again)
    memset(sinv.rupee_peer_sess, 0, sizeof sinv.rupee_peer_sess);
    memset(sinv.dish_peer_sess, 0, sizeof sinv.dish_peer_sess);
}
static void op_forget(void) {  // another game from here on
    op_new_pouch();
    op_seen.n = op_seen.next = 0;
    memset(op_peer, 0, sizeof op_peer);
    op_out.to = op_in.from = -1, op_load = op_keep = false;
}
// A list is coming in: the changes that arrive behind it are applied after it.
static bool op_waiting(uint64_t now) {
    if (op_in.from < 0) return false;
    if (now - op_in.ns < OP_PART_NS) return true;
    LOG("[seamless] one pouch: player %d's list stopped (%d of %d)\n", op_in.from, op_in.n, op_in.want);
    op_in.from = -1;
    if (op_me.tries++ < 3) op_say_tag(-1, OP_AGAIN, 0, op_me.tag);
    return false;
}
// Nothing of our pouch goes out yet: we have just started and not everybody has said whether they knew us, or the group's
// list is to come.
static bool op_hold(uint64_t now) {
    if (op_me.behind_ns && (op_me.had == op_me.tag || now - op_me.behind_ns >= OP_BACK_NS)) op_me.behind_ns = 0;
    uint32_t there = coop_net_players(5.0);
    op_me.answers &= there;
    if (!there) return false;
    if (op_me.behind_ns) return true;
    return !op_me.settled && op_me.asked_ns && now - op_me.asked_ns < OP_ANSWER_NS && (there & ~op_me.answers);
}
// Before anything of our pouch is sent to somebody new. false: it has to wait.
static bool op_told(uint64_t now) {
    sid_load();  // (once: free co-op reads it later)
    if (!op_me.tag) {
        op_me.tag = sid_seed() | 1, op_me.tries = 0;
        memset(op_me.sess, 0, sizeof op_me.sess);
    }
    if (sinv_peer_sessions(op_me.sess)) op_me.here = 1;
    bool there = coop_net_players(5.0) != 0;
    if (!op_me.settled && there) {
        if (!op_me.meet_ns) op_me.meet_ns = now;
        else if (now - op_me.meet_ns > OP_SETTLE_NS) op_me.settled = true;
    }
    const char *uid = sid_uid_of(coop_net_my_id());
    if (!uid || !uid[0]) return true;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++)
        if (op_peer[p].tell) {
            if (!op_say_tag(-1, OP_BEHIND, 0, op_peer[p].tag)) return !there;
            op_peer[p].tell = false;
        }
    if (!op_me.here) return !op_hold(now);
    char me[33];
    snprintf(me, sizeof me, "%016llx%016llx", (unsigned long long)op_id(uid), (unsigned long long)op_me.tag);
    int32_t v = (op_me.here == 1 ? OP_ASK : 0) | (now - op_me.born_ns > OP_OWN_NS ? OP_OWN : 0) |
                (op_me.answer ? OP_ANS : 0);
    if (!op_say(-1, OP_HERE, v, me)) return !there;
    if (op_me.here == 1) op_me.asked_ns = now;
    op_me.here = 0, op_me.answer = false;
    return !op_hold(now);
}

static void op_list_done(void) {
    LOG("[seamless] one pouch: player %d stayed, we come back: their %d kinds and %d dishes are ours\n", op_in.from, op_in.n,
        op_in.dish_n);
    memcpy(sinv.prev, op_in.it, sizeof op_in.it[0] * (size_t)op_in.n);
    sinv.prev_n = op_in.n, sinv.inv_was_on = true;
    wb_sinv = op_in.wb;
    if (op_in.rupees >= 0 && shared_rupees_on()) sinv.prev_rupees = op_in.rupees, sinv.rupees_was_on = true;
    if (shared_dish_on()) {
        memcpy(sinv.dish_base, op_in.dish, sizeof op_in.dish[0] * (size_t)op_in.dish_n);
        sinv.dish_base_n = op_in.dish_n, sinv.dish_base_have = true;
    }
    sinv_reload = 2;  // (as after a death: sinv_reload_restore makes our pouch this one, nothing is sent)
    op_me.had = op_me.tag, op_me.done_say = true;
    sinv.snap_n = sinv.snap_pos = 0;  // (the older save's counts still on their way: not after OP_DONE)
}
static bool op_behind(int origin, uint64_t now) {  // their counts are an older save's
    return op_peer[origin].back_ns && now - op_peer[origin].back_ns < OP_BACK_NS;
}
static void op_here_rx(const CoopSharedInv *ev, int origin, uint64_t now) {
    uint64_t id, tag, session = coop_net_player_session(origin);  // (0 on a guest for another guest)
    if (!op_hex(ev->name, 0, &id) || !op_hex(ev->name, 16, &tag)) return;
    if ((ev->delta & OP_ASK) && !op_me.here) op_me.here = 2;
    if (ev->delta & OP_ASK) op_me.answer = true;
    if (ev->delta & OP_ANS) op_me.answers |= 1u << origin;
    bool back = op_seen_back(&op_seen, id, tag, now);
    if (back && (!op_me.settled || (ev->delta & OP_OWN))) op_seen_set(&op_seen, id, back = false);
    if (op_peer[origin].id != id || op_peer[origin].tag != tag) memset(&op_peer[origin], 0, sizeof op_peer[origin]);
    else if (!(ev->delta & OP_ASK)) return;
    op_peer[origin].id = id, op_peer[origin].tag = tag, op_peer[origin].session = session;
    op_peer[origin].flags = true, op_peer[origin].flag_pos = 0;
    if (!back) return;
    LOG("[seamless] one pouch: player %d was here before and starts from a save: our pouch counts\n", origin);
    op_peer[origin].send = op_peer[origin].tell = true, op_peer[origin].back_ns = now;
}
static void op_behind_rx(uint64_t tag, uint64_t now) {
    if (tag == op_me.tag) {
        if (op_me.had == tag) op_me.done_say = true;  // (we have the list since: they missed it)
        else op_me.behind_ns = now;
        return;
    }
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (op_peer[p].tag != tag || op_peer[p].back_ns) continue;
        op_peer[p].back_ns = now, op_seen_set(&op_seen, op_peer[p].id, true);
        op_peer[p].send = op_me.settled && !op_me.behind_ns;
    }
}
// true: this message ends here.
static bool op_event(const CoopSharedInv *ev, int origin) {
    if (origin < 0 || origin >= COOP_MAX_PLAYERS || !op_on()) return ev->kind == COOP_SINV_GROUP;
    uint64_t now = plat_now_ns(), tag = 0;
    if (ev->kind == COOP_SINV_ITEM_FLOOR || ev->kind == COOP_SINV_RUPEE_FLOOR) return op_behind(origin, now);
    if (ev->kind != COOP_SINV_GROUP) return false;
    int what = ev->orb_delta;
    if (what == OP_HERE) op_here_rx(ev, origin, now);
    else if (what == OP_BEHIND) {
        if (op_hex(ev->name, 0, &tag)) op_behind_rx(tag, now);
    } else if (what == OP_DONE || what == OP_AGAIN) {
        if (!op_hex(ev->name, 0, &tag) || op_peer[origin].tag != tag) return true;
        if (what == OP_DONE) op_peer[origin].back_ns = 0, op_peer[origin].send = false, op_seen_set(&op_seen, op_peer[origin].id, false);
        else if (!op_peer[origin].back_ns) return true;
        else op_peer[origin].send = true, op_peer[origin].back_ns = now;
    } else if (what == OP_BEGIN) {
        if (!op_hex(ev->name, 0, &tag) || tag != op_me.tag || op_me.had == tag || (op_waiting(now) && origin != op_in.from)) return true;  // (another's, or one is enough)
        op_in.from = origin, op_in.ns = now, op_in.n = op_in.dish_n = op_in.wb.n = 0;
        op_in.want = ev->delta, op_in.rupees = -1;
        int w = 0;  // (what waited here is in that list already)
        for (int i = 0; i < sinv.in_n; i++) {
            int k = sinv.in_q[i].kind;
            if (k != COOP_SINV_ITEM && k != COOP_SINV_ITEM_FLOOR && k != COOP_SINV_RUPEE_DELTA && k != COOP_SINV_RUPEE_FLOOR)
                sinv.in_q[w++] = sinv.in_q[i];
        }
        sinv.in_n = w, sinv.dish_q_n = 0;
        bl_list_in();  // (BAGLOG: so are the changes we missed)
    } else if (origin != op_in.from) return true;
    else if (what == OP_RUPEES) op_in.rupees = ev->delta;
    else if (what == OP_ITEM && op_in.n < POUCH_MAX) {
        struct PouchCount *p = &op_in.it[op_in.n++];
        CoopSharedInv e = *ev;
        struct WBonus b[WB_MAX];
        int bn = wb_unpack(e.name, sizeof e.name, b);
        snprintf(p->name, sizeof p->name, "%s", e.name);
        p->count = e.delta;
        for (int i = 0; wb_weapon(e.name) && i < e.delta && op_in.wb.n < WB_SNAP_MAX; i++) {
            wb_name_set(op_in.wb.e[op_in.wb.n].name, sizeof op_in.wb.e[0].name, e.name);
            op_in.wb.e[op_in.wb.n++].b = i < bn ? b[i] : (struct WBonus){0, 0};
        }
    } else if (what == OP_END) {
        bool whole = op_in.n == op_in.want && op_in.dish_n == ev->delta;
        if (whole) op_list_done();
        else {
            LOG("[seamless] one pouch: player %d's list is not whole (%d of %d): not used\n", origin, op_in.n, op_in.want);
            if (op_me.tries++ < 3) op_say_tag(-1, OP_AGAIN, 0, op_me.tag);
        }
        op_in.from = -1;
    }
    if (origin == op_in.from) op_in.ns = now;
    return true;
}
static bool op_dish_event(const CoopSharedDish *e, int origin) {
    uint64_t now = plat_now_ns();
    if (e->kind != COOP_SDISH_FLOOR || origin < 0 || origin >= COOP_MAX_PLAYERS || !op_on()) return false;
    if (e->count) return op_behind(origin, now);
    if (op_waiting(now) && origin == op_in.from && op_in.dish_n < COOP_DISH_MAX) op_in.dish[op_in.dish_n++] = e->dish;
    return true;  // (count 0: a list's, maybe not ours)
}
static void op_send_list(void) {
    for (int budget = 24; budget > 0; budget--) {
        if (!op_out.begun) {
            if (!op_say_tag(op_out.to, OP_BEGIN, op_out.n, op_peer[op_out.to].tag)) return;
            op_out.begun = true;
        } else if (op_out.pos < op_out.n) {
            if (!op_say(op_out.to, OP_ITEM, op_out.it[op_out.pos].count, op_out.it[op_out.pos].name)) return;
            op_out.pos++;
        } else if (!op_out.rupees_sent) {
            if (op_out.rupees >= 0 && !op_say(op_out.to, OP_RUPEES, op_out.rupees, NULL)) return;
            op_out.rupees_sent = true;
        } else if (op_out.dish_pos < op_out.dish_n) {
            CoopSharedDish sd = {0};
            sd.kind = COOP_SDISH_FLOOR, sd.count = 0, sd.dish = op_out.dish[op_out.dish_pos];
            if (!coop_net_send_event_to(op_out.to, COOP_EV_SHAREDINV_DISH, &sd, sizeof sd)) return;
            op_out.dish_pos++;
        } else {
            if (!op_say(op_out.to, OP_END, op_out.dish_n, NULL)) return;
            LOG("[seamless] one pouch: our %d kinds and %d dishes sent to player %d\n", op_out.n, op_out.dish_n, op_out.to);
            op_out.to = -1;
            return;
        }
    }
}
// true: our list is on its way, nothing else of our pouch goes between its parts.
static bool op_frame(uint64_t now) {
    if (op_me.done_say && !sinv_reload && op_say_tag(-1, OP_DONE, 0, op_me.had)) op_me.done_say = false, op_me.settled = true;
    if (op_out.to >= 0) {
        bool there = coop_net_players(10.0) >> op_out.to & 1;
        if (there && now - op_out.since_ns < OP_PART_NS) { op_send_list(); return op_out.to >= 0; }
        if (there) op_peer[op_out.to].send = true;  // (the link did not take it: whole again later)
        op_out.to = -1;
        return false;
    }
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        uint64_t session = coop_net_player_session(p);
        if (session && op_peer[p].session && session != op_peer[p].session && op_peer[p].tag)
            memset(&op_peer[p], 0, sizeof op_peer[p]);  // (somebody else, or the same one again: they say who first)
        if (op_peer[p].send && (coop_net_players(5.0) >> p & 1) && !sinv.in_n && !sinv.dish_q_n && sinv.inv_was_on && sinv.prev_n >= 0 &&
            (!shared_rupees_on() || sinv.rupees_was_on)) {
            op_peer[p].send = false;
            op_out.to = p, op_out.pos = op_out.dish_pos = op_out.n = 0;
            op_out.begun = op_out.rupees_sent = false, op_out.since_ns = now;
            bl_list_to(p);  // (BAGLOG: all that we did is in it)
            for (int i = 0; i < sinv.prev_n; i++)  // (as told to everybody so far: what comes after is told after)
                if (op_item_ok(sinv.prev[i].name, sinv.prev[i].count)) op_out.it[op_out.n++] = sinv.prev[i];
            op_out.wb = wb_sinv;
            op_out.rupees = shared_rupees_on() && sinv.rupees_was_on ? sinv.prev_rupees : -1;
            op_out.dish_n = 0;
            for (int i = 0; shared_dish_on() && sinv.dish_base_have && i < sinv.dish_base_n; i++) {
                CoopSharedDish sd = {.kind = COOP_SDISH_FLOOR, .count = 0, .dish = sinv.dish_base[i]};
                if (coop_shared_dish_ok(&sd)) op_out.dish[op_out.dish_n++] = sinv.dish_base[i];
            }
            return true;
        }
        for (int budget = 8; op_peer[p].flags && budget > 0;) {  // (their content is in the pouch we share)
            if (op_peer[p].flag_pos >= session_world_flag_n) { op_peer[p].flags = false; break; }
            const struct SessionFlag *f = &session_world_flags[op_peer[p].flag_pos];
            if (f->hashid && !f->keys && !(f->money && !shared_rupees_on()) && op_flag(f->flag)) {
                EvWorld w = {.pos = {SP_DONE_POS, 0, 0}, .hashid = f->hashid, .area = f->area};
                snprintf(w.flag, sizeof w.flag, "%s", f->flag);
                if (!coop_net_send_event_to(p, EV_WORLD, &w, sizeof w)) break;
                budget--;
            }
            op_peer[p].flag_pos++;
        }
    }
    return false;
}
// A save is loading: the game's flags and pouch are the save's while our Link still stands in the world of before, and the
// whole load can pass without a frame out of the world (seen in game: the group's pouch became the save's).
static bool op_loading(void) { return op_on() && reload_guard(); }
static void dbag_load_begins(void), dbag_load_chosen(void);  // (seamless_deathbag.inc)
// Every frame, also while we load.
static void op_watch(void) {
    static bool was;
    uint64_t now = plat_now_ns();
    if (op_on() || !coop_net_players(5.0)) op_me.off_ns = 0;
    else if (!op_me.off_ns) op_me.off_ns = now;
    else if (now - op_me.off_ns > 5000000000ull && op_seen.n) op_forget();  // (each their own pouch now: sharing starts again)
    uint32_t there = coop_net_players(5.0);
    for (int p = 0; there && p < COOP_MAX_PLAYERS; p++)
        if ((there >> p & 1) && op_peer[p].id) op_seen_heard(&op_seen, op_peer[p].id, now);
    bool loads = op_loading();
    if (loads && !was) dbag_load_begins();
    was = loads;
    if (op_load && !loads) op_load = false, op_keep = true, sinv_reload = 2, sinv_restored = false;
}
// A save we chose is loading. true: we stay with the group's pouch and chests.
static bool op_save_chosen(void) {
    op_keep = false;  // (an earlier load's)
    op_load = op_loading() && sinv.inv_was_on && !hostsave_on() && coop_net_players(30.0);
    if (op_load) dbag_load_chosen();
    else if (!op_me.settled) op_me.born_ns = plat_now_ns();  // (the first save of this game, read with the others there already)
    return op_load;
}
