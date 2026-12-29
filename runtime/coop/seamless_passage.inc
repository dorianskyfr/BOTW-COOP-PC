// Part of runtime/coop.c. BOTW Seamless Coop (PASSAGES): the ways opened and the malice eyes destroyed, for every player.
//
// Before: a wall broken, ice melted or an eye destroyed was told once to whoever was in the session. A player who was away
// found the wall whole when they came back; an eye (Savage Wind issue #208) was told to nobody, and its malice stayed.
// Now our game watches the flag the game itself sets for them (gone.inc: "<map>_<actor name>_<HashId>"):
// - a wall, ice, a rock or a blue lantern: its flag goes in the adventure's journal, which takes it to everyone, also to who
//   is away. There the thing, when loaded, goes the game's own way first and its flag follows (set before, the near copy is
//   never made and the far one stays without a body: gone.inc, 2026-12-03);
// - an eye: told with event 215 and destroyed there by its life (its malice goes with it, as the map links them), or its flag
//   alone when it is not loaded. It comes back with the blood moon, as in the game, so it is not in the journal.
// SAVAGEWIND_COOP_PASSAGES=0: off (as before).
#define COOP_EV_SEAMLESS_PASSAGE 215
#define PASS_ACTS 192
#define PASS_WANTS 512
#define PASS_SCAN_NS 1000000000ull
#define PASS_FORGET_NS 10000000000ull
static struct PassAct {
    uint64_t actor, unit, seen_ns, first_ns;
    uint32_t unit_id, hash, crc, at;
    int kind;
    bool off, theirs, told, lit;  // off: seen not done yet; theirs: done here for a partner; told: recorded or sent
    char flag[PASS_FLAG_LEN];
    float pos[3];
} pass_act[PASS_ACTS];
static struct PassWant {
    uint32_t hash;
    int kind;
    bool set;  // its flag is on: only a copy still standing is to go
    uint8_t tries;
    uint64_t at_ns, hit_ns;
    char flag[PASS_FLAG_LEN];
} pass_wants[PASS_WANTS];
static int pass_act_n, pass_want_n;
static PassEyes pass_eyes;
static uint32_t pass_area;
static bool passages_on(void) {
    static int on = -1;
    return sw_on_c(PASSAGES, &on) && !ownstory_on();
}
static bool pass_alive(const struct PassAct *a) {
    return in_guest(a->actor) && in_guest(a->unit) && LD32(a->unit + UNIT_ID) == a->unit_id &&
           LD64(a->unit + UNIT_ACTOR) == a->actor && LD8(a->actor + PROC_STATE) != 3;
}
static void passages_forget(void) { pass_act_n = pass_want_n = 0, pass_eyes.n = 0; }  // (another playthrough)
static bool pass_actor_name(const char *n) { return pass_name(n) != PASS_NONE; }
struct PassFind { uint64_t now; const char *map; };
static void pass_found(Cpu *c, uint64_t a, const char *name, void *ctx) {
    struct PassFind *f = ctx;
    uint32_t uid = LD32(a + PROC_ID);
    for (int i = 0; i < pass_act_n; i++)
        if (pass_act[i].actor == a && pass_act[i].unit_id == uid) { pass_act[i].seen_ns = f->now; return; }
    if (pass_act_n == PASS_ACTS) return;
    struct PassAct *p = &pass_act[pass_act_n];
    memset(p, 0, sizeof *p);
    p->actor = a, p->unit = LD64(a + PROC_UNIT), p->unit_id = uid, p->hash = actor_hash(c, a), p->seen_ns = p->first_ns = f->now;
    p->kind = pass_name(name);
    if (!pass_flag_make(p->flag, sizeof p->flag, f->map, name, p->hash) || !pass_alive(p)) return;
    p->crc = crc_of(p->flag);
    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
    p->pos[0] = m[3], p->pos[1] = m[7], p->pos[2] = m[11];
    pass_act_n++;
}
static struct PassAct *pass_loaded(uint32_t hash, const char *flag) {
    for (int i = 0; i < pass_act_n; i++)
        if (pass_act[i].hash == hash && !strcmp(pass_act[i].flag, flag) && pass_alive(&pass_act[i])) return &pass_act[i];
    return NULL;
}
// To be done here for a partner (or again after a load). false: no room.
static bool passage_want(const char *flag) {
    uint32_t hash = 0;
    int kind = pass_flag(flag, &hash, NULL);
    if (!kind) return true;
    for (int i = 0; i < pass_want_n; i++)
        if (!strcmp(pass_wants[i].flag, flag)) { pass_wants[i].set = false, pass_wants[i].tries = 0; return true; }
    int k = pass_want_n;
    if (k == PASS_WANTS) {  // (one whose flag is on already goes)
        for (k = 0; k < pass_want_n && !pass_wants[k].set; k++) {}
        if (k == pass_want_n) return false;
    } else {
        pass_want_n++;
    }
    pass_wants[k] = (struct PassWant){.hash = hash, .kind = kind, .at_ns = plat_now_ns()};
    snprintf(pass_wants[k].flag, sizeof pass_wants[k].flag, "%s", flag);
    return true;
}
static void pass_ev(const uint8_t *data, int len, int origin) {
    PassWire w;
    if (!passages_on() || len != (int)sizeof w) return;
    memcpy(&w, data, sizeof w);
    if (!pass_wire_ok(&w, sizeof w)) { LOG("[seamless] passage: a bad event from player %d dropped\n", origin); return; }
    if (!pass_eye_add(&pass_eyes, w.flag)) return;
    LOG("[seamless] passage: %s destroyed by player %d\n", w.flag, origin);
    passage_want(w.flag);
}
static void pass_send(const char *flag) {
    PassWire w = {{0}};
    snprintf(w.flag, sizeof w.flag, "%s", flag);
    coop_net_send_event(COOP_EV_SEAMLESS_PASSAGE, &w, sizeof w);
}
// Ours: what turned on here goes to the others.
static void pass_watch(Cpu *c, uint64_t now) {
    for (int i = 0; i < pass_act_n; i++) {
        struct PassAct *p = &pass_act[i];
        // (seen 2026-12-29: the flag alone, set for a partner's lantern, did not light it when it was made: lit once, 3 s after)
        if (p->kind == PASS_LAMP && !p->lit && now - p->first_ns > 3000000000ull && pass_alive(p)) {
            p->lit = true;
            if (gdt_get_bool_at(&p->at, p->crc, p->flag) == 1 && !fire_burning(fire_chem(c, p->actor)))
                fire_want(p->hash, pass_area, p->pos, true, true);
        }
        if (p->told) continue;
        int v = gdt_get_bool_at(&p->at, p->crc, p->flag);
        if (v < 0) { p->told = true; continue; }  // (no such flag: a thing the game does not remember)
        if (!v) { p->off = true; continue; }
        if (p->kind == PASS_EYE) {
            p->told = true;
            if (!p->off || p->theirs || !pass_eye_add(&pass_eyes, p->flag)) continue;
            LOG("[seamless] passage: %s destroyed here: told\n", p->flag);
            pass_send(p->flag);
            continue;
        }
        if (!seamless_passage_flag(p->flag) || sj_catchup_midway()) continue;
        p->told = true;
        if (sj_find(&sj, p->flag, sj_crc) < 0 && sj_record(SJ_KIND_FLAG, p->flag, NULL, 0, coop_net_my_id()) >= 0)
            LOG("[seamless] journal: %s (%s here)\n", p->flag, p->kind == PASS_LAMP ? "lit" : "open");
    }
}
// Theirs: done here. true: nothing more to do.
static bool pass_do(Cpu *c, struct PassWant *w, const char *map, const float me[3], uint64_t now) {
    const char *wm = NULL;
    pass_flag(w->flag, NULL, &wm);
    struct PassAct *a = map && !strcmp(map, wm) ? pass_loaded(w->hash, w->flag) : NULL;
    int v = gdt_get_bool(w->flag);
    if (v < 0) return true;
    // (seen 2026-12-29, the maze of the far north: with its flag on, a destroyed eye is made again at the next load without its
    // malice, asleep, as in the game alone: nothing to do)
    if (v && w->kind == PASS_EYE) return true;
    if (a) a->theirs = true;
    if (a && w->kind == PASS_LAMP) fire_want(w->hash, pass_area, a->pos, true, true);
    if (a && w->kind != PASS_LAMP) {
        if (now < w->hit_ns) return false;
        float d = dist3(a->pos, me);
        uint64_t la = w->kind == PASS_EYE ? brk_life_addr(c, a->actor) : 0;
        if (la && w->tries < 4) {  // (its life: the malice it holds goes with it. Far away the game may not run it: again)
            if ((int32_t)LD32(la) <= 0) ST32(la, 1);
            w->hit_ns = now + 1500000000ull;
            if (d > 80.0f) return false;
            w->tries++;
            ST32(la, 0);
            brk_burst(c, a->actor, w->flag, 1);
            LOG("[seamless] passage: %s: destroyed here too, %.0f m from us (try %u)\n", w->flag, d, w->tries);
            return false;
        }
        if (w->kind == PASS_KEEP && brk_killing(w->hash)) return false;  // (its break is on: with its effect)
        bool wait = false;
        fb_quiet(w->hash);
        if (!brk_despawn(c, a->actor, !strcmp(map, "MainField"), &wait)) {
            w->hit_ns = now + 1000000000ull;
            return false;
        }
        LOG("[seamless] passage: %s: gone here too, %.0f m from us\n", w->flag, d);
    }
    if (!v) {
        bool ok = gdt_set_bool(c, w->flag, true);
        LOG("[seamless] passage: %s: its flag %s here\n", w->flag, ok ? "on" : "could NOT be set");
        if (!ok) return ++w->tries > 20;
        if (w->kind != PASS_EYE) sj_mark_applied(w->flag);
    }
    w->set = true;
    return w->kind == PASS_LAMP;
}
static void passage_frame(Cpu *c, uint64_t now) {
    static uint64_t scan_ns;
    static bool loading = true;
    static uint32_t was;
    static uint16_t moon;
    static int send_i = -1;
    if (!passages_on()) return;
    uint32_t players = coop_net_players(10.0);
    if (players & ~was) send_i = 0;
    was = players;
    if (moon != bloodmoon_serial) {  // (the eyes are back, in every game)
        moon = bloodmoon_serial, pass_eyes.n = 0;
        for (int i = 0; i < pass_want_n; i++)
            if (pass_wants[i].kind == PASS_EYE) pass_wants[i--] = pass_wants[--pass_want_n];
    }
    for (int n = 0; n < 2 && send_i >= 0 && send_i < pass_eyes.n; n++) pass_send(pass_eyes.f[send_i++]);
    if (send_i >= pass_eyes.n) send_i = -1;
    char an[96];
    uint32_t area = local_area(an, sizeof an);
    if (!local_in_world() || reload_guard() || !sj_restore_checked()) {
        pass_act_n = 0, scan_ns = 0, loading |= reload_guard();
        return;
    }
    if (loading && labshare_on() && gdt_get_bool("BalladOfHeroes_Finish") == 1 && gdt_get_bool("IsGet_Obj_Motorcycle") == 0 &&
        gdt_set_bool(c, "IsGet_Obj_Motorcycle", true))
        LOG("[seamless] the Champions' Ballad is over here without the Master Cycle: on\n");
    if (loading && slateshare_on() && gdt_get_bool("IsGet_Obj_Camera") == 1 && gdt_get_bool("CarryingBlueFireEXMini_Repaired") == 1)
        for (int i = 0; i < SLATE_FLAGS; i++)  // (SLATESHARE: a game from before that rule, left without them for good)
            if (gdt_get_bool(slate_flags[i]) == 0 && gdt_set_bool(c, slate_flags[i], true))
                LOG("[seamless] slate: %s was missing beside the camera: on\n", slate_flags[i]);
    if (loading) {  // (a load: the walls come back from the journal; the eyes from our list)
        loading = false;
        for (int i = 0; i < pass_eyes.n; i++) passage_want(pass_eyes.f[i]);
    }
    if (area != pass_area) pass_act_n = 0, scan_ns = 0, pass_area = area;
    const char *map = pass_map(an);
    float me[3] = {0};
    if (map && !player_pos(me)) return;
    if (map) pass_watch(c, now);
    else if (!pass_want_n) return;
    if (now < scan_ns) return;
    bool first = !scan_ns;
    scan_ns = now + PASS_SCAN_NS;
    if (map) {
        for (int i = 0; i < pass_act_n; i++)
            if (now - pass_act[i].seen_ns > PASS_FORGET_NS) pass_act[i--] = pass_act[--pass_act_n];
        struct PassFind f = {now, map};
        walk_actors(c, pass_actor_name, pass_found, &f);
    }
    if (first || !sj_calm()) return;  // (the things around us are still being made)
    int budget = 8;
    for (int i = 0; i < pass_want_n && budget > 0; i++) {
        struct PassWant *w = &pass_wants[i];
        if (w->set && !(map && pass_loaded(w->hash, w->flag))) continue;
        if (now < w->hit_ns) continue;  // (tried a moment ago: the room is for the others)
        budget--;
        if (pass_do(c, w, map, me, now)) pass_wants[i--] = pass_wants[--pass_want_n];
    }
}
