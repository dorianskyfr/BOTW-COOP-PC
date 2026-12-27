// Seamless (MAPNAME): see ../coop_mapname.h. Before: the death of an enemy the game had made stronger was looked for under a
// flag that does not exist, so it was told to nobody: alive for a partner far away, and for the one who loads a save.
// SAVAGEWIND_COOP_MAPNAME=0: off.
static bool mo_info(uint64_t mo, char *name, size_t cap, uint32_t *hash);  // (gone.inc)
static bool mapname_on(void) {
    static int on = -1;
    return sw_on_c(MAPNAME, &on);
}
// The name the map gives this actor, in `out`: its own, unless the game made it stronger.
static void map_name_of(uint64_t actor, const char *shown, uint32_t hash, char *out, size_t cap) {
    snprintf(out, cap, "%s", shown);
    if (!mapname_on() || !hash || strncmp(shown, "Enemy_", 6) || !in_guest(actor)) return;
    uint64_t mo = LD64(actor + ACTOR_MAPOBJ);
    char placed[64];
    uint32_t h = 0;
    if (in_guest(mo) && mo_info(mo, placed, sizeof placed, &h) && map_name_differs(shown, hash, placed, h))
        snprintf(out, cap, "%s", placed);
}
