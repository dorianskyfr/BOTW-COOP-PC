// Part of runtime/coop.c (included by gate.inc before reloadsync_apply, same translation unit).
// (BOTW Seamless Coop, RELOADGHOST) After a Game Over, the items taken since the save get their "taken" flag back and
// their actor is removed. Removed in the same frame as the flag, the game makes a new one at once that still reads the
// flag as off: it can be seen but not picked (Plateau, 2026-12-25: the six chili peppers of the camp at -965 1955 in the
// host's game). So the removal waits until the flag reads on. SAVAGEWIND_COOP_RELOADGHOST=0: removed at once, as before.
#define RELOAD_RM_NS 300000000ull
static struct { uint32_t hashid, area; uint64_t at_ns; } reload_rm[64];
static bool reload_rm_put(uint32_t hashid, uint32_t area, uint64_t now) {
    static int on = -1;
    if (!env_on("SAVAGEWIND_COOP_RELOADGHOST", &on)) return false;
    for (int i = 0; i < 64; i++)
        if (!reload_rm[i].at_ns) {
            reload_rm[i].hashid = hashid, reload_rm[i].area = area, reload_rm[i].at_ns = now + RELOAD_RM_NS;
            return true;
        }
    return false;
}
static void reload_rm_frame(Cpu *c, uint64_t now) {
    int due = 0, gone = 0;
    for (int i = 0; i < 64; i++) {
        if (!reload_rm[i].at_ns || now < reload_rm[i].at_ns) continue;
        if (!local_in_world()) return;
        char area[96];
        uint32_t here = local_area(area, sizeof area);
        struct HashHit hit = {reload_rm[i].hashid, 0};
        reload_rm[i].at_ns = 0, due++;
        if (reload_rm[i].area && reload_rm[i].area != here) continue;
        walk_actors(c, share_actor_name, find_hashid, &hit);
        if (hit.a && despawn_now(c, hit.a, ACTOR_DELETE_REASON)) gone++;
    }
    if (due) LOG("[seamless] reload: %d items taken before the Game Over: %d actors removed, their flag on\n", due, gone);
}
