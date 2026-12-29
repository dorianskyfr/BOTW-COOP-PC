// Shared inventory, who comes back with an older save (ONEPOUCH).
// 1. the rules of runtime/coop_onepouch.h and the check of its messages (coop_net.c);
// 2. runtime/coop/seamless_onepouch.inc itself, played by up to 4 players around a small model of sharedinv.inc (counts,
//    floors, polls) and of the network (each link in order, a guest's messages go through the host, "to the host" is
//    seen by everybody, a guest does not know another guest's session). A simulation: no game.
// 3. BAGLOG (runtime/coop/seamless_baglog.inc itself, around the same model): what was done while the connection was lost.
#include "coop_net.c"
#include "coop_steam.c"
#include "coop_onepouch.h"
uint64_t rt_log_bytes;
void rt_log_capped(void) {}
void coop_upnp_start(int port) { (void)port; }
void coop_upnp_stop(void) {}
void coop_upnp_shutdown(void) {}
void coop_upnp_status(CoopUpnpStatus *out) { memset(out, 0, sizeof *out); }
static uint64_t T = 900000000000000ull;  // (the PC has been on for days)
uint64_t plat_now_ns(void) { return T; }

static int fails;
#define CHECK(c) do { if (!(c)) printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), fails++; } while (0)

static void rules(void) {
    OpSeen s = {0};
    CHECK(!op_seen_back(&s, 7, 10, 9));  // first time here
    CHECK(!op_seen_back(&s, 7, 10, 9));  // the connection alone was lost: it kept playing
    CHECK(op_seen_back(&s, 7, 11, 9));   // its game was started again
    CHECK(op_seen_back(&s, 7, 11, 9) && !op_seen_back(&s, 8, 11, 9));  // still behind until it has the list
    op_seen_set(&s, 7, false);
    CHECK(!op_seen_back(&s, 7, 11, 9));
    for (uint64_t i = 100; i < 200; i++) CHECK(!op_seen_back(&s, i, 5, 9));
    CHECK(s.n == OP_SEEN_MAX && op_seen_back(&s, 199, 6, 9));
    CHECK(!op_seen_back(&s, 199, 7, 9 + OP_AWAY_NS) && op_seen_back(&s, 199, 8, 10 + OP_AWAY_NS));  // away for long: not "behind"
    CHECK(op_id("a") != op_id("b") && op_id("a") == op_id("a"));

    CHECK(op_flag("MainField_TBox_Field_Stone_1") && op_flag("CDungeon_TBox_Dungeon_Wood_2"));
    CHECK(op_flag("MainField_Npc_HiddenKorokGround_3") && op_flag("MainField_Weapon_Sword_001_4"));
    CHECK(!op_flag("MainField_Enemy_Bokoblin_Junior_5") && !op_flag("MainField_Item_Fruit_A_6") && !op_flag("Clear_Dungeon001"));

    static const struct { int what; int32_t v; const char *name; bool ok; } m[] = {
        {OP_BEGIN, 200, "0123456789abcdef", true}, {OP_BEGIN, 200, "", false}, {OP_BEGIN, 200, "0123456789abcdeg", false},
        {OP_BEGIN, 1000, "0123456789abcdef", false}, {OP_BEGIN, 1, "0123456789abcdef0", false},
        {OP_HERE, 1, "0123456789abcdef0123456789abcdef", true}, {OP_HERE, 3, "0123456789abcdef0123456789abcdef", true}, {OP_HERE, 7, "0123456789abcdef0123456789abcdef", true}, {OP_HERE, 8, "0123456789abcdef0123456789abcdef", false}, {OP_BEHIND, 0, "0123456789abcdef", true}, {OP_BEHIND, 0, "", false},
        {OP_HERE, 1, "0123456789abcdef", false}, {OP_DONE, 0, "0123456789abcdef", true}, {OP_AGAIN, 1, "0123456789abcdef", false},
        {OP_ITEM, 3, "Item_Ore_A", true}, {OP_ITEM, 3, "", false}, {OP_ITEM, 0, "Item_Ore_A", false}, {OP_ITEM, 1000, "Item_Ore_A", false},
        {OP_END, 3, "", true}, {OP_END, 3, "Item_Ore_A", false}, {OP_RUPEES, 999999, "", true}, {OP_RUPEES, 1000000, "", false},
        {OP_RUPEES, -1, "", false}, {0, 0, "", false}, {OP_BEHIND + 1, 0, "", false}, {-1, 0, "", false},
    };
    for (int i = 0; i < (int)(sizeof m / sizeof *m); i++) {
        CoopSharedInv e = {.kind = COOP_SINV_GROUP, .orb_delta = (int8_t)m[i].what, .delta = m[i].v};
        snprintf(e.name, sizeof e.name, "%s", m[i].name);
        if (coop_sharedinv_ok(&e) != m[i].ok) printf("message %d\n", i), fails++;
    }
}

