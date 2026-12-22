// Part of runtime/coop.c (included after seamless_ending.inc, same translation unit).
// (BOTW Seamless Coop, Sprint 8, ZELDACALL) When Zelda speaks to one player, every player hears her, wherever they are.
//
// The game's own calls ("Link... Link..."; spoken by the actor NPC_CaptionVoice, event files read in the user's game):
//   Demo051_0   the first Divine Beast seen up close. Called by each beast's approach scene (Demo344_0, 346_9, 347_4,
//               348_1), sometimes as a sub flow, so the shared cutscenes (story.inc) do not always see it, and never
//               beyond 50 m. Flag IsPlayed_Demo051_0.
//   Demo050_0   all four beasts freed, called by the last ClearRemains. Its part Demo050_Common is the voice alone.
//   Demo318_0   (the first tower) stays each player's own: gate.inc OWNPLAYED. Demo011_0 (the blood moon) is
//               weather.inc's. The memories, the castle and the end: memories.inc, castle.inc, seamless_ending.inc.
// The player who heard one sends its id only (never any sound or text). The others start the game's own event where
// they stand, so the voice and the subtitles are in their own language; Link is never moved. A busy player (menu,
// scene, talk, scripted fight, climbing, swimming, gliding, enemies close) hears it later. SAVAGEWIND_COOP_ZELDACALL=0: off.
#include "../coop_zelda.h"
#define COOP_EV_SEAMLESS_ZELDA 205
static ZcState zcs;
static volatile int zc_dev = -1;  // (dev, `coop zeldacall <id>`: as if a partner had announced it)
static bool zeldacall_on(void) {
    static int on = -1;
    return env_on("SAVAGEWIND_COOP_ZELDACALL", &on);
}
static bool zeldacall_flow(const char *flow) {
    return zeldacall_on() && (!strncmp(flow, "Demo051_", 8) || !strncmp(flow, "Demo050_", 8));
}
static bool zc_all_beasts(void) {
    return gdt_get_bool("Clear_RemainsWater") == 1 && gdt_get_bool("Clear_RemainsWind") == 1 &&
           gdt_get_bool("Clear_RemainsFire") == 1 && gdt_get_bool("Clear_RemainsElectric") == 1;
}
static bool zc_own_scene(int id, const char *flow, const char *entry) {
    static const char *const approach[] = {"Demo051_", "Demo344_", "Demo346_", "Demo347_", "Demo348_"};
    if (id == ZC_FOUR_BEASTS)
        return !strncmp(flow, "Demo050_", 8) || !strncmp(flow, "ClearRemains", 12) || !strncmp(entry, "ClearRemains", 12);
    for (size_t i = 0; i < sizeof approach / sizeof *approach; i++)
        if (!strncmp(flow, approach[i], strlen(approach[i]))) return true;
    return false;
}
static void zelda_ev(const uint8_t *data, int len, int origin) {
    if (zeldacall_on() && zc_receive(&zcs, data, len, origin, plat_now_ns()))
        LOG("[coop] zelda call %d: player %d heard it, ours starts when we are free\n", data[1], origin);
}
// Nothing else has our player's attention and Link stands somewhere the scene can play.
static const char *zc_busy(uint64_t ev) {
    if (local_paused()) return "menu";
    if (in_guest(ev) || framepace_in_event()) return "scene or talk";
    if (framepace_loading_ui()) return "loading";
    if (shared_boss_fighting() || invite_in_fight_for(0)) return "scripted fight";
    if (!revive_ground_anim(local_anim_now)) return "not on the ground";
    const float *me = (const float *)(uintptr_t)(player_info_ptr() + 0x88);
    for (int i = 0; i < enemy_count; i++) {
        if (!enemies[i].actor || enemies[i].spawned || !enemy_alive(&enemies[i])) continue;
        const float *m = (const float *)(uintptr_t)(enemies[i].actor + ACTOR_MTX);
        if (dist3(me, (float[3]){m[3], m[7], m[11]}) < 20.0f) return "enemies close";
    }
    return NULL;
}
static void zelda_frame(Cpu *c) {
    if (!zeldacall_on() || !local_in_world()) return;
    uint64_t now = plat_now_ns();
    uint64_t mgr = g_site.event_mgr ? LD64(g_site.event_mgr) : 0, ev = in_guest(mgr) ? LD64(mgr + 0x1d2b8) : 0;
    char flow[48] = "", entry[48] = "", cf[48] = "", ce[48] = "";
    if (in_guest(ev)) {
        text_at(LD64(ev + 0x68), flow, sizeof flow), text_at(LD64(ev + 0xc0), entry, sizeof entry);
        calldemo_current(ev, cf, ce);
    }
    int played = gdt_get_bool("IsPlayed_Demo051_0");
    bool flag[ZC_COUNT] = {played == 1, zc_all_beasts()};
    if (played < 0) return;  // (the game's flags are not there yet)
    for (int id = 0; id < ZC_COUNT; id++) {
        bool own = zc_own_scene(id, flow, entry) || zc_own_scene(id, cf, ce);
        if (zc_watch(&zcs, id, flag[id], own, now))
            LOG("[coop] zelda call %d: heard here in our own scene (%s / %s)\n", id, flow, entry);
        if (coop_net_on() && zc_send_due(&zcs, id, now)) {
            ZcWire w = {ZC_VER, (uint8_t)id, {0}};
            bool sent = coop_net_send_event(COOP_EV_SEAMLESS_ZELDA, &w, sizeof w);
            LOG("[coop] zelda call %d: %s\n", id, sent ? "told the other players" : "queue full");
        }
    }
    int dev = zc_dev;
    if (dev >= 0) {
        zc_dev = -1;
        zcs.call[dev].heard = false, zcs.call[dev].pending = true, zcs.call[dev].origin = -1, zcs.call[dev].at_ns = now;
        LOG("[coop] zelda call %d: (dev) queued here\n", dev);
    }
    bool any = false;
    for (int id = 0; id < ZC_COUNT; id++) any |= zcs.call[id].pending;
    if (!any) return;
    const char *busy = zc_busy(ev);
    static const char *busy_was;
    if (busy && busy != busy_was) LOG("[coop] zelda call: waiting (%s)\n", busy);
    busy_was = busy;
    int id = zc_next(&zcs, !busy, 1u << ZC_FIRST_BEAST | (flag[ZC_FOUR_BEASTS] ? 1u << ZC_FOUR_BEASTS : 0), now);
    if (id < 0) return;
    static const char *const play[ZC_COUNT][2] = {{"Demo051_0", "Demo051_0"}, {"Demo050_0", "Demo050_Common"}};
    bool ok = event_start(c, LD64(player_info_ptr() + 0x60), play[id][0], play[id][1]);
    zcs.free_since_ns = 0;  // (a refusal is tried again in ZC_FREE_NS)
    LOG("[coop] zelda call %d: %s / %s %s (announced by player %d, %.1f s ago)\n", id, play[id][0], play[id][1],
        ok ? "started here" : "refused, again soon", zcs.call[id].origin, (now - zcs.call[id].at_ns) / 1e9);
    if (ok) zc_heard(&zcs, id);
}
// (MOONBACK, weather.inc) the last blood moon lived, with this save's journal
static bool moon_note_ready(void) { return splay.dir[0] && splay.id[0]; }
static void moon_note_path(char *p, size_t cap) { snprintf(p, cap, "%s/moon.txt", splay.dir); }
static bool moon_note_read(uint64_t *session, uint16_t *serial) {
    char p[640];
    moon_note_path(p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    unsigned long long s = 0;
    unsigned n = 0;
    bool ok = fscanf(f, "%llx %u", &s, &n) == 2 && n <= 0xffff;
    fclose(f);
    if (ok) *session = s, *serial = (uint16_t)n;
    return ok;
}
static void moon_note_write(uint64_t session, uint16_t serial) {
    if (!moon_note_ready()) return;
    char p[640];
    moon_note_path(p, sizeof p);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "%llx %u\n", (unsigned long long)session, serial);
    fclose(f);
}
RT_ON_RESET(coop_zelda_reset) { memset(&zcs, 0, sizeof zcs); }
