// Part of runtime/coop.c (included there, same translation unit): campfires, cooking pots, firewood bundles and torch
// stands lit / put out in one game are lit / put out in the others too. (2026-11-19, worker fire; protocol 82,
// reliable event 27 COOP_EV_FIRE; audit item S2)
//
// Research (Ghidra + pack data, 2026-11-19):
// - Every one of these actors has a chemical component (actor vfunc +0x308, like the puzzle torches in switches.inc):
//   FireWood / SignalFireWood (AI FireWood), FireWoodFromBundle (AI DynamicFireWood: what a lit bundle turns into),
//   Obj_FireWoodBundle, Item_CookSet* (AI CookPotRoot; the pot's fire is its own chemical), FidObj/FldObj/TwnObj torch
//   stands (chemical Candle / SwitchCandlestick).
// - The chemical's element state: byte +0xc0 (current) / +0xc1 (requested), 2 = fire (extinguish 0x70010f1f44 acts only
//   when one of them is 2 and clears +0xc1). Ignite 0x70010f1ab4(chm, flag, 2, 0, 1, 0) is what SwitchTorch calls
//   (flag = bit 21 of *(chm+0x20)+0x1f0); it lights only a burnable chemical (bit 0 of that word).
// What is shared: a fire object whose state changes in our game by itself (a player's flint, fire arrow, torch, rain,
// wind...) is sent (map HashId, or the position for run-time ones); the other games light / put out their own copy
// with the same native calls. At any distance: an event for an object that is not loaded there waits (15 min; a
// run-time one 60 s) and is applied when it loads (each event is applied once, then each game's fire lives on its
// own: a fire put out by rain in one game is sent as such). First sight of an object (a load) is never sent, nor a
// change in its first 15 s (campfires that light themselves on load).
// SAVAGEWIND_COOP_FIRE=0: off. Dev: `coop fire` lists the fire objects here; `coop fire on|off <hash>` lights / puts
// one out here as if a player did (it is sent); `coop fire held on|off`: our weapon in hand.
#define FIRE_MAX 96
#define FIRE_PEND 32
#define FIRE_SCAN_NS 500000000ull
#define FIRE_NEAR_M 2.5f                 // a run-time fire (hash 0) matches an object of ours this close
#define FIRE_ECHO_NS 2500000000ull       // our state change this soon after applying theirs is not ours to send
#define FIRE_SETTLE_NS 15000000000ull    // nor one this soon after the object loaded (test 2026-11-19: plateau campfires
                                         // light themselves a few seconds after they load, in each game)
#define FIRE_WAIT_NS 900000000000ull     // a placed fire not loaded here waits this long
#define FIRE_WAIT_RT_NS 60000000000ull   // a run-time one
#define A_FIRE_IGNITE 0x70010f1ab4ull    // chemical ignite (as SwitchTorch 0x7100a89090 calls it)
#define A_FIRE_EXTINGUISH 0x70010f1f44ull

static bool fire_on(void) {
    static int on = -1;
    if (on < 0) on = sw_on(FIRE);
    return on;
}
static bool fire_name(const char *n) {
    if (th_name(n)) return thorns_on();  // (Seamless, THORNS)
    if (sw_is_torch(n) || !strncmp(n, "Dm_", 3) || !strncmp(n, "Weapon_", 7) || strstr(n, "Die") ||
        strstr(n, "AreaTag") || strstr(n, "_Far"))  // (PR #47: a far-LOD copy is never the real fire)
        return false;
    if (strstr(n, "FireWood") || !strncmp(n, "Item_CookSet", 12)) return true;
    // (2026-12-04, #37) the Hateno blue-flame lanterns (47 placed between the village and the lab; a SwitchTorch like
    // the torch stands). Off switch SAVAGEWIND_COOP_FIRELANTERN=0.
    if (strstr(n, "AncientCandlePole")) {
        static int lantern = -1;
        if (lantern < 0) lantern = sw_on(FIRELANTERN);
        return lantern;
    }
    return (!strncmp(n, "FidObj_", 7) || !strncmp(n, "FldObj_", 7) || !strncmp(n, "TwnObj_", 7)) && strstr(n, "Torch");
}
struct Fire {
    uint64_t actor, unit;
    uint32_t unit_id, hash;
    char name[48];
    float pos[3];
    bool checked;  // (Seamless, FIRESTATE)
    bool on, seen, blue;  // (blue: a blue flame, sent with it since protocol 112)
    uint64_t found_ns, injected_ns;
    bool out_once;  // (Seamless: not burning any more at the last look)
    uint8_t relit;
    uint64_t mo, burn_ns, retry_ns;  // (THORNS: its map object, last seen on fire, next try to remove it)
    bool dark, red_once;  // (Seamless: a lantern, not blue and its flag out at the last look; burning but not blue yet)
};
static struct Fire fires[FIRE_MAX];
static int fire_n;
static struct { uint32_t hash, area; float pos[3]; bool want, blue, gdt_done; uint8_t tries; uint64_t until_ns, try_ns; } fire_pend[FIRE_PEND];
static uint64_t fire_area_since;
enum { FIRE_LIST, FIRE_ON, FIRE_ON_BLUE, FIRE_OFF, FIRE_HELD_ON, FIRE_HELD_OFF, FIRE_HELD_BLUE, FIRE_HELD_STATUS };
static struct { volatile int pending; int mode; uint32_t hash; } fire_dev;