// ---- 2. the game around it
#undef LOG
#define LOG(...) ((void)0)
#define POUCH_MAX 512
#define WB_MAX 8
#define WB_SNAP_MAX 64
#define COOP_DISH_MAX 60
#define SINV_Q_MAX 256
#define SINV_REPLAYED 1
#define SINV_TWICE 2
#define coop_net_share_inv() 1
#define coop_net_share_rupees() 1
struct PouchCount { char name[64]; int32_t count; };
struct WBonus { int32_t a, b; };
struct WbSnap { int n; struct { char name[48]; struct WBonus b; } e[WB_SNAP_MAX]; };
static void wb_note_gain(char *n, size_t cap, const struct WbSnap *a, const struct WbSnap *b, bool x) { (void)n, (void)cap, (void)a, (void)b, (void)x; }
static int wb_unpack(char *n, size_t cap, struct WBonus *b) { (void)n, (void)cap, (void)b; return 0; }
static bool wb_weapon(const char *n) { return !strncmp(n, "Weapon_", 7); }
static void wb_name_set(char *o, size_t cap, const char *n) { snprintf(o, cap, "%s", n); }
#undef sw_on_c
static bool sw_BAGLOG = true, sw_ONEPOUCH = true;
#define sw_on_c(name, p) (*(p) = 1, sw_##name)
#define EV_WORLD 1
typedef struct { float pos[3]; uint32_t area; char flag[80]; uint32_t hashid; int32_t pad; } EvWorld;
static struct SessionFlag { char flag[80]; uint32_t crc, hashid, area; bool keys, money; } session_world_flags[64];
static int session_world_flag_n;
static bool sharing = true, rupees_shared = true, guard;
static bool shared_inv_on(void) { return sharing; }
static bool shared_rupees_on(void) { return sharing && rupees_shared; }
static bool shared_dish_on(void) { return sharing; }
static bool hostsave_on(void) { return false; }
static bool shared_upgrades_on(void) { return true; }
static bool sinv_pouch_on(void) { return true; }
static int sinv_twin_told(const char *n, int32_t c, uint64_t now) { (void)n, (void)c, (void)now; return 1; }
static bool reload_guard(void) { return guard; }
#include "coop/seamless_race.h"
#define BL_LOG 512  // (each player's own is copied at every turn)
#define BL_TOOK_N 128
#include "coop/seamless_baglog.h"
static struct SsShorts sinv_short;
static int sinv_reload;
static bool sinv_restored;
static bool op_keep;
static struct WbSnap wb_sinv;
static struct {
    bool inv_was_on, rupees_was_on, dish_base_have, want_inv_snap;
    uint8_t send_sync_req;
    int prev_n, in_n, dish_q_n, dish_base_n;
    int32_t prev_rupees;
    uint64_t prog_peer_sess[COOP_MAX_PLAYERS], inv_peer_sess[COOP_MAX_PLAYERS], rupee_peer_sess[COOP_MAX_PLAYERS], dish_peer_sess[COOP_MAX_PLAYERS];
    int snap_n, snap_pos;
    struct PouchCount snap[8];
    struct PouchCount prev[POUCH_MAX];
    CoopSharedInv in_q[SINV_Q_MAX];
    CoopSharedDish dish_q[256];
    CoopDish dish_base[COOP_DISH_MAX];
} sinv;

// who is here, and the links
#define PLAYERS 4
static int me;
static uint64_t sess[PLAYERS], seed = 1;
static const char *const uids[PLAYERS] = {"host", "ann", "bob", "cid"};
static const char *sid_uid_of(int slot) { return slot == me ? uids[me] : ""; }
static void sid_load(void) {}
static uint64_t sid_seed(void) { return seed += 0x9e3779b97f4a7c15ull; }
struct Msg { uint8_t type, from; int len; CoopSharedInv e; EvWorld w; CoopBagLog b; };
static struct Msg link_q[PLAYERS][16384];
static int link_n[PLAYERS], drop_end, eat_n;
static bool cut[PLAYERS];  // the line is dead, the game goes on
static uint64_t sim_session(int p) { return p == me || p == 0 || me == 0 ? sess[p] : 0; }
static int sim_id(void) { return me; }
static uint64_t heard[PLAYERS][PLAYERS];
static uint32_t sim_players(double age) { 
    uint32_t m = 0;
    for (int p = 0; p < PLAYERS; p++) if (p != me && heard[me][p] && T - heard[me][p] <= (uint64_t)(age * 1e9)) m |= 1u << p;
    return m;
 }
static bool sim_to(int to, int type, const void *data, int len) {
    if (cut[me] || (me && !sess[0])) return false;  // (everything goes through the host)
    struct Msg m = {.type = (uint8_t)type, .from = (uint8_t)me, .len = len};
    if (type == COOP_EV_SEAMLESS_BAGLOG) memcpy(&m.b, data, (size_t)len);
    else if (type == EV_WORLD) memcpy(&m.w, data, sizeof m.w);
    else memcpy(&m.e, data, sizeof m.e);
    int heard_by = 0;
    bool all = to < 0 || (to == 0 && me);  // (a guest's message "to the host" cannot be told from one to everybody)
    for (int p = 0; p < PLAYERS; p++)
        if (p != me && sess[p] && !cut[p] && (all || p == to)) { CHECK(link_n[p] < 16384); link_q[p][link_n[p]++] = m, heard_by++; }
    return heard_by > 0;
}
#define coop_net_player_session sim_session
#define coop_net_my_id sim_id
#define coop_net_players sim_players
#define coop_net_send_event(t, d, n) sim_to(-1, t, d, n)
#define coop_net_send_event_to(p, t, d, n) sim_to(p, t, d, n)
static bool sinv_peer_sessions(uint64_t s[COOP_MAX_PLAYERS]) {
    bool changed = false;
    for (int p = 0; p < PLAYERS; p++) {
        uint64_t v = sim_session(p);
        if (!v || s[p] == v) continue;
        changed |= p != me || s[p];
        s[p] = v;
    }
    return changed;
}
static void take(const CoopSharedInv *e, int from);
static void sharedinv_ev(const uint8_t *d, int len, int from) { (void)len; CoopSharedInv e; memcpy(&e, d, sizeof e); take(&e, from); }
static void sharedinv_dish_ev(const uint8_t *d, int len, int from) { (void)d, (void)len, (void)from; }
#include "coop/seamless_baglog.inc"
#include "coop/seamless_onepouch.inc"
static int began, chose;
static void dbag_load_begins(void) { began++; }
static void dbag_load_chosen(void) { chose++; }

