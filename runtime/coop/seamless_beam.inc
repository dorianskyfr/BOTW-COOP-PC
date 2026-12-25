// Part of runtime/coop.c (included by beams.inc, same translation unit). (BOTW Seamless Coop, BEAMSTUCK)
// Found by the natural run of 2026-12-25 (Plateau, the Cryonis shrine): the other game's small Guardian shot a player
// 1.2 m away. Our copy of that shot was made inside our copy of the Guardian, never flew and hung there for good. A small
// Guardian's shot now starts just outside its small body (the 4.5 m sphere was the big one's), a shot at a player who
// touches it is not shown (it lands at once), and any copy that does not fly is removed.
// SAVAGEWIND_COOP_BEAMSTUCK=0: off.
#define BEAM_MINI_R 1.2f
#define BEAM_MINI_MID 0.6f  // (its middle over its feet)
static bool beamstuck_on(void) {
    static int c = -1;
    return env_on("SAVAGEWIND_COOP_BEAMSTUCK", &c);
}
static struct { uint32_t id; float at[3]; uint64_t next_ns; } bstuck[8];
static void beam_stuck_add(uint64_t a) {
    static unsigned w;
    unsigned i = w++ % 8;
    bstuck[i].id = LD32(a + PROC_ID), bstuck[i].next_ns = plat_now_ns() + 700000000ull;
    beam_mpos(a, bstuck[i].at);
}
struct BeamStuck { uint32_t id; uint64_t actor; };
static void beam_stuck_seen(uint64_t a, uint64_t u, const char *nm, void *ctx) {
    (void)u, (void)nm;
    struct BeamStuck *s = ctx;
    if (LD32(a + PROC_ID) == s->id) s->actor = a;
}
static void beam_stuck_frame(Cpu *c, uint64_t now) {
    if (!beamstuck_on()) return;
    for (int i = 0; i < 8; i++) {
        if (!bstuck[i].id || now < bstuck[i].next_ns) continue;
        struct BeamStuck s = {bstuck[i].id, 0};
        beam_ring(beam_stuck_seen, &s);
        float p[3];
        if (s.actor) beam_mpos(s.actor, p);
        if (s.actor && dist3(p, bstuck[i].at) >= 0.5f) {  // (it flies: looked at again)
            memcpy(bstuck[i].at, p, sizeof p);
            bstuck[i].next_ns = now + 700000000ull;
            continue;
        }
        bstuck[i].id = 0;
        if (!s.actor) continue;  // (it hit something: the usual end)
        bool ok = despawn_now(c, s.actor, ACTOR_DELETE_REASON);
        LOG("[seamless] beam: a copied shot hung at %.1f %.1f %.1f: %s\n", p[0], p[1], p[2], ok ? "removed" : "NOT removed");
    }
}
