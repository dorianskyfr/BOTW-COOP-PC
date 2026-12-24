// Seamless WALLSYNC: a wall broken in a shrine stays broken for a player who comes (back) in.
//
// Found by the natural run of 2026-12-24 (Ja Baij): a break is told once, when it happens. The host died, came back next
// to the guest and stood before the whole wall the guest saw broken; the same goes for a player who enters the shrine
// after the other broke something. So while a player is in there their game tells every WALLS_SEND_NS which walls are
// broken in it, and one that is whole here goes, silently. A load forgets our own list (our walls are whole again) and
// the other player's brings it back; when nobody is left inside, the shrine starts anew as in the game.
// The overworld has its own (gone.inc). SAVAGEWIND_COOP_WALLSYNC=0: off.
#include "../coop_walls.h"
#define COOP_EV_SEAMLESS_WALLS 207
#define WALLS_SEND_NS 2000000000ull
#define WALLS_WAIT_NS 1000000000ull  // a vanish counts after this much more time in the same world (not a load)

static struct Wall {
    uint64_t actor, unit, first_ns, gone_ns;
    uint32_t unit_id, hash;
} wall[WALLS_MAX];
static int wall_n;
static WallSet walls_here, walls_want;
static uint32_t walls_area;

static bool walls_on(void) {
    static int on = -1;
    if (on < 0) on = !(getenv("SAVAGEWIND_COOP_WALLSYNC") && !strcmp(getenv("SAVAGEWIND_COOP_WALLSYNC"), "0"));
    return on;
}
static bool wall_name(const char *n) { return !strncmp(n, "BlockCrack", 10); }
static bool wall_alive(const struct Wall *b) {
    return in_guest(b->actor) && in_guest(b->unit) && LD32(b->unit + UNIT_ID) == b->unit_id &&
           LD64(b->unit + UNIT_ACTOR) == b->actor && LD8(b->actor + PROC_STATE) != 3;
}
static void wall_found(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)name;
    struct Wall b = {.actor = a, .unit = LD64(a + PROC_UNIT), .unit_id = LD32(a + PROC_ID), .hash = actor_hash(c, a),
                     .first_ns = *(const uint64_t *)ctx};
    // (a broken one stays in the game's list for a while: known already)
    if (!b.hash || !wall_alive(&b) || walls_has(&walls_here, b.hash)) return;
    for (int i = 0; i < wall_n; i++)
        if (wall[i].hash == b.hash) return;
    if (wall_n < WALLS_MAX) wall[wall_n++] = b;
}
static void walls_ev(const uint8_t *data, int len) {
    WallWire w;
    if (!walls_on() || len != (int)sizeof w) return;
    memcpy(&w, data, sizeof w);
    if (!walls_wire_ok(&w, len, walls_area)) return;  // (another place, or we are not in the world yet: told again soon)
    for (int i = 0; i < w.n; i++) walls_add(&walls_want, w.hash[i]);
}
static void walls_frame(Cpu *c, uint64_t now) {
    static uint64_t scan_ns, send_ns;
    if (!walls_on()) return;
    char an[96];
    uint32_t area = local_area(an, sizeof an);
    if (!local_in_world() || reload_guard() || area != walls_area || strncmp(an, "CDungeon", 8)) {
        wall_n = 0, scan_ns = 0;
        memset(&walls_here, 0, sizeof walls_here), memset(&walls_want, 0, sizeof walls_want);
        walls_area = local_in_world() && !reload_guard() && !strncmp(an, "CDungeon", 8) ? area : 0;
        return;
    }
    if (now >= scan_ns) {
        walk_actors(c, wall_name, wall_found, &now);
        scan_ns = now + 1000000000ull;
    }
    for (int i = 0; i < wall_n; i++) {
        struct Wall *b = &wall[i];
        if (!wall_alive(b)) {
            if (!b->gone_ns) b->gone_ns = now;
            if (now - b->gone_ns < WALLS_WAIT_NS) continue;
            if (walls_add(&walls_here, b->hash)) LOG("[coop] walls: %u is broken here (%d in this shrine)\n", b->hash, walls_here.n);
            wall[i--] = wall[--wall_n];
        } else if (now - b->first_ns > WALLS_WAIT_NS && walls_has(&walls_want, b->hash)) {
            LOG("[coop] walls: %u was broken before we came: gone here too\n", b->hash);
            uint32_t h = b->hash;
            uint64_t a = b->actor;
            b->first_ns = now;  // (still there in a moment: tried again)
            if (!brk_apply(c, h, NULL, true)) despawn_now(c, a, ACTOR_DELETE_REASON);
        }
    }
    if (now >= send_ns) {
        send_ns = now + WALLS_SEND_NS;
        WallWire w;
        if (walls_pack(&walls_here, area, &w)) coop_net_send_event(COOP_EV_SEAMLESS_WALLS, &w, sizeof w);
    }
}