// each player's own copy of all that
static const char *const things[] = {"Item_Fruit_A", "Item_Ore_A", "Item_Ore_B", "Item_Ore_C"};
static int32_t bag[4], wallet, hearts, orbs, stamina, seeds, slots[3];
#define STATE(X) X(sinv) X(op_seen) X(op_peer) X(op_out) X(op_in) X(op_me) X(op_load) X(op_keep) X(bl_log) X(bl_known) X(bl) X(bl_tooks) X(bl_new) X(bl_pay) X(bl_slots) X(stamina) X(seeds) X(slots) X(wb_sinv) X(sinv_reload) X(sinv_restored) \
    X(bag) X(wallet) X(hearts) X(orbs) X(session_world_flags) X(session_world_flag_n) X(guard)
#define SIZE(v) + sizeof(v)
static uint8_t kept[PLAYERS][0 STATE(SIZE)];
static void be(int p) {
    if (p == me) return;
    uint8_t *k = kept[me];
#undef OUT
#undef IN
#define OUT(v) memcpy(k, &v, sizeof v), k += sizeof v;
    STATE(OUT)
    k = kept[p];
#define IN(v) memcpy(&v, k, sizeof v), k += sizeof v;
    STATE(IN)
    me = p;
}
static void start(int p, const int32_t b[4], int32_t w) {  // its game starts, from a save
    be(p);
    static uint64_t s = 100;
    sess[p] = ++s;
    link_n[p] = 0;
    memset(&sinv, 0, sizeof sinv);
    sinv.prev_n = -1, sinv.prev_rupees = -1;
    session_world_flag_n = sinv_reload = 0, guard = false;
    op_forget();
    op_me.born_ns = 0, T += 1;  // (a new process; its save is read once it is connected)
    guard = true, op_save_chosen(), guard = false;
    memcpy(bag, b, sizeof bag), wallet = w;
}
static void leave(int p) { be(p); sess[p] = 0; link_n[p] = 0; }
static int32_t *thing(const char *n) { for (int i = 0; i < 4; i++) if (!strcmp(things[i], n)) return &bag[i]; return !strcmp(n, "Obj_DungeonClearSeal") ? &orbs : !strcmp(n, "Obj_KorokNuts") ? &seeds : NULL; }
static void prev_set(const char *n, int32_t v) {
    for (int i = 0; i < sinv.prev_n; i++) if (!strcmp(sinv.prev[i].name, n)) { sinv.prev[i].count = v; return; }
    if (sinv.prev_n >= 0) snprintf(sinv.prev[sinv.prev_n].name, 64, "%s", n), sinv.prev[sinv.prev_n++].count = v;
}
static int32_t prev_of(const char *n) { for (int i = 0; i < sinv.prev_n; i++) if (!strcmp(sinv.prev[i].name, n)) return sinv.prev[i].count; return 0; }
static void say(int kind, const char *n, int32_t d) {
    CoopSharedInv e = {.kind = (uint8_t)kind, .delta = d};
    if (n) snprintf(e.name, sizeof e.name, "%s", n);
    if (kind == COOP_SINV_ITEM || kind == COOP_SINV_RUPEE_DELTA) bl_send(COOP_EV_SHAREDINV, &e, sizeof e);
    else sim_to(-1, COOP_EV_SHAREDINV, &e, sizeof e);
}
static int frame_n[PLAYERS];
static void take(const CoopSharedInv *e, int from) {
    CHECK(coop_sharedinv_ok(e));
    if (op_event(e, from)) return;
    if (e->kind == COOP_SINV_SYNC_REQ) sinv.want_inv_snap = true;
    else sinv.in_q[sinv.in_n++] = *e;
    CHECK(sinv.in_n < 256);
}
static void tell_hearts(int price) {
    CoopSharedInv e = {.kind = COOP_SINV_PROG, .orb_delta = (int8_t)-price, .delta = hearts, .val2 = 1000};
    if (price) bl_send(COOP_EV_SHAREDINV, &e, sizeof e);
    else sim_to(-1, COOP_EV_SHAREDINV, &e, sizeof e);
}
static void frame(void) {  // (sharedinv_frame, in short; one frame is 50 ms)
    for (int i = 0; i < link_n[me]; i++) {
        struct Msg m = link_q[me][i];
        if (m.type == EV_WORLD) {
            bool has = false;
            for (int k = 0; k < session_world_flag_n; k++) has |= !strcmp(session_world_flags[k].flag, m.w.flag);
            if (!has) snprintf(session_world_flags[session_world_flag_n].flag, 80, "%s", m.w.flag), session_world_flags[session_world_flag_n++].hashid = m.w.hashid;
            continue;
        }
        if (drop_end && m.e.kind == COOP_SINV_GROUP && m.e.orb_delta == OP_ITEM) { drop_end--; continue; }
        if (m.type == COOP_EV_SEAMLESS_BAGLOG) {
            if (eat_n && m.b.what == BL_ITEM && (m.b.flags & BL_AGAIN)) { eat_n--; continue; }
            baglog_ev((const uint8_t *)&m.b, m.len, m.from);
        } else take(&m.e, m.from);
    }
    link_n[me] = 0;
    op_watch();
    bl_frame(T);
    if (op_loading() || op_waiting(T)) return;
    if (sinv_reload == 2) {
        sinv_reload = 0;
        bool keep = op_keep;
        op_keep = false;
        if (!keep && !sim_players(30)) op_new_pouch();
        else if (sinv.prev_n >= 0) {
            for (int i = 0; i < 4; i++) bag[i] = prev_of(things[i]);
            if (sinv.prev_rupees >= 0) wallet = sinv.prev_rupees;
        }
    }
    if (op_on() && (!op_told(T) || op_frame(T))) return;
    for (int i = 0; i < sinv.in_n; i++) {
        const CoopSharedInv *e = &sinv.in_q[i];
        if (e->kind == COOP_SINV_PROG) {  // (hearts are never taken away; the price of a shared one is paid by all)
            if (hearts < e->delta || e->pad[0] != SINV_REPLAYED) orbs += e->orb_delta;
            if (hearts < e->delta) hearts = e->delta;
            if (stamina && stamina < e->val2) stamina = e->val2;
            continue;
        }
        bool money = e->kind == COOP_SINV_RUPEE_DELTA || e->kind == COOP_SINV_RUPEE_FLOOR;
        int32_t *v = money ? &wallet : thing(e->name);
        if (e->kind == COOP_SINV_POUCH) {
            int32_t want[3] = {e->delta, e->val2 & 0xff, e->val2 >> 8 & 0xff};
            for (int k = 0; k < 3; k++) if (want[k] > slots[k]) bl_slot_theirs(k, want[k] - slots[k]), slots[k] = want[k];
            continue;
        }
        int32_t was = *v;
        if (e->kind == COOP_SINV_ITEM || e->kind == COOP_SINV_RUPEE_DELTA) {
            int32_t d = e->pad[0] == SINV_TWICE ? bl_given_back(e->name, e->delta, T) : e->delta;
            *v += d;
            if (d < 0 && *v < 0) bl_lacked(e->name, -*v, T);
        }
        else if (*v < e->delta) *v = e->delta;
        if (*v < 0) *v = 0;
        if (money) sinv.prev_rupees += sinv.prev_rupees < 0 ? 0 : wallet - was;  // (what we did ourselves stays to be told, INVFLUSH)
        else if (strncmp(e->name, "Obj_", 4)) prev_set(e->name, prev_of(e->name) + *v - was);
    }
    sinv.in_n = 0;
    if (hearts && !bl_hold(T) && sinv_peer_sessions(sinv.prog_peer_sess)) tell_hearts(0);
    if (!shared_inv_on()) { sinv.inv_was_on = false, sinv.prev_n = -1, sinv.prev_rupees = -1; memset(sinv.inv_peer_sess, 0, sizeof sinv.inv_peer_sess); memset(sinv.rupee_peer_sess, 0, sizeof sinv.rupee_peer_sess); return; }
    bool hold = bl_hold(T);
    if (!hold && sinv.send_sync_req) say(COOP_SINV_SYNC_REQ, NULL, 1), sinv.send_sync_req = 0;
    if (!hold && sinv.want_inv_snap) {
        sinv.want_inv_snap = false, sinv.snap_n = 4, sinv.snap_pos = 0;
        for (int i = 0; i < 4; i++) snprintf(sinv.snap[i].name, 64, "%s", things[i]), sinv.snap[i].count = bag[i];
    }
    if (!hold && sinv.snap_pos < sinv.snap_n && frame_n[me]++ % 8 == 0) {  // (slowly: the group's list is there before the end of it)
        const struct PouchCount *it = &sinv.snap[sinv.snap_pos++];
        if (it->count) say(COOP_SINV_ITEM_FLOOR, it->name, it->count);
    }
    if (sinv.prev_n < 0) {
        sinv.prev_n = 0, sinv.inv_was_on = true;
        for (int i = 0; i < 4; i++) prev_set(things[i], bag[i]);
    }
    for (int i = 0; i < 4; i++) {
        int32_t d = bag[i] - prev_of(things[i]);
        if (d) say(COOP_SINV_ITEM, things[i], d), prev_set(things[i], bag[i]);
    }
    sinv.rupees_was_on = true;
    if (sinv.prev_rupees < 0) sinv.prev_rupees = wallet;
    else if (wallet != sinv.prev_rupees) say(COOP_SINV_RUPEE_DELTA, NULL, wallet - sinv.prev_rupees), sinv.prev_rupees = wallet;
    bl_claims_out(T);
    if (!bl_hold(T) && sinv_peer_sessions(sinv.inv_peer_sess)) sinv.send_sync_req = sinv.want_inv_snap = true;  // (asked a frame later, as the game does)
    if (!bl_hold(T) && sinv_peer_sessions(sinv.rupee_peer_sess)) say(COOP_SINV_RUPEE_FLOOR, NULL, wallet);
}
static int busy = -1;  // (in a menu: it reads nothing and says nothing)
static void run(double s) {
    for (double t = 0; t < s; t += 0.05) {
        T += 50000000ull;
        for (int a = 0; a < PLAYERS; a++) for (int b = 0; b < PLAYERS; b++) if (sess[a] && sess[b] && !cut[a] && !cut[b] && (sess[0] || !a == !b)) if (sess[0]) heard[a][b] = T;
        for (int p = 0; p < PLAYERS; p++) if (sess[p] && p != busy) be(p), frame();
    }
}
static void chest(int p, const char *flag) {
    be(p);
    snprintf(session_world_flags[session_world_flag_n].flag, 80, "%s", flag), session_world_flags[session_world_flag_n++].hashid = 5;
}
static bool opened(int p, const char *flag) { be(p); for (int i = 0; i < session_world_flag_n; i++) if (!strcmp(session_world_flags[i].flag, flag)) return true; return false; }
static void all_have(int line, int32_t a, int32_t b, int32_t c, int32_t d, int32_t w) {
    for (int p = 0; p < PLAYERS; p++) {
        if (!sess[p]) continue;
        be(p);
        if (bag[0] == a && bag[1] == b && bag[2] == c && bag[3] == d && wallet == w) continue;
        printf("FAIL line %d player %d: %d %d %d %d, %d rupees\n", line, p, bag[0], bag[1], bag[2], bag[3], wallet), fails++;
    }
}
#define ALL(...) all_have(__LINE__, __VA_ARGS__)
static const int32_t save0[4] = {20, 5, 0, 0};
static void meet(int n) {  // n players, the pouch of save0 and 100 rupees; then 8 apples are eaten, an ore sold, two found
    memset(kept, 0, sizeof kept), memset(sess, 0, sizeof sess), memset(cut, 0, sizeof cut), memset(heard, 0, sizeof heard);
    for (int p = 0; p < n; p++) start(p, save0, 100);
    run(20);
    ALL(20, 5, 0, 0, 100);
    be(n - 1), bag[0] -= 8;
    be(0), bag[1] = 0, wallet += 50;
    run(1);
    be(n - 1), bag[2] += 2;
    run(1);
    ALL(12, 0, 2, 0, 150);
}
static void players(void) {
    const char *C = "MainField_TBox_Field_Stone_1";
    for (int n = 2; n <= PLAYERS; n++)
        for (int who = 0; who < n; who++) {  // whoever's game crashes, the host's too
            meet(n);
            chest((who + 1) % n, C);
            leave(who);
            run(6);
            be((who + 1) % n), bag[3] = 1;
            if (!who) for (int p = 1; p < n; p++) be(p), bag[3] = 1;  // (no host: nothing goes between them)
            run(1);
            start(who, save0, 100);
            run(20);
            ALL(12, 0, 2, 1, 150);
            CHECK(opened(who, C));
            be(who), bag[0] -= 2, wallet -= 30;  // and it plays on as anybody
            run(15);
            ALL(10, 0, 2, 1, 120);
        }
    meet(3);  // the connection alone was lost: both kept playing, nobody's finds are lost
    be(1), sess[1] = 0;
    run(1);
    be(0), bag[2] = 5;
    run(5);
    be(1), bag[3] = 4, sess[1] = 999, link_n[1] = 0;
    run(20);
    be(0); CHECK(bag[2] == 5 && bag[3] == 4);
    be(1); CHECK(bag[2] == 5 && bag[3] == 4);

    for (int k = 0; k < 3; k++) {  // somebody joined while it was away and does not know it: they do not take its old counts
        meet(2);
        leave(1), run(6);
        start(2, (const int32_t[4]){0, 0, 0, 0}, 0);
        run(20);
        start(1, save0, 500);
        busy = k ? 0 : -1;
        run(k == 2 ? 6 : 2);
        busy = -1;
        run(30);
        ALL(12, 0, 2, 0, 150);
    }
    for (int k = 0; k < 2; k++) {  // it loses the link before the group's list is there (same game, same pouch)
        meet(2);
        leave(1), run(6);
        start(1, save0, 500);
        if (k) busy = 0;
        run(k ? 1 : 0.1);
        be(0);
        for (int i = 0; i < link_n[0]; i++) if (link_q[0][i].type == COOP_EV_SHAREDINV) op_event(&link_q[0][i].e, link_q[0][i].from);
        link_n[0] = 0;
        be(1), sess[1] = 0, link_n[1] = 0;
        busy = -1;
        run(k ? 35 : 3);
        be(1), sess[1] = 4242;
        run(30);
        ALL(12, 0, 2, 0, 150);
        be(1), bag[2] += 1;  // and what it finds then counts for all, a lost link included
        run(1), be(1), sess[1] = 0;
        run(8);
        be(1), sess[1] = 4343;
        run(20);
        ALL(12, 0, 3, 0, 150);
    }

    meet(3);  // the list does not come through whole: asked again
    leave(1), run(6);
    start(1, save0, 100);
    drop_end = 1;
    run(30);
    CHECK(!drop_end);
    ALL(12, 0, 2, 0, 150);

    meet(2);  // somebody new, with more of some things: the pouches are put together as before
    start(2, (const int32_t[4]){1, 9, 0, 3}, 400);
    run(20);
    ALL(12, 9, 2, 3, 400);

    meet(2);  // the place of the one who crashed goes to somebody else at once
    leave(1), run(6);
    start(1, save0, 100);
    be(0), op_frame(T);
    leave(1);
    start(2, (const int32_t[4]){1, 9, 0, 3}, 400);
    run(20);
    be(2); CHECK(bag[1] == 9 && bag[3] == 3 && wallet == 400);

    meet(3);  // a save chosen from the menu: the group's pouch stays
    be(1), guard = true;
    run(0.5);
    be(1); CHECK(began && op_save_chosen() && chose);
    memcpy(bag, save0, sizeof bag), wallet = 100;
    run(3);
    be(0), bag[3] = 2;
    run(3);
    be(1), guard = false;
    run(3);
    ALL(12, 0, 2, 2, 150);

    // nobody there while it loads: the save counts, then the group's when it is back; the session may be the same one
    for (int same = 0; same < 2; same++) {
        meet(2);
        be(1);
        uint64_t mine = sess[1], tag = op_me.tag;
        sess[1] = 0, T += 31000000000ull;
        memcpy(bag, save0, sizeof bag), wallet = 100, sinv_reload = 2;
        frame();
        CHECK(bag[0] == 20 && op_me.tag != tag);
        sess[1] = same ? mine : 1234;
        run(20);
        ALL(12, 0, 2, 0, 150);
    }
    // a load begun with somebody there, over when they are gone: the group's pouch all the same (its chests stay open)
    meet(2);
    be(1), guard = true;
    run(0.5);
    be(1), chose = op_save_chosen();
    CHECK(chose);
    memcpy(bag, save0, sizeof bag), wallet = 100, sess[0] = 0, T += 40000000000ull;
    guard = false;
    frame();
    CHECK(bag[0] == 12 && wallet == 150);
    // played on alone after it, for long or for a few minutes, then together again: nobody's finds are lost
    for (int k = 0; k < 2; k++) {
        meet(2);
        leave(1);
        run(6);
        start(1, save0, 100);
        be(1), sess[1] = 0, bag[3] = 7, wallet = 900;
        T += k ? 7200000000000ull : 200000000000ull;
        sess[1] = 777;
        run(20);
        ALL(20, 5, 2, 7, 900);
    }

    meet(2);  // sharing off, then on again: each has played on their own, nobody is behind
    sharing = false;
    run(10);
    leave(1), start(1, (const int32_t[4]){30, 0, 0, 0}, 10);
    run(10);
    sharing = true;
    run(20);
    ALL(30, 0, 2, 0, 150);
}

