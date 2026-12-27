// Seamless ORBSYNC: one assault on Vah Ruta, not one each.
//
// Two games, 2026-12-27: each player rides their own Sidon before the same Ruta, sees the other there, and each one's
// shock arrows only count at home. An orb goes out when a shock reaches it (not when its life ends: the arrow leaves it
// 36 of 80): the orb's own AI (0x7000a1cc54) asks "was that a shock arrow?" (0x7000a1cdc0), turns its flag
// Water_Relic_BreakWeakPoint<n> on and sends Ruta a message (0x8000069). Sidon reads the four flags, but Ruta counts the
// messages (0x7000a17528; from the flags only when the battle begins): with the flags alone all four were out and Ruta
// went on throwing ice for ever (seen the same day). So while the battle runs a game tells which of its flags are on, when
// it changes and every ORBS_SEND_NS, and an orb still lit here answers "yes, a shock" to its own question: it goes out by
// the game's own way, look, flag and message, and the game ends the assault itself after the fourth.
// The game clears the flags when the assault is left: who starts it again meets the orbs as the others left them.
// Who has fallen, or comes late, speaks to Sidon alone: the invitation of seamless_talk.inc would wait for the players who
// are fighting (orbs_partner_fights).
// SAVAGEWIND_COOP_ORBSYNC=0: off. Test: tests/test_seamless_orbs.c.
#include "../coop_detour.h"
#include "../coop_orbs.h"
#define COOP_EV_SEAMLESS_ORBS 209
#define ORBS_SEND_NS 1000000000ull

static const char *const orb_flag[ORBS_N] = {"Water_Relic_BreakWeakPoint1", "Water_Relic_BreakWeakPoint2",
                                             "Water_Relic_BreakWeakPoint3", "Water_Relic_BreakWeakPoint4"};

static bool orbs_on_sw(void) {
    static int on = -1;
    return sw_on_c(ORBSYNC, &on);
}
static bool orbs_on(void) { return orbs_on_sw() && coop_net_on() && coop_net_shared_story() != 0; }
static uint64_t orbs_fight_ns[8];  // when each player last said they are in the assault
static _Atomic uint8_t orbs_owed;  // out in a partner's game, still lit here
static int orbs_owed_from;
static uint64_t orbs_since;        // our own assault runs since then (0: it does not)
static GuestFn orbs_shock_orig;    // (NULL: not possible with this game code, the orbs stay each one's own)
static uint64_t orbs_mem;  // guest scratch of orb_of (the orbs' AI may run on several threads)
static pthread_mutex_t orbs_lock = PTHREAD_MUTEX_INITIALIZER;
#define A_ORB_IS_SHOCK 0x7000a1cdc0ull  // the orb's AI node -> 1: what hit it is a shock arrow (asked every frame while lit)

// Which orb an actor is (-1: none): by its place on the map.
static int orb_of(Cpu *c, uint64_t a) {
    uint64_t mo = in_guest(a) ? LD64(a + ACTOR_MAPOBJ) : 0;
    if (!in_guest(mo)) return -1;
    Cpu saved = *c;
    pthread_mutex_lock(&orbs_lock);
    boot_mem(&orbs_mem, 0x40);
    uint64_t key = orbs_mem + 0x10;
    ST64(key, A_SAFESTRING_VT); ST64(key + 8, A_STR_HASHID);
    ST32(orbs_mem, 0);
    c->x[0] = mo + 0x28; c->x[1] = orbs_mem; c->x[2] = key;
    guest_call(c, A_BYML_GET_U32);
    uint32_t hash = (c->x[0] & 1) ? LD32(orbs_mem) : 0;
    pthread_mutex_unlock(&orbs_lock);
    *c = saved;
    return orbs_index(hash);
}
static void orbs_shock_hook(Cpu *c) {
    uint64_t ai = c->x[0];
    orbs_shock_orig(c);
    uint8_t owed = orbs_owed;
    if ((c->x[0] & 1) || !owed || !orbs_on()) return;
    int i = orb_of(c, LD64(ai + 8));
    if (i >= 0 && (owed >> i & 1)) c->x[0] = 1;
}
static void orbs_hooks_init(void) {
    if (!orbs_on_sw() || orbs_shock_orig) return;
    orbs_shock_orig = (GuestFn)coop_detour((void *)dispatch_lookup(A_ORB_IS_SHOCK), (void *)orbs_shock_hook);
    LOG("[coop] orbs: hook %s\n", orbs_shock_orig ? "on" : "not possible with this game code: off");
}

static bool orbs_partner_fights(void) { return orbs_on() && orbs_fighting(orbs_fight_ns, plat_now_ns()); }
static void orbs_ev(const uint8_t *data, int len, int origin) {
    OrbsWire w;
    if (!orbs_on() || len != (int)sizeof w || origin < 0) return;
    memcpy(&w, data, sizeof w);
    if (!orbs_wire_ok(&w, len)) return;
    orbs_fight_ns[origin & 7] = w.battle ? plat_now_ns() : 0;
    if (orbs_shock_orig && orbs_hears(&w, orbs_since, plat_now_ns()) && gdt_get_bool("Water_Relic_BattleTime") == 1) {
        uint8_t mine = 0;
        for (int i = 0; i < ORBS_N; i++) mine |= (uint8_t)((gdt_get_bool(orb_flag[i]) == 1) << i);
        if (orbs_missing(w.broken, mine)) orbs_owed |= orbs_missing(w.broken, mine), orbs_owed_from = origin;
    }
}
static void orbs_frame(uint64_t now) {
    static uint64_t look_ns, send_ns, won_ns;
    static OrbsWire told;
    if (now < look_ns) return;
    look_ns = now + 100000000ull;
    bool battle = orbs_on() && gdt_get_bool("Water_Relic_BattleTime") == 1;
    if (!battle) {
        orbs_owed = 0, orbs_since = 0;
        if (told.battle) told.battle = 0, won_ns = told.broken == ORBS_ALL ? now + ORBS_WON_NS : 0;
        if (now < won_ns && now >= send_ns) {
            coop_net_send_event(COOP_EV_SEAMLESS_ORBS, &told, sizeof told);
            send_ns = now + ORBS_SEND_NS;
        }
        return;
    }
    if (!orbs_since) orbs_since = now;
    int flag[ORBS_N];
    OrbsWire w;
    for (int i = 0; i < ORBS_N; i++) {
        flag[i] = gdt_get_bool(orb_flag[i]);
        if (!orbs_done(orbs_owed, i, flag[i])) continue;
        LOG("[coop] orbs: player %d put out Ruta's orb %d: here too\n", orbs_owed_from, i + 1);
        orbs_owed &= (uint8_t)~(1u << i);
    }
    if (!orbs_pack(flag, &w)) return;
    bool changed = memcmp(&w, &told, sizeof w) != 0;
    if (!changed && now < send_ns) return;
    if (changed) LOG("[coop] orbs: Ruta's orbs out here: %d %d %d %d\n", flag[0], flag[1], flag[2], flag[3]);
    if (coop_net_send_event(COOP_EV_SEAMLESS_ORBS, &w, sizeof w)) told = w;
    send_ns = now + ORBS_SEND_NS;
}
