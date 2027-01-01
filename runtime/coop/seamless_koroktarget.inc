// Part of runtime/coop.c (included by korok.inc, same translation unit).
// BOTW Seamless Coop (KOROKTARGET): the balloon targets of the pinwheel Koroks (FldObj_KorokTarget*, 140 in 44 trials).
//
// A LinkTag creates them when our Link enters the Area at the pinwheel, and that Area knows no other Link: the partner
// standing beside it saw nothing to shoot at, and a target popped by one stayed whole for the other. Now each game tells,
// every KT_TELL_NS, the targets of a trial its OWN Link holds (its Area's output signal as the game itself wants it) and
// the popped ones (COOP_EV_KOROK kinds SHOW and POP). The other game keeps its own Area's signal on as long as it hears
// that: its tags create the targets and move them, and a partner who crosses the Area does not end the trial when he
// leaves it (the game's own "off" is held back: kt_sig_hook). A popped one: its output signal, as a hit gives it, then
// its natural death. All popped, its own tags bring its own Korok out. A partner who comes later hears the same. Not told
// any more for KT_KEEP_NS: the signal as our own game wants it, and the targets go as they do alone.
// Each game moves its own targets: for one who came later they are elsewhere on their rail.
// SAVAGEWIND_COOP_KOROKTARGET=0: off.
#include "../coop_detour.h"
#define KT_MAX 24
#define KT_SCAN_NS 300000000ull
#define KT_TELL_NS 3000000000ull
#define KT_KEEP_NS 8000000000ull
#define KT_ZONES 8
#define KT_AGAIN_NS 3000000000ull
#define KT_DEAD 0x100000u
static struct KorTgt { uint64_t actor, mo, told_ns, pop_ns; uint32_t hash; int zone; float pos[3]; bool seen, out, popped; } kt[KT_MAX];
static int kt_n;
// The Areas at the pinwheels. native: the signal as the game itself set it last (our own Link in it); held: on for a partner.
static struct KtZone { uint64_t mo; _Atomic uint64_t actor; uint32_t hash, bit; _Atomic bool native, held; uint64_t on_ns; } kz[KT_ZONES];
static int kz_n;
static _Thread_local bool kt_mine;
static GuestFn kt_sig_orig;
static struct { uint32_t hash, area; uint8_t kind; uint64_t at_ns; } kt_in[KT_MAX * 2];  // what the others told
static bool kt_on(void) { static int on = -1; return sw_on_c(KOROKTARGET, &on); }
static bool kt_name(const char *n) { return !strncmp(n, "FldObj_KorokTarget", 18); }
static bool kt_created(uint64_t mo) {  // (a tag creates it; one that always hangs there has none)
    uint64_t ld = in_guest(mo) ? LD64(mo + KOR_MO_LINKS) : 0, t = in_guest(ld) ? LD64(ld) : 0;
    return in_guest(t) && in_guest(LD64(t + 0x38));
}
// The game sets an output signal (any actor, any thread).
static void kt_sig_hook(Cpu *c) {
    uint64_t a = c->x[0];
    if (!kt_mine && a)
        for (int i = 0; i < KT_ZONES; i++)
            if (kz[i].actor == a && kz[i].bit == (uint32_t)c->x[1]) {
                kz[i].native = (c->x[2] & 1) != 0;
                if (!kz[i].native && kz[i].held) return;
            }
    kt_sig_orig(c);
}
static void kt_hooks_init(void) {
    if (!kt_on() || kt_sig_orig) return;
    kt_sig_orig = (GuestFn)coop_detour((void *)dispatch_lookup(A_SET_OUT_SIGNAL), (void *)kt_sig_hook);
    LOG("[seamless] korok target: hook %s\n", kt_sig_orig ? "on" : "not possible with this game code: off");
}
static void kt_signal(Cpu *c, struct KtZone *z, bool on) {
    Cpu saved = *c;
    c->x[0] = z->actor; c->x[1] = z->bit; c->x[2] = on;
    kt_mine = true;
    guest_call(c, A_SET_OUT_SIGNAL);
    kt_mine = false;
    *c = saved;
}
// The Area that leads to this target through one tag.
struct KtArea { uint64_t mo, area, actor; uint32_t bit; float pos[3]; };
static bool kt_area_name(const char *n) { return !strcmp(n, "Area"); }
static void kt_area_fn(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)name, (void)c;
    struct KtArea *x = ctx;
    float p[3];
    uint64_t arr = 0, to = 0;
    if (x->area || actor_dist(a, x->pos, p) > 160.0f) return;
    int n = korok_links(LD64(a + ACTOR_MAPOBJ), &arr);
    for (int i = 0; i < n && !x->area; i++) {
        uint32_t bit = LD32(arr + 0x20ull * (uint64_t)i + 8);
        int m = korok_links(LD64(arr + 0x20ull * (uint64_t)i), &to);
        for (int k = 0; k < m && bit < 32; k++)
            if (LD64(to + 0x20ull * (uint64_t)k) == x->mo) { x->area = LD64(a + ACTOR_MAPOBJ), x->actor = a, x->bit = bit; break; }
    }
}
static int kt_zone(Cpu *c, uint64_t mo, const float pos[3]) {  // -1: none found
    struct KtArea x = {.mo = mo, .pos = {pos[0], pos[1], pos[2]}};
    walk_actors(c, kt_area_name, kt_area_fn, &x);
    if (!x.area) return -1;
    for (int i = 0; i < kz_n; i++)
        if (kz[i].mo == x.area) return i;
    uint32_t h = korok_mo_hash(c, x.area);
    if (!h || kz_n == KT_ZONES) return -1;
    struct KtZone *z = &kz[kz_n];
    z->mo = x.area, z->hash = h, z->bit = x.bit, z->held = false, z->on_ns = 0;
    z->native = (LD32(x.actor + ACTOR_OUT_SIGNALS) >> x.bit & 1) != 0;
    z->actor = x.actor;
    return kz_n++;
}
static void kt_forget(void) {
    for (int i = 0; i < KT_ZONES; i++) kz[i].actor = 0, kz[i].held = false;
    kt_n = kz_n = 0;
}
static void kt_seen(Cpu *c, uint64_t a, const char *name, void *ctx) {
    (void)name;
    float p[3];
    if (actor_dist(a, ctx, p) > 200.0f) return;
    uint64_t mo = LD64(a + ACTOR_MAPOBJ);
    int i = 0;
    while (i < kt_n && kt[i].mo != mo) i++;
    if (!in_guest(mo) || (i == kt_n && kt_n == KT_MAX)) return;
    if (i == kt_n) {
        uint32_t h = korok_mo_hash(c, mo);
        if (!h || !kt_created(mo)) return;  // (one that always hangs there: nothing creates it)
        memset(&kt[i], 0, sizeof kt[i]);
        kt[i].mo = mo, kt[i].hash = h, kt[i].popped = (LD32(mo) & KT_DEAD) != 0, kt[i].zone = -2, kt_n++;
    }
    kt[i].actor = a, kt[i].seen = true;
    memcpy(kt[i].pos, p, 12);
}
static void kt_tell(struct KorTgt *t, uint8_t kind, uint32_t area) {
    CoopKorok k = {.hashid = t->hash, .area = area, .kind = kind};
    memcpy(k.pos, t->pos, 12);
    if (coop_korok_ok(&k)) coop_net_send_event(COOP_EV_KOROK, &k, sizeof k);
}
static bool kt_ev(const CoopKorok *k) {
    if (k->kind != COOP_KOROK_SHOW && k->kind != COOP_KOROK_POP) return false;
    if (!kt_on()) return true;
    int s = 0, n = (int)(sizeof kt_in / sizeof *kt_in);
    for (int i = 0; i < n; i++) {
        if (kt_in[i].hash == k->hashid && kt_in[i].area == k->area) { s = i; break; }
        if (kt_in[i].at_ns < kt_in[s].at_ns) s = i;
    }
    if (kt_in[s].hash != k->hashid || kt_in[s].area != k->area || kt_in[s].kind != k->kind)
        LOG("[seamless] korok target: %u is %s in the other game\n", k->hashid, k->kind == COOP_KOROK_POP ? "popped" : "out");
    kt_in[s].hash = k->hashid, kt_in[s].area = k->area, kt_in[s].kind = k->kind, kt_in[s].at_ns = plat_now_ns();
    return true;
}
static void kt_frame(Cpu *c) {
    static uint64_t next_ns;
    static uint32_t was_area;
    uint64_t now = plat_now_ns();
    if (!kt_on() || now < next_ns) return;
    next_ns = now + KT_SCAN_NS;
    char name[64];
    uint32_t area = local_area(name, sizeof name);
    if (area != was_area || reload_guard()) kt_forget(), was_area = area;
    if (strcmp(name, "MainField") || reload_guard() || !kt_sig_orig) return;
    float me[3];
    if (!player_pos(me)) return;
    for (int i = 0; i < kt_n; i++) kt[i].seen = false;
    walk_actors(c, kt_name, kt_seen, me);
    bool want[KT_ZONES] = {false}, asleep[KT_ZONES] = {false};
    for (int i = 0; i < kz_n; i++)  // (its map part is gone: all looked up again)
        if (korok_mo_hash(c, kz[i].mo) != kz[i].hash) { kt_forget(); return; }
        else {
            uint64_t a = LD64(kz[i].mo + KOR_MO_ACTOR);
            if (a != kz[i].actor) kz[i].held = false, kz[i].native = in_guest(a) && (LD32(a + ACTOR_OUT_SIGNALS) >> kz[i].bit & 1), kz[i].actor = a;
        }
    for (int i = 0; i < kt_n; i++) {
        struct KorTgt *t = &kt[i];
        if (!t->seen && korok_mo_hash(c, t->mo) != t->hash) { kt[i--] = kt[--kt_n]; continue; }
        if (t->zone < 0 && t->seen && (t->zone = kt_zone(c, t->mo, t->pos)) < 0) continue;
        if (t->zone < 0) continue;
        struct KtZone *z = &kz[t->zone];
        bool native = in_guest(z->actor) && z->native, on = native || z->held;
        bool dead = (LD32(t->mo) & KT_DEAD) != 0, out = on && t->seen && !dead && LD8(t->actor + PROC_STATE) == 1;
        int said = 0;
        for (size_t k = 0; k < sizeof kt_in / sizeof *kt_in; k++)
            if (kt_in[k].hash == t->hash && kt_in[k].area == area && now - kt_in[k].at_ns < KT_KEEP_NS) said = kt_in[k].kind;
        want[t->zone] |= said != 0;
        asleep[t->zone] |= said == COOP_KOROK_SHOW && on && t->seen && !dead && LD8(t->actor + PROC_STATE) == 0;
        if (dead && !t->popped) LOG("[seamless] korok target: %u popped here\n", t->hash), t->told_ns = 0, t->pop_ns = now;
        if (out != t->out) {
            LOG("[seamless] korok target: %u is %s here%s\n", t->hash, out ? "out" : "gone", native ? "" : " (the other game's trial)");
            if (out) t->told_ns = 0;
        }
        t->popped = dead, t->out = out;
        if (out && said == COOP_KOROK_POP) {
            uint64_t arr = 0;
            int n = korok_links(t->mo, &arr);
            for (int k = 0; k < n; k++) korok_signal(c, t->actor, LD32(arr + 0x20ull * (uint64_t)k + 8));
            bool later = false, ok = brk_despawn(c, t->actor, false, &later);
            LOG("[seamless] korok target: %u popped here too (%d signal(s)%s)\n", t->hash, n, ok ? "" : ", not taken away yet");
        }
        // Only a trial our own Link holds is told again and again: two games telling each other's would never end.
        bool tell = native ? out || (dead && now - t->pop_ns < 60000000000ull) : dead && !t->told_ns && said && said != COOP_KOROK_POP;
        for (int k = 0; k < kt_n && dead && native && !tell; k++) tell = kt[k].out && kt[k].zone == t->zone;
        if (tell && (!t->told_ns || now - t->told_ns >= KT_TELL_NS)) kt_tell(t, dead ? COOP_KOROK_POP : COOP_KOROK_SHOW, area), t->told_ns = now;
    }
    for (int i = 0; i < kz_n; i++) {
        struct KtZone *z = &kz[i];
        if (!in_guest(z->actor)) continue;
        bool is = (LD32(z->actor + ACTOR_OUT_SIGNALS) >> z->bit & 1) != 0;
        if (want[i] != z->held) LOG("[seamless] korok target: trial of Area %u %s for the other game\n", z->hash, want[i] ? "held" : "no longer held");
        z->held = want[i];
        // (given while the place was still loading, its tags missed it: once more)
        if (is != (z->held || z->native)) kt_signal(c, z, z->held || z->native), z->on_ns = now;
        else if (is && z->held && asleep[i] && now - z->on_ns > KT_AGAIN_NS) kt_signal(c, z, false), z->on_ns = now;
    }
}