// ---- 3. BAGLOG
static void lose(int p) { cut[p] = true, link_n[p] = 0; }   // the host has given its place away: what waited for it is gone
static void back(int p) { static uint64_t s = 9000; cut[p] = false, sess[p] = ++s, link_n[p] = 0; }
static void away(void) {
    for (int n = 2; n <= PLAYERS; n++)
        for (int k = 0; k < 6; k++) {
            meet(n);  // everybody has 12 0 2 0 and 150
            be(0), bag[3] = 1, run(1);
            lose(1), run(1);
            be(0), bag[3] = 0, bag[1] = 1, wallet -= 50;  // the host improves its piece (C, then B), sells and eats
            run(1);
            be(0), bag[0] -= 5;
            if (k == 1 || k == 5) be(1), bag[0] -= 3, bag[2] += 4, wallet += 800;  // the one away does things too
            if (n > 2) be(2), bag[2] -= 1;  // (told to the others by the host, not to the one away)
            run(40);
            if (k == 2) be(1), bag[0] = 0;  // nothing left in all: never below nothing, the same for all
            run(k == 3 ? 700 : 1);
            back(1);
            if (k == 4) run(0.15), lose(1), run(3), be(1), bag[2] += 1, run(3), be(0), bag[2] += 1, run(1), back(1);  // cut again in the middle
            if (k == 5) eat_n = 1;  // one that is sent again does not arrive: asked for once more
            run(30);
            CHECK(!eat_n);
            eat_n = 0;
            int c = 2 - (n > 2);
            if (k == 1 || k == 5) ALL(4, 1, c + 4, 0, 900);
            else if (k == 4) ALL(7, 1, c + 2, 0, 100);
            else if (k != 2) ALL(7, 1, c, 0, 100);
            else ALL(0, 1, c, 0, 100);
            be(1), bag[0] += 1, run(2);  // and on as anybody
            be(0); int32_t apples = bag[0]; be(1); CHECK(bag[0] == apples);
        }

    for (int k = 0; k < 40; k++) {  // back: what they do right then is told before what was missed (found, then sold)
        meet(2);
        lose(1), run(1), be(0), bag[3] = 1, run(40), back(1);
        for (int i = 0; i < k; i++) for (int p = 0; p < 2; p++) be(p), frame(), T += 50000000ull;
        be(0), bag[3] = 0, run(30);
        ALL(12, 0, 2, 0, 150);
    }

    meet(2);  // its game starts again from a save meanwhile: nothing is played back, the group's pouch counts
    lose(1), run(6);
    be(0), bag[0] -= 5, run(1);
    leave(1), cut[1] = false, start(1, save0, 100), run(30);
    ALL(7, 0, 2, 0, 150);

    meet(2);  // an older save read while away and alone: another pouch, the counts as before
    lose(1), run(40);
    be(0), bag[0] -= 5, run(1);
    be(1), op_new_pouch(), memcpy(bag, save0, sizeof bag), wallet = 100, run(1);
    back(1), run(30);
    ALL(7, 0, 2, 0, 150);

    meet(2);  // farther behind than what is kept: the counts, the same for both, and nobody waits for ever
    lose(1), run(1);
    for (int i = 0; i < BL_LOG + 9; i++) { CoopSharedDish d = {.kind = COOP_SDISH_ADD, .count = 1}; be(0), bl_send(COOP_EV_SHAREDINV_DISH, &d, sizeof d); }
    be(0), bag[0] -= 5, run(1);
    be(1), bag[3] = 2;
    run(1), back(1), run(60);
    ALL(7, 0, 2, 2, 150);

    // both bought one while apart: each has paid theirs, nobody pays for the other's
    sharing = false;
    memset(kept, 0, sizeof kept), memset(sess, 0, sizeof sess), memset(cut, 0, sizeof cut), memset(heard, 0, sizeof heard);
    for (int p = 0; p < 2; p++) start(p, save0, 100), hearts = 12, orbs = 8;
    run(15), lose(1), run(6);
    for (int p = 0; p < 2; p++) be(p), hearts += 4, orbs -= 4, tell_hearts(4);
    run(40), back(1), run(30);
    for (int p = 0; p < 2; p++) { be(p); CHECK(hearts == 16 && orbs == 4); }
    sharing = true;

    // a heart bought at a statue while somebody was away, each their own pouch: paid by them too, and only once
    for (int off = 0; off < 2; off++) {
        sw_BAGLOG = !off, sharing = false;
        memset(kept, 0, sizeof kept), memset(sess, 0, sizeof sess), memset(cut, 0, sizeof cut), memset(heard, 0, sizeof heard);
        for (int p = 0; p < 3; p++) start(p, save0, 100), hearts = 12, orbs = 4;
        run(15), lose(1), run(6);
        be(0), hearts += 4, orbs -= 4, tell_hearts(4), run(40);
        be(2); CHECK(hearts == 16 && orbs == 0);
        for (int k = 0; k < 2; k++) {
            back(1), run(30);
            be(1); CHECK(hearts == 16 && orbs == (off ? 4 : 0));
            lose(1), run(6);
        }
        sharing = true;
    }

    sw_BAGLOG = false;  // off: as before (what was eaten and the old piece come back)
    meet(2);
    lose(1), run(1), be(0), bag[0] -= 5, run(40), back(1), run(30);
    ALL(12, 0, 2, 0, 150);
    sw_BAGLOG = true;
}