static uint64_t fire_chem(Cpu *c, uint64_t a) {
    uint64_t vt = LD64(a), fn = in_guest(vt) ? LD64(vt + 0x308) : 0;
    if (!in_guest(fn)) return 0;
    Cpu saved = *c;
    c->x[0] = a;
    guest_call(c, fn);
    uint64_t chm = c->x[0];
    *c = saved;
    return in_guest(chm) && in_guest(chm + 0x190) ? chm : 0;
}
static bool fire_burning(uint64_t chm) { return chm && (LD8(chm + 0xc0) == 2 || LD8(chm + 0xc1) == 2); }
static bool fire_alive(const struct Fire *f) {
    return in_guest(f->actor) && in_guest(f->unit) && LD32(f->unit + UNIT_ID) == f->unit_id &&
           LD64(f->unit + UNIT_ACTOR) == f->actor && LD8(f->actor + PROC_STATE) != 3;
}
// Light (on) / put out our copy with the game's own chemical calls; false: it has no chemical / is not burnable.
static bool fire_set_chem(Cpu *c, uint64_t chm, bool on, bool blue) {
    if (!chm) return false;
    Cpu saved = *c;
    if (on) {
        uint64_t p = LD64(chm + 0x20);
        if (!in_guest(p) || !in_guest(p + 0x1f0) || !(LD32(p + 0x1f0) & 1) || (LD8(chm + 0xbe) & 1)) return false;
        c->x[0] = chm; c->x[1] = blue || (LD32(p + 0x1f0) & (1u << 21));  // native blue-fire input
        c->x[2] = 2; c->x[3] = 0; c->x[4] = 1; c->x[5] = 0;
        guest_call(c, A_FIRE_IGNITE);
    } else {
        c->x[0] = chm;
        guest_call(c, A_FIRE_EXTINGUISH);
    }
    *c = saved;
    return true;
}
// The native chemical effects selector (0x70011827ac) uses bit 20 of the state word for a blue flame.
static bool fire_chem_blue(uint64_t chm) { return chm && (LD32(chm + 0xc) & (1u << 20)); }
static bool fire_set(Cpu *c, uint64_t a, bool on) { return fire_set_chem(c, fire_chem(c, a), on, false); }
#include "seamless_firestate.h"
static bool fk_on(void) { static int on = -1; return sw_on_c(FIRESTATE, &on); }
// (Seamless) A Hateno lantern's flag in the save: 1 lit, 0 dark, -1 no lantern / not known.
static int fire_lantern_flag(const char *name, uint32_t hash) {
    char flag[80];
    if (!hash || (name && !strstr(name, "AncientCandlePole"))) return -1;
    snprintf(flag, sizeof flag, "MainField_TwnObj_AncientCandlePoleRoofOff_A_01_%u", hash);
    return gdt_get_bool(flag);
}
static bool fire_lantern_lit(const char *name, uint32_t hash) { return fire_lantern_flag(name, hash) == 1; }
static void fire_seen(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)ctx;
    uint32_t uid = LD32(a + PROC_ID);
    for (int i = 0; i < fire_n; i++)
        if (fires[i].actor == a && fires[i].unit_id == uid) { fires[i].seen = true; return; }
    if (fire_n == FIRE_MAX) return;
    uint64_t chm = fire_chem(c, a);
    struct Fire *f = &fires[fire_n++];
    memset(f, 0, sizeof *f);
    f->actor = a, f->unit = LD64(a + PROC_UNIT), f->unit_id = uid, f->hash = actor_hash(c, a), f->seen = true;
    snprintf(f->name, sizeof f->name, "%s", name);
    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
    f->pos[0] = m[3], f->pos[1] = m[7], f->pos[2] = m[11];
    f->on = fire_burning(chm);
    f->blue = f->on && fire_chem_blue(chm);
    f->dark = fk_on() && fire_lantern_flag(f->name, f->hash) == 0;
    if (f->dark) f->on = f->blue = false;  // (burning at first sight, its flag dark: just lit here, fire_frame tells it)
    f->found_ns = plat_now_ns();
    if (th_name(name)) f->mo = LD64(a + ACTOR_MAPOBJ);
    // A run-time fire (no HashId) already burning when it appears is a bundle that was just lit here (it becomes
    // FireWoodFromBundle) - unless we lit it for the other player (an event near it is pending / just applied).
    if (f->on && !f->hash && strstr(name, "FromBundle") && plat_now_ns() - fire_area_since > 5000000000ull) {
        bool theirs = false;
        for (int k = 0; k < FIRE_PEND; k++) {
            float dx = fire_pend[k].pos[0] - f->pos[0], dy = fire_pend[k].pos[1] - f->pos[1], dz = fire_pend[k].pos[2] - f->pos[2];
            theirs |= fire_pend[k].until_ns && dx * dx + dy * dy + dz * dz < 25.0f;
        }
        if (!theirs) f->found_ns = 0;  // (fire_frame sends it)
        else f->injected_ns = plat_now_ns();
    }
}
static FkList fk_list;
// (THORNS, seamless_thorns.h)
static uint32_t korok_mo_hash(Cpu *c, uint64_t mo);
static ThornSet thorns;
static void thorns_forget(const char *why) {
    if (thorns.n) LOG("[seamless] thorns: %d burnt away forgotten (%s)\n", thorns.n, why);
    memset(&thorns, 0, sizeof thorns);
}
static bool thorn_send(const Thorn *t) {
    CoopFire e = {.hash = t->hash, .area = t->area, .flags = COOP_FIRE_GONE};
    memcpy(e.pos, t->pos, 12);
    return coop_fire_ok(&e) && coop_net_send_event(COOP_EV_FIRE, &e, sizeof e);
}
static void fk_forget(void) { fk_list.n = 0, thorns_forget("another game"); }  // (a save loaded with co-op off: another game)
static void fire_send(struct Fire *f, uint32_t area) {
    if (fk_on() && !th_name(f->name)) fk_note(&fk_list, f->hash, area, f->pos, f->on, f->blue, plat_now_ns()), f->checked = true;  // (Seamless)
    CoopFire e;
    memset(&e, 0, sizeof e);
    e.hash = f->hash, e.area = area, e.on = f->on;
    e.flags = f->on && f->blue ? COOP_FIRE_BLUE : 0;
    memcpy(e.pos, f->pos, 12);
    bool ok = coop_fire_ok(&e) && coop_net_send_event(COOP_EV_FIRE, &e, sizeof e);
    LOG("[coop] fire: %s %u %s here at %.1f %.1f %.1f: %s\n", f->name, f->hash,
        f->on ? (f->blue ? "lit (blue)" : "lit") : "put out", f->pos[0], f->pos[1], f->pos[2],
        ok ? "sent" : "NOT sent (no peer / queue full)");
}
static struct Fire *fire_match(uint32_t hash, const float pos[3]) {
    struct Fire *best = NULL;
    float bd = FIRE_NEAR_M * FIRE_NEAR_M;
    for (int i = 0; i < fire_n; i++) {
        struct Fire *f = &fires[i];
        if (!fire_alive(f)) continue;
        if (hash) {
            if (f->hash == hash) return f;
            continue;
        }
        float dx = f->pos[0] - pos[0], dy = f->pos[1] - pos[1], dz = f->pos[2] - pos[2], d = dx * dx + dy * dy + dz * dz;
        if (d < bd) bd = d, best = f;
    }
    return best;
}
static void fire_pending_frame(Cpu *c, uint32_t here, uint64_t now) {
    for (int k = 0; k < FIRE_PEND; k++) {
        if (!fire_pend[k].until_ns) continue;
        if (now > fire_pend[k].until_ns) {
            LOG("[coop] fire: %u (the other player's) never matched here; dropped\n", fire_pend[k].hash);
            fire_pend[k].until_ns = 0;
            continue;
        }
        if (fire_pend[k].area != here) continue;
        // (Savage Wind 0.7.9, #203, FIRELANTERN) A Hateno lantern lit far from us: the game keeps it as a flag of its save, set
        // here at once, so it burns when we come there. (Free co-op: each their own story, only what is lit near us.)
        if (fire_pend[k].want && fire_pend[k].blue && fire_pend[k].hash && !fire_pend[k].gdt_done) {
            fire_pend[k].gdt_done = true;
            static int fl_c = -1;
            char flag[80];
            snprintf(flag, sizeof flag, "MainField_TwnObj_AncientCandlePoleRoofOff_A_01_%u", fire_pend[k].hash);
            if (sw_on_c(FIRELANTERN, &fl_c) && !ownstory_on() && gdt_get_bool(flag) == 0)
                LOG("[coop] fire: lantern %u: its flag %s here (FIRELANTERN)\n", fire_pend[k].hash,
                    gdt_set_bool(c, flag, true) ? "on" : "could NOT be set");
        }
        struct Fire *f = fire_match(fire_pend[k].hash, fire_pend[k].pos);
        if (!f) continue;
        bool cur = fire_burning(fire_chem(c, f->actor));
        if (cur == fire_pend[k].want) {
            LOG("[coop] fire: %s %u %s here too\n", f->name, f->hash, cur ? "lit" : "out");
            f->on = cur, f->injected_ns = now;
            fire_pend[k].until_ns = 0;
            continue;
        }
        if (now - fire_pend[k].try_ns < 1000000000ull) continue;
        if (fire_pend[k].tries >= 4) {
            LOG("[coop] fire: %s %u still %s here after %d tries; giving up\n", f->name, f->hash, cur ? "lit" : "out",
                fire_pend[k].tries);
            fire_pend[k].until_ns = 0;
            continue;
        }
        fire_pend[k].tries++, fire_pend[k].try_ns = now;
        f->injected_ns = now;
        bool ok = fire_set_chem(c, fire_chem(c, f->actor), fire_pend[k].want, fire_pend[k].blue);
        LOG("[coop] fire: %s %u: the other player's fire %s here%s\n", f->name, f->hash,
            fire_pend[k].want ? (fire_pend[k].blue ? "lit (blue)" : "lit") : "put out",
            ok ? "" : " (FAILED: no burnable chemical)");
        if (!ok && fire_pend[k].tries >= 4) fire_pend[k].until_ns = 0;  // (just made: not ready to burn yet)
    }
}
static void fire_held_dev_run(Cpu *c);
static void fire_dev_run(Cpu *c) {
    if (!fire_dev.pending) return;
    fire_dev.pending = 0;
    for (int i = 0; i < fire_n; i++) {
        struct Fire *f = &fires[i];
        if (!fire_alive(f)) continue;
        uint64_t chm = fire_chem(c, f->actor), p = chm ? LD64(chm + 0x20) : 0;
        if (fire_dev.mode == FIRE_LIST)
            LOG("[coop] fire list: %s %u actor %llx at %.1f %.1f %.1f chem %llx c0 %d c1 %d burnable %d%s\n", f->name,
                f->hash, (unsigned long long)f->actor, f->pos[0], f->pos[1], f->pos[2], (unsigned long long)chm,
                chm ? LD8(chm + 0xc0) : -1, chm ? LD8(chm + 0xc1) : -1, in_guest(p) ? (int)(LD32(p + 0x1f0) & 1) : -1,
                fire_burning(chm) ? (fire_chem_blue(chm) ? " BURNING blue" : " BURNING") : "");
        else if (f->hash == fire_dev.hash) {
            bool on = fire_dev.mode == FIRE_ON || fire_dev.mode == FIRE_ON_BLUE;
            bool ok = fire_set_chem(c, chm, on, fire_dev.mode == FIRE_ON_BLUE);
            LOG("[coop] fire: dev %s %s %u: %s\n", fire_dev.mode == FIRE_ON_BLUE ? "light blue" : on ? "light" : "put out",
                f->name, f->hash, ok ? "done" : "FAILED");
        }
    }
    if (fire_dev.mode == FIRE_LIST) LOG("[coop] fire list: %d known\n", fire_n);
}
// (Seamless, FIRESTATE) A fire just made by a load here, against what the session knows of it: put right the way an event is.
// SAVAGEWIND_COOP_FIRESTATE=0: told once, as before.
static void fire_want(uint32_t hash, uint32_t area, const float pos[3], bool on, bool blue);
static void fk_frame(uint32_t here, uint64_t now) {
    static uint32_t was;
    static int send_i = -1;
    if (!fk_on()) return;
    uint32_t players = coop_net_players(10.0);
    for (int i = 0; i < fire_n && players; i++) {
        struct Fire *f = &fires[i];
        FkFire *k = f->found_ns ? fk_find(&fk_list, f->hash, here, now) : NULL;
        if (!k) continue;
        if (f->on == k->on) { k->at_ns = now; continue; }  // (still watched: a camp's pot lights itself 3 s after its load)
        if (f->checked || now < f->found_ns + (k->on && fire_lantern_lit(f->name, f->hash) ? 0 : 1000000000ull)) continue;  // (found_ns is later than `now` the first time)
        f->checked = true;
        if (now - f->found_ns > FIRE_SETTLE_NS) continue;  // (here for long: its own event puts it right)
        f->injected_ns = now;
        LOG("[seamless] fire: %s %u is %s here after its load, %s for the session: put right\n", f->name, f->hash,
            f->on ? "lit" : "out", k->on ? "lit" : "out");
        fire_want(k->hash, here, k->pos, k->on, k->blue);
    }
    if (players & ~was && fk_list.n) send_i = 0;
    was = players;
    for (int n = 0; n < 2 && send_i >= 0 && send_i < fk_list.n; n++, send_i++) {
        FkFire *k = &fk_list.f[send_i];
        CoopFire e = {.hash = k->hash, .area = k->area, .on = k->on, .flags = k->on && k->blue ? COOP_FIRE_BLUE : 0};
        memcpy(e.pos, k->pos, 12);
        e.age_s = fk_age(k->changed_ns, now);
        if (now - k->at_ns < FK_KEEP_NS && coop_fire_ok(&e)) coop_net_send_event(COOP_EV_FIRE, &e, sizeof e);
    }
    if (send_i >= fk_list.n) send_i = -1;
}
// One of our brambles at each look. false: it is gone from the list.
static bool thorn_look(Cpu *c, struct Fire *f, uint32_t here, uint64_t now) {
    if (!f->seen || !fire_alive(f)) {
        bool dead = in_guest(f->mo) && korok_mo_hash(c, f->mo) == f->hash && (LD32(f->mo) & 0x100000u);
        float m = dist3(f->pos, (const float *)(uintptr_t)(player_info_ptr() + 0x88));
        bool burnt = !reload_guard() && th_burnt(dead, f->burn_ns && now - f->burn_ns < 3000000000ull, m);
        if (burnt && th_add(&thorns, f->hash, here, f->pos))
            LOG("[seamless] thorns: %s %u burnt away here (%.0f m from us%s): %s\n", f->name, f->hash, m, dead ? "" : ", was on fire",
                thorn_send(&thorns.t[thorns.n - 1]) ? "sent" : "nobody to tell now");
        return false;
    }
    bool fire = fire_burning(fire_chem(c, f->actor));
    if (fire) { f->burn_ns = now; return true; }
    if (now < f->retry_ns || !th_has(&thorns, f->hash, here)) return true;
    bool later = false;
    if (brk_despawn(c, f->actor, true, &later)) {
        LOG("[seamless] thorns: %s %u was burnt away: removed here\n", f->name, f->hash);
        return false;
    }
    f->retry_ns = now + 1000000000ull;
    return true;
}
static void thorns_join(void) {  // (told to whoever comes, as fk_frame does)
    static uint32_t was;
    static int at = -1;
    uint32_t players = coop_net_players(10.0);
    if (players & ~was && thorns.n) at = 0, LOG("[seamless] thorns: %d burnt away told to who came\n", thorns.n);
    was = players;
    for (int k = 0; k < 8 && at >= 0 && at < thorns.n; k++, at++) if (!thorn_send(&thorns.t[at])) break;
    if (at >= thorns.n) at = -1;
}
static void fire_frame(Cpu *c) {
    static uint64_t next_ns;
    static uint32_t last_area;
    uint64_t now = plat_now_ns();
    char area[96];
    uint32_t here = local_area(area, sizeof area);
    if (local_in_world() && fire_dev.pending && fire_dev.mode >= FIRE_HELD_ON) fire_held_dev_run(c);
    if (!fire_on() || !local_in_world() || !player_info_ptr() || here != last_area) {
        if (fire_n) LOG("[coop] fire: %d forgotten (area change or load)\n", fire_n);
        fire_n = 0, last_area = here, fire_area_since = now;
        return;
    }
    if (now < next_ns && !fire_dev.pending) return;
    next_ns = now + FIRE_SCAN_NS;
    for (int i = 0; i < fire_n; i++) fires[i].seen = false;
    walk_actors(c, fire_name, fire_seen, NULL);
    for (int i = 0; i < fire_n; i++) {
        struct Fire *f = &fires[i];
        if (th_name(f->name) && !thorn_look(c, f, here, now)) { fires[i--] = fires[--fire_n]; continue; }
        if (!f->seen || !fire_alive(f)) {
            // (Seamless: a bundle's fire goes away as it goes out, and is never made anew: near us, that was the end of it)
            if (f->out_once && !f->hash && f->found_ns && dist3(f->pos, (const float *)(uintptr_t)(player_info_ptr() + 0x88)) < 40.0f &&
                now - f->injected_ns > FIRE_ECHO_NS) f->on = f->blue = false, fire_send(f, here);
            fires[i--] = fires[--fire_n];
            continue;
        }
        if (!f->found_ns) {  // (a run-time fire lit here: fire_seen)
            f->found_ns = now;
            fire_send(f, here);
            continue;
        }
        uint64_t chm = fire_chem(c, f->actor);
        if (!chm) continue;
        bool cur = fire_burning(chm), blue = cur && fire_chem_blue(chm);
        if (cur) f->out_once = false;
        bool dark = f->dark;
        f->dark = !blue && fk_on() && (cur ? dark : fire_lantern_flag(f->name, f->hash) == 0);
        if (cur == f->on && blue == f->blue) continue;
        bool catching = dark && cur && !blue && !f->red_once;  // (asked to burn, the blue comes a moment later)
        f->red_once = cur && !blue;
        if (catching) continue;
        if (!cur && fk_on()) {  // (Seamless: seamless_firestate.h)
            int what = fk_out(f->out_once, !ownstory_on() && fire_lantern_lit(f->name, f->hash), f->relit);
            f->out_once = true;
            if (what == FK_LOOK_AGAIN) continue;
            if (what == FK_RELIGHT) {
                f->relit++, f->on = f->blue = false, f->injected_ns = now;
                LOG("[seamless] fire: lantern %u went out with its flag lit: lit again here, nobody is told\n", f->hash);
                fire_want(f->hash, here, f->pos, true, true);
                continue;
            }
        }
        f->on = cur, f->blue = blue;
        bool ours = now - f->injected_ns > FIRE_ECHO_NS && (now - f->found_ns > FIRE_SETTLE_NS || fk_ours_lantern(dark, cur, blue) ||
            (fk_on() && fk_ours_early(f->pos, (const float *)(uintptr_t)(player_info_ptr() + 0x88), now - f->found_ns)));  // (Seamless)
        LOG("[coop] fire: %s %u now %s%s\n", f->name, f->hash, cur ? (blue ? "burning blue" : "burning") : "out",
            ours ? " (here)" : "");
        if (ours) fire_send(f, here);
    }
    fk_frame(here, now);  // (Seamless)
    if (thorns_on()) thorns_join();
    fire_pending_frame(c, here, now);
    fire_dev_run(c);
}
// ---- (2.) Held flames. The weapon puppet has the weapon's ELink user but no chemical or physics.
// Keep the native flame effect on the puppet and pass close contact to the local weapon's chemical.
enum { FLAME_OUT, FLAME_RED, FLAME_BLUE };
#define TORCH_CONTACT_M 0.5f
static bool fire_torch_on(void) {
    static int on = -1;
    if (on < 0) on = fire_on() && sw_on(FIRETORCH);
    return on;
}
static int fire_held_kind(uint64_t chm) {
    if (!fire_burning(chm)) return FLAME_OUT;
    // The native chemical effects selector (0x70011827ac) uses bit 20 of the state word.
    return LD32(chm + 0xc) & (1u << 20) ? FLAME_BLUE : FLAME_RED;
}
static const char *fire_kind_name(int kind) {
    return kind == FLAME_BLUE ? "blue" : kind == FLAME_RED ? "red" : "out";
}
static bool fire_held_bone(int bone) { return hand_bone(bone) || bone == COOP_BONE_ARM_R; }
static uint64_t fire_held_chem(Cpu *c, const CoopGear *g) {
    const struct Held *w = &held[COOP_GEAR_WEAPON];
    return fire_held_bone(g->bone) && hand_bone(w->bone) && !strcmp(w->name, g->name) && held_alive(w) ?
           fire_chem(c, w->actor) : 0;
}
static void fire_held_publish(Cpu *c, CoopState *s) {
    if (!fire_torch_on() || !(s->flags & COOP_FLAG_IN_WORLD)) return;
    int kind = fire_held_kind(fire_held_chem(c, &s->gear[COOP_GEAR_WEAPON]));
    if (kind != FLAME_OUT) s->flags |= COOP_FLAG_BURNING;
    if (kind == FLAME_BLUE) s->flags |= COOP_FLAG_BLUE_FIRE;
}
static float fire_tip_offset(const char *name) {
    // The torch head is around +0.85 m in its native collision hull. For other melee weapons use the
    // exposed end, away from the grip at the actor origin.
    if (!strcmp(name, "Weapon_Sword_043")) return 0.85f;
    if (!strcmp(name, "Weapon_Sword_044")) return 0.9f;  // tree branch
    if (!strncmp(name, "Weapon_Lsword_", 14)) return 1.0f;
    if (!strncmp(name, "Weapon_Spear_", 13)) return 1.5f;
    return 0.65f;
}
static float fire_tip_delta(const struct Held *w, const struct Pup *p, const char *source, float delta[3]) {
    const float *local = (const float *)(uintptr_t)(w->actor + ACTOR_MTX);
    const float *remote = (const float *)(uintptr_t)(p->actor + ACTOR_MTX);
    float lz = fire_tip_offset(w->name), rz = fire_tip_offset(source);
    for (int i = 0; i < 3; i++)
        delta[i] = remote[i * 4 + 3] + remote[i * 4 + 2] * rz - (local[i * 4 + 3] + local[i * 4 + 2] * lz);
    return delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2];
}
static void fire_held_dev_run(Cpu *c) {
    fire_dev.pending = 0;
    const struct Held *w = &held[COOP_GEAR_WEAPON];
    uint64_t chm = fire_held_chem(c, &look_sent.gear[COOP_GEAR_WEAPON]);
    if (fire_dev.mode == FIRE_HELD_STATUS) {
        const struct Pup *p = &rp->gear_pup[COOP_GEAR_WEAPON];
        CoopState rs;
        double age;
        float delta[3] = {0}, d2 = -1;
        if (chm && pup_alive(p) && coop_net_get_remote(&rs, &age) && age < 1.0)
            d2 = fire_tip_delta(w, p, rs.gear[COOP_GEAR_WEAPON].name, delta);
        LOG("[coop] fire: held status: %s kind=%s distance=%.3f delta=%.3f,%.3f,%.3f\n", chm ? w->name : "-",
            fire_kind_name(fire_held_kind(chm)), d2 >= 0 ? sqrtf(d2) : -1.0f, delta[0], delta[1], delta[2]);
        return;
    }
    bool blue = fire_dev.mode == FIRE_HELD_BLUE, on = fire_dev.mode != FIRE_HELD_OFF;
    bool ok = fire_set_chem(c, chm, on, blue);
    LOG("[coop] fire: dev %s our weapon in hand (%s): %s\n", on ? (blue ? "light blue" : "light") : "put out",
        w->name, ok ? "done" : "FAILED");
}
static void fire_torch_stop(Cpu *c) {
    if (rp->fire_torch.playing && elink_live_effect(rp->fire_torch.h)) {
        Cpu saved = *c;
        c->x[0] = rp->fire_torch.h;
        guest_call(c, A_FX_KILL);
        *c = saved;
    }
    if (rp->fire_torch.playing && rp->fire_torch.said++ < 40) LOG("[coop] fire: the other player's weapon flame off\n");
    rp->fire_torch.playing = false, rp->fire_torch.actor = 0, rp->fire_torch.kind = FLAME_OUT, rp->fire_torch.tries = 0, rp->fire_torch.retry_ns = 0;
}
static void fire_torch_contact(Cpu *c, const struct Pup *p, const CoopGear *g, int kind) {
    static int on = -1;
    if (on < 0) on = sw_on(TORCHLIGHT);
    if (!on) return;
    const struct Held *w = &held[COOP_GEAR_WEAPON];
    if (!held_alive(w) || !hand_bone(w->bone)) return;
    float delta[3];
    float d2 = fire_tip_delta(w, p, g->name, delta);
    if (!(d2 <= TORCH_CONTACT_M * TORCH_CONTACT_M)) return;
    uint64_t chm = fire_held_chem(c, &look_sent.gear[COOP_GEAR_WEAPON]);
    // The native contact path (0x70010f0a48) starts from neutral chemical state and checks water and suppression.
    if (!chm || LD8(chm + 0xc0) || LD8(chm + 0xc1) || LDF32(chm + 0x190) > 0.75f ||
        LDF32(chm + 0x18c) > 0.0f || (LDF32(chm + 0xd0) > 0.2f && LD8(chm + 0xd4) != 2)) return;
    if (fire_set_chem(c, chm, true, kind == FLAME_BLUE) && fire_burning(chm)) {
        LOG("[coop] fire: torch contact lit %s %s at %.3f m\n", w->name, fire_kind_name(fire_held_kind(chm)), sqrtf(d2));
    }
}
static void fire_torch_frame(Cpu *c, const CoopState *rs, bool fresh, bool placed) {
    static int colour = -1;
    if (colour < 0) colour = sw_on(FLAMEKIND);
    struct Pup *p = &rp->gear_pup[COOP_GEAR_WEAPON];
    if (!fire_torch_on() || !local_in_world() || !fresh || !placed || !(look_sent.flags & COOP_FLAG_IN_WORLD) ||
        !(rs->flags & COOP_FLAG_IN_WORLD) || !(rs->flags & COOP_FLAG_BURNING) || rs->area != look_sent.area ||
        !fire_held_bone(rs->gear[COOP_GEAR_WEAPON].bone)) {
        if (rp->fire_torch.kind != FLAME_OUT) fire_torch_stop(c);
        return;
    }
    int native_kind = rs->flags & COOP_FLAG_BLUE_FIRE ? FLAME_BLUE : FLAME_RED;
    fire_torch_contact(c, p, &rs->gear[COOP_GEAR_WEAPON], native_kind);
    int kind = colour ? native_kind : FLAME_RED;
    // (a retry in progress for this same flame and puppet is not a change: stop would reset its count)
    bool retrying = rp->fire_torch.tries && rp->fire_torch.want == kind && rp->fire_torch.actor == p->actor && rp->fire_torch.id == p->id;
    if (!retrying && (rp->fire_torch.kind != kind || rp->fire_torch.actor != p->actor || rp->fire_torch.id != p->id ||
                      (rp->fire_torch.playing && !elink_live_effect(rp->fire_torch.h))))
        fire_torch_stop(c);
    if (rp->fire_torch.kind == kind) return;
    // (PR #47, ryanharbaoui24-svg) the flame often fails on a weapon puppet that was just made: try again every 0.2 s
    // (up to 5 times; a blue flame that will not play falls back to the red one) instead of giving up at once
    uint64_t now = plat_now_ns();
    if (rp->fire_torch.tries && now < rp->fire_torch.retry_ns) return;
    if (!rp->fire_torch.h) rp->fire_torch.h = (uint64_t)(uintptr_t)hle_alloc(0x20);
    if (!rp->fire_torch.h) return;
    memset((void *)(uintptr_t)rp->fire_torch.h, 0, 0x20);
    const char *key = kind == FLAME_BLUE ? "Chemical_BlueFire" : "Chemical_Fire";
    bool ok = xl_event_h(c, p->actor, key, XL_EV_ELINK, rp->fire_torch.h);
    rp->fire_torch.playing = ok && elink_live_effect(rp->fire_torch.h);
    if (!rp->fire_torch.playing && kind == FLAME_BLUE && rp->fire_torch.tries >= 2) {
        memset((void *)(uintptr_t)rp->fire_torch.h, 0, 0x20);
        ok = xl_event_h(c, p->actor, "Chemical_Fire", XL_EV_ELINK, rp->fire_torch.h);
        rp->fire_torch.playing = ok && elink_live_effect(rp->fire_torch.h);
        if (rp->fire_torch.playing) key = "Chemical_Fire";
    }
    rp->fire_torch.actor = p->actor, rp->fire_torch.id = p->id, rp->fire_torch.want = kind;
    if (rp->fire_torch.playing || ++rp->fire_torch.tries >= 5) rp->fire_torch.kind = kind, rp->fire_torch.tries = 0;
    else rp->fire_torch.retry_ns = now + 200000000ull;
    if (rp->fire_torch.said++ < 40)
        LOG("[coop] fire: the other player's weapon burns: flame on %s %s (%s)\n", p->name,
            rp->fire_torch.playing ? "playing" : "unavailable", key);
}
RT_ON_RESET(coop_torch_reset) {
    memset(&rp->fire_torch, 0, sizeof rp->fire_torch);
    fire_dev.pending = 0;
}
// EV 27 from the other game (gate.inc world_event, game thread).
static void fire_ev(Cpu *c, const uint8_t *data, int len) {
    (void)c;
    if (!fire_on() || len != (int)sizeof(CoopFire)) return;
    CoopFire e;
    memcpy(&e, data, sizeof e);
    if (!coop_fire_ok(&e)) { LOG("[coop] fire: bad event dropped\n"); return; }
    if (e.flags & COOP_FIRE_GONE) {  // (THORNS)
        if (!thorns_on()) return;
        for (int i = 0; i < FIRE_PEND; i++) if (fire_pend[i].until_ns && fire_pend[i].hash == e.hash) fire_pend[i].until_ns = 0;
        for (int i = 0; i < fk_list.n; i++) if (fk_list.f[i].hash == e.hash) fk_list.f[i--] = fk_list.f[--fk_list.n];
        if (th_add(&thorns, e.hash, e.area, e.pos)) LOG("[seamless] thorns: %u burnt away in the other game (%d known)\n", e.hash, thorns.n);
        return;
    }
    if (!e.on && fk_on() && !ownstory_on() && fire_lantern_lit(NULL, e.hash)) return;  // (Seamless: a lit lantern stays lit)
    bool thorn = false;
    for (int i = 0; i < fire_n; i++) thorn |= fires[i].hash == e.hash && th_name(fires[i].name);
    if (fk_on() && !thorn) {  // (Seamless)
        uint64_t now = plat_now_ns();
        FkFire *k = fk_find(&fk_list, e.hash, e.area, now);
        if (k && !fk_newer(k->changed_ns, e.age_s, now)) return;  // (told again, and older than what we know)
        fk_note(&fk_list, e.hash, e.area, e.pos, e.on, (e.flags & COOP_FIRE_BLUE) != 0, now);
        k = fk_find(&fk_list, e.hash, e.area, now);
        if (k && e.age_s) k->changed_ns = now > e.age_s * 1000000000ull ? now - e.age_s * 1000000000ull : 1;
    }
    fire_want(e.hash, e.area, e.pos, e.on, (e.flags & COOP_FIRE_BLUE) != 0);
    LOG("[coop] fire: the other player's %u at %.1f %.1f %.1f is %s (applied when it is here)\n", e.hash, e.pos[0],
        e.pos[1], e.pos[2], e.on ? (e.flags & COOP_FIRE_BLUE ? "lit (blue)" : "lit") : "out");
}
static void fire_want(uint32_t hash, uint32_t area, const float pos[3], bool on, bool blue) {
    uint64_t now = plat_now_ns();
    int k = -1;
    for (int i = 0; i < FIRE_PEND && k < 0; i++) {
        if (!fire_pend[i].until_ns) continue;
        float dx = fire_pend[i].pos[0] - pos[0], dy = fire_pend[i].pos[1] - pos[1], dz = fire_pend[i].pos[2] - pos[2];
        if (hash ? fire_pend[i].hash == hash : (!fire_pend[i].hash && dx * dx + dy * dy + dz * dz < 1.0f)) k = i;
    }
    for (int i = 0; i < FIRE_PEND && k < 0; i++)
        if (!fire_pend[i].until_ns) k = i;
    if (k < 0) {  // (full: the oldest goes)
        k = 0;
        for (int i = 1; i < FIRE_PEND; i++)
            if (fire_pend[i].until_ns < fire_pend[k].until_ns) k = i;
    }
    fire_pend[k].hash = hash, fire_pend[k].area = area, fire_pend[k].want = on, fire_pend[k].tries = 0;
    fire_pend[k].blue = on && blue, fire_pend[k].gdt_done = false;
    memcpy(fire_pend[k].pos, pos, 12);
    fire_pend[k].try_ns = 0, fire_pend[k].until_ns = now + (hash ? FIRE_WAIT_NS : FIRE_WAIT_RT_NS);
}