// ---- 4. the same chest, or the same heart, by two
static void take_from(int p, const char *place, int k, bool once) { be(p), bag[k] += 1, bl_claim(place, things[k], 1, once, T); }
static void back_in(int n, int how) {  // whoever was away comes back: one after the other, in both orders, or together
    if (how == 1) back(1), run(30);
    for (int p = 2; p < n; p++) { back(p); if (how < 2) run(30); }
    if (how != 1) back(1);
    run(40);
}
static void twice(void) {
    const char *X = "MainField_TBox_Field_Stone_1", *Y = "MainField_TBox_Field_Stone_2", *M = "MainField_Item_Ore_C_3";
    for (int n = 2; n <= PLAYERS; n++)
        for (int how = 0; how < 3; how++)
            for (int k = 0; k < 9; k++) {
                meet(n);  // 12 0 2 0 and 150
                for (int p = 1; p < n; p++) lose(p);
                run(1);
                for (int i = 0; i < n; i++) {
                    int p = k & 1 ? n - 1 - i : i;
                    if (k < 6) take_from(p, X, 3, true);
                    if (k == 6) take_from(p, p == 1 ? Y : X, 3, true);  // two chests, the same content
                    if (k == 7) take_from(p, M, 3, false);              // a thing that grows again, taken once by each
                    if (k == 8) take_from(p, X, 3, true), wallet += 100, bl_claim(X, (const char[48]){0}, 100, true, T);  // its rupees too
                    run(k == 2 ? 90 : 0.3);
                }
                if (k == 4) be(1), bag[3] = 0, run(1);  // one sold it meanwhile
                if (k == 7) run(90), take_from(0, M, 3, false), run(1);  // it grew again there
                if (k == 5) eat_n = 2;
                if (k == 3) back(1), run(0.15), lose(1), run(3);  // cut again in the middle
                run(40), back_in(n, how), eat_n = 0;
                ALL(12, 0, 2, k == 4 ? 0 : k == 6 || k == 7 ? 2 : 1, k == 8 ? 250 : 150);
                take_from(1, "MainField_TBox_Field_Stone_9", 3, true), run(2);  // and on as anybody
                ALL(12, 0, 2, 1 + (k == 4 ? 0 : k == 6 || k == 7 ? 2 : 1), k == 8 ? 250 : 150);
            }
    for (int n = 2; n <= PLAYERS; n++)
        for (int d = 0; d < 12; d++) {  // together, at the same moment: d frames apart
            meet(n);
            take_from(d & 1, X, 3, true), run(d * 0.05), take_from(!(d & 1), X, 3, true), run(3);
            ALL(12, 0, 2, 1, 150);
            take_from(0, M, 2, false), run(d * 0.05), take_from(n - 1, M, 2, false), run(100);
            ALL(12, 0, 3, 1, 150);
            take_from(n - 1, M, 2, false), run(2);  // it grew again: another one
            ALL(12, 0, 4, 1, 150);
            take_from(0, "MainField_Item_Ore_C_4", 2, false), run(100), take_from(n - 1, "MainField_Item_Ore_C_4", 2, false), run(2);  // by the other
            ALL(12, 0, 6, 1, 150);
            take_from(0, Y, 2, true), run(100), take_from(n - 1, Y, 2, true), run(2);  // (a chest does not: it was still shut there)
            ALL(12, 0, 7, 1, 150);
        }
    for (int k = 0; k < 2; k++) {  // an older save meanwhile: that chest is shut there again, it is not taken from the others
        meet(2);
        take_from(1, X, 3, true), take_from(0, Y, 2, true), run(2), lose(1), run(40);
        be(1), op_new_pouch(), memcpy(bag, save0, sizeof bag), wallet = 100, run(1);
        back(1), run(30);
        ALL(12, 0, 3, 1, 150);
        take_from(k, k ? X : Y, 3, true), run(3);
        be(0); int32_t have = bag[3]; be(1); CHECK(bag[3] == have && have >= 1);
    }
}
static void buy(int p, bool stam) {  // at a statue, as sharedinv_frame sees and tells it
    be(p);
    orbs -= 4, say(COOP_SINV_ITEM, "Obj_DungeonClearSeal", -4), bl_spent("Obj_DungeonClearSeal", 4, T);
    int32_t h = hearts, s = stamina;
    if (stam) stamina += 200; else hearts += 4;
    CoopSharedInv e = {.kind = COOP_SINV_PROG, .delta = hearts, .val2 = stamina};
    bl_send(COOP_EV_SHAREDINV, &e, sizeof e);
    bl_upgraded(h, 0, hearts, 0, s, stamina, T);
}
static void buy_slot(int p, int k, int32_t price) {
    be(p);
    bl_slots_look(slots, T);
    seeds -= price, say(COOP_SINV_ITEM, "Obj_KorokNuts", -price), bl_spent("Obj_KorokNuts", price, T);
    slots[k]++, bl_slots_look(slots, T);
    CoopSharedInv e = {.kind = COOP_SINV_POUCH, .delta = slots[0], .val2 = slots[1] | slots[2] << 8};
    bl_send(COOP_EV_SHAREDINV, &e, sizeof e);
}
static void levels(int line, int n, int32_t h, int32_t s, int32_t o, int32_t w, int32_t sd) {
    for (int p = 0; p < n; p++) {
        be(p);
        if (hearts == h && stamina == s && orbs == o && slots[0] == w && seeds == sd) continue;
        printf("FAIL line %d player %d: hearts %d stamina %d orbs %d slots %d seeds %d\n", line, p, hearts, stamina, orbs, slots[0], seeds), fails++;
    }
}
#define LEVELS(...) levels(__LINE__, __VA_ARGS__)
static void bought(void) {
    for (int n = 2; n <= PLAYERS; n++)
        for (int how = 0; how < 4; how++)  // (3: nobody was away, all at once)
            for (int had = 4 * n; had >= 4; had -= 4)  // (4: not enough for two)
                for (int k = 0; k < 5; k++) {
                    if ((k == 1 || k == 2) && had < 8) continue;
                    meet(n);
                    for (int p = 0; p < n; p++) be(p), hearts = 12, stamina = 1000, orbs = had, seeds = 10, slots[0] = 8, slots[1] = 5, slots[2] = 4;
                    if (how < 3) { for (int p = 1; p < n; p++) lose(p); run(1); }
                    int32_t h = 16, s = 1000, o = had - 4, w = 8, sd = 10;
                    if (k < 3) for (int p = 0; p < n; p++) buy(p, false);
                    if (k == 1) { if (how < 3) run(5); buy(1, false), h = 20, o -= 4; }                       // one bought two levels
                    if (k == 2) { if (how < 3) run(5); buy(0, true), s = 1200, o -= 4; }                      // and another thing
                    if (k == 3) { for (int p = 0; p < n; p++) buy(p, true); h = 12, s = 1200; }
                    if (k == 4) { for (int p = 0; p < n; p++) buy_slot(p, 0, 3); h = 12, o = had, w = 9, sd = 7; }
                    if (how == 3 && k == 1) continue;  // (the partners' level would be there by then)
                    run(how < 3 ? 40 : 5);
                    if (how < 3) back_in(n, how);
                    LEVELS(n, h, s, o, w, sd);
                }
    // told first, bought after: the next level, and its price
    meet(2);
    for (int p = 0; p < 2; p++) be(p), hearts = 12, stamina = 1000, orbs = 8, seeds = 0, slots[0] = 8;
    buy(0, false), run(2), buy(1, false), run(2);
    LEVELS(2, 20, 1000, 0, 8, 0);
}

int main(void) {
    rules();
    players();
    away();
    twice();
    bought();
    puts(fails ? "onepouch FAILED" : "onepouch ok");
    return fails != 0;
}
