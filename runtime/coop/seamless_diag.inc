// Part of runtime/coop.c (same translation unit), after everything it looks at. (BOTW Seamless Coop, DIAG)
//
// What the diagnostic journal (runtime/coop_diag.c) cannot read in the text log: which players are together, how the network and
// the machine do, what goes in and out of the pouch, where the two games do not agree, and the player's own bug report.
// SAVAGEWIND_COOP_DIAG=0: no journal at all.
#include "../coop_diag.h"
#define DG_PERIOD_NS 10000000000ull
#define DG_CHECK_NS 5000000000ull
static struct {
    uint64_t session, since, tick, check, frame, seen_ns, gone_at[COOP_MAX_PLAYERS];
    uint32_t players, met;
    unsigned frames;
    double worst_ms;
    unsigned coop_frames;
    uint64_t coop_sum_ns, coop_max_ns;
    char gone[COOP_MAX_PLAYERS][SJ_UID_LEN], area[96];  // (who left, by the number they had)
    float at[3];  // where our Link was last seen: the Game Over screen has none
    bool head;
} dg;
static void dg_leave(uint64_t now, const char *why) {
    if (!dg.session) return;
    coop_diag_ev(DG_INFO, "session.leave", "\"reason\":\"%s\",\"dur\":%llu", why, (unsigned long long)((now - dg.since) / 1000000000ull));
    dg.session = 0, dg.players = dg.met = 0;
    coop_diag_session(0, -1);
}
static void dg_players(uint64_t now) {
    uint64_t id = coop_net_on() ? coop_net_diag_session() : 0;
    uint32_t mask = coop_net_on() ? coop_net_players(5.0) : 0;
    int me = coop_net_my_id();
    if (dg.session && id != dg.session) dg_leave(now, id ? "the host started again" : "left");
    if (!dg.session) {
        if (!id || !mask || me < 0) return;
        int n = 1;
        for (uint32_t m = mask; m; m &= m - 1) n++;
        dg.session = id, dg.since = now;
        memset(dg.gone_at, 0, sizeof dg.gone_at);
        coop_diag_session(id, me);
        coop_diag_ev(DG_INFO, "session.join", "\"host\":%s,\"players\":%d,\"mode\":\"%s\",\"sharedbag\":%s,\"expert\":%s",
                     coop_net_is_host() ? "true" : "false", n, ownstory_on() ? "free" : enemyloot_on() ? "survival" : "classic",
                     shared_inv_on() ? "true" : "false", splay.mode == 1 ? "true" : "false");
    }
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        uint32_t bit = 1u << p;
        if (p == me) continue;
        const char *uid = sid_uid_of(p);
        if (mask & bit && !(dg.players & bit)) {
            dg.players |= bit, dg.met &= ~bit;
        } else if (!(mask & bit) && dg.players & bit) {
            coop_diag_ev(DG_INFO, "player.leave", "\"p\":%d,\"reason\":\"silent\"", p);
            dg.players &= ~bit, dg.met &= ~bit, dg.gone_at[p] = now;
            snprintf(dg.gone[p], sizeof dg.gone[p], "%s", uid);
        }
        if (dg.players & bit && !(dg.met & bit) && uid[0]) {  // (said once we know who it is)
            char name[COOP_NAME_LEN] = "";
            if (coop_net_player_name(p, name, sizeof name)) coop_diag_hide(name);
            coop_diag_hide(sid_peer[p].name);
            coop_diag_ev(DG_INFO, "player.join", "\"p\":%d,\"player\":\"%s\"", p, coop_diag_who(uid));
            for (int g = 0; g < COOP_MAX_PLAYERS; g++) {  // (back under another number, often)
                if (!dg.gone_at[g] || strcmp(dg.gone[g], uid)) continue;
                coop_diag_ev(DG_WARN, "reconnect", "\"p\":%d,\"gap\":%llu", p, (unsigned long long)((now - dg.gone_at[g]) / 1000000ull));
                dg.gone_at[g] = 0;
            }
            dg.met |= bit;
        }
    }
}
// A partner's figure here: seen, or not and why. Said when it changes (held for half a second: a scene's first frames say
// nothing), and every 30 s while it is missing. With `zone` and the other game's own lines, the two journals tell which side it was.
static void dg_view(int p, const char *why, float d, uint32_t here, uint32_t there, uint64_t now) {
    static struct { const char *why, *next; uint64_t at, since, said; } v[COOP_MAX_PLAYERS];
    if (p < 0 || p >= COOP_MAX_PLAYERS || !dg.session) return;
    if (!v[p].next || strcmp(why, v[p].next)) v[p].next = why, v[p].at = now;
    bool changed = (!v[p].why || strcmp(why, v[p].why)) && now - v[p].at > 500000000ull;
    if (!changed && !(v[p].why && v[p].why[0] && !strcmp(why, v[p].why) && now - v[p].said > 30000000000ull)) return;
    if (changed) v[p].since = v[p].at;
    coop_diag_ev(why[0] && strcmp(why, "another area") ? DG_WARN : DG_INFO, "view", "\"p\":%d,\"shown\":%s,\"why\":\"%s\",\"was\":\"%s\",\"d\":%.0f,\"here\":\"%08x\",\"there\":\"%08x\",\"for\":%llu",
                 p, why[0] ? "false" : "true", why, v[p].why ? v[p].why : "", d < 99999 ? d : 99999.0f, here, there,
                 (unsigned long long)((now - v[p].since) / 1000000ull));
    v[p].why = why, v[p].said = now;
}
// Our own side of it: each change of area, each time we leave the world (a load, a menu of the title, a death) and come back.
static void dg_zone(void) {
    static uint32_t was;
    static int in = -1;
    char area[96] = "";
    uint32_t here = local_area(area, sizeof area);
    int now_in = local_in_world();
    if (!dg.session || (here == was && now_in == in)) return;
    was = here, in = now_in;
    coop_diag_ev(DG_INFO, "zone", "\"area\":\"%08x\",\"name\":%s,\"world\":%s", here, coop_diag_q(area), now_in ? "true" : "false");
}
static void dg_figures(uint64_t now) {
    if (now < dg.tick) return;
    if (dg.tick && dg.frames) {
        int cpu, mem, gpu;
        coop_diag_perf(&cpu, &mem, &gpu);
        coop_diag_ev(DG_INFO, "perf", "\"fps\":%.1f,\"ms_max\":%.1f,\"cpu\":%d,\"mem\":%d,\"gpu\":%d,"
                     "\"coop_ms\":%.3f,\"coop_ms_max\":%.3f",
                     dg.frames * 1e9 / (double)(now - dg.tick + DG_PERIOD_NS), dg.worst_ms, cpu, mem, gpu,
                     dg.coop_frames ? dg.coop_sum_ns / (1e6 * dg.coop_frames) : 0.0, dg.coop_max_ns / 1e6);
        char path[16];
        coop_diag_path(path, sizeof path);
        for (int p = 0; dg.session && p < COOP_MAX_PLAYERS; p++) {
            CoopNetDiag d;
            if (!(dg.players >> p & 1) || !coop_net_diag(p, &d)) continue;
            // (a guest hears the other guests through the host, which passes on only part of what they send: no loss to say there)
            char loss[24] = "";
            if (coop_net_is_host() || p == 0) snprintf(loss, sizeof loss, ",\"loss\":%.1f", d.loss);
            coop_diag_ev(DG_INFO, "net", "\"p\":%d,\"rtt\":%d,\"jit\":%.1f%s,\"tx\":%llu,\"rx\":%llu%s%s%s", p, d.rtt, d.jitter,
                         loss, (unsigned long long)d.sent, (unsigned long long)d.received, path[0] ? ",\"path\":\"" : "", path, path[0] ? "\"" : "");
        }
    }
    dg.frames = 0, dg.worst_ms = 0, dg.tick = now + DG_PERIOD_NS;
    dg.coop_frames = 0, dg.coop_sum_ns = 0, dg.coop_max_ns = 0;
}

// ---- the pouch: what came and went, whatever the way (called with each new copy of it, seamless_deathbag.inc)
static void dg_pouch(const BagItem *now_l, int n) {
    static BagItem was[BAG_MAX];
    static int wn = -1;
    if (!coop_diag_on() || n < 0 || n > BAG_MAX) return;
    if (wn == n && !memcmp(was, now_l, (size_t)n * sizeof *was)) return;
    int said = 0;
    for (int pass = 0; wn >= 0 && pass < 2; pass++) {
        const BagItem *a = pass ? was : now_l, *b = pass ? now_l : was;
        int an = pass ? wn : n, bn = pass ? n : wn;
        for (int i = 0; i < an && said < 24; i++) {
            if (!bag_first(a, i)) continue;
            int32_t d = bag_total(a, an, a[i].name) - bag_total(b, bn, a[i].name);
            if (d > 0) coop_diag_ev(DG_INFO, "item", "\"op\":\"%s\",\"item\":%s,\"count\":%d,\"src\":\"pouch\"", pass ? "remove" : "add", coop_diag_q(a[i].name), (int)d), said++;
        }
    }
    memcpy(was, now_l, (size_t)n * sizeof *was), wn = n;
}

// ---- where the games do not agree: seen twice in a row, said once in 60 s for each thing
static bool dg_apart(uint32_t hash, float d, float limit, uint64_t now) {
    static struct { uint32_t hash; uint8_t seen; uint64_t said; } t[64];
    int k = (int)(hash % 64);
    if (t[k].hash != hash) {
        if (!(d > limit)) return false;
        t[k].hash = hash, t[k].seen = 0, t[k].said = 0;
    }
    if (!(d > limit)) { t[k].seen = 0; return false; }
    if (++t[k].seen < 2 || (t[k].said && now - t[k].said < 60000000000ull)) return false;
    t[k].said = now;
    return true;
}
static float dg_dist(const float a[3], const float b[3]) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}
static void dg_check(uint64_t now) {
    if (now < dg.check || !dg.session || !local_in_world() || reload_guard()) return;
    dg.check = now + DG_CHECK_NS;
    for (int i = 0; i < enemy_count; i++) {
        const struct Enemy *e = &enemies[i];
        float p[3], rot[4], here[3];
        double age;
        char as[32];
        if (!e->following || !e->actor || !enemy_alive(e) || !coop_net_remote_enemy_pos(e->hash, p, rot, &age, as, sizeof as) || age > 1) continue;
        const float *m = (const float *)(uintptr_t)(e->actor + ACTOR_MTX);
        here[0] = m[3], here[1] = m[7], here[2] = m[11];
        float d = dg_dist(p, here);
        if (dg_apart(e->hash, d, 6, now))
            coop_diag_ev(DG_WARN, "desync", "\"what\":\"enemy\",\"obj\":\"%u\",\"name\":%s,\"d\":%.1f,\"detail\":%s", e->hash, coop_diag_q(e->name), d, coop_diag_q(as));
    }
    for (int i = 0; i < obj_n; i++) {
        const struct Obj *o = &objs[i];
        CoopObject ro;
        double age;
        if (o->owner != 2 || o->parked || o->fly_ns > now || !in_guest(o->body) || !coop_net_remote_object(o->hash, &ro, &age) || age > 1 || (ro.flags & (COOP_OBJ_CARRIED | COOP_OBJ_RAIL))) continue;
        float here[3];
        memcpy(here, (const void *)(uintptr_t)(o->body + 0x1a0), 12);
        float d = dg_dist(ro.pos, here);
        if (dg_apart(o->hash, d, 2, now))
            coop_diag_ev(DG_WARN, "desync", "\"what\":\"object\",\"obj\":\"%u\",\"name\":%s,\"d\":%.1f", o->hash, coop_diag_q(o->name), d);
    }
}

// ---- the player's report: a key (Options > Controls) or Co-op > Report a bug, with a few words or none
static struct { volatile int state; char text[201]; } dg_bug;  // (state: 0 none, 1 being written, 2 asked)
void coop_bug_report(const char *text) {
    if (!__sync_bool_compare_and_swap(&dg_bug.state, 0, 1)) return;
    snprintf(dg_bug.text, sizeof dg_bug.text, "%s", text ? text : "");
    __atomic_store_n(&dg_bug.state, 2, __ATOMIC_RELEASE);
}
struct DgNear { float me[3], d[12]; char name[12][40]; uint32_t hash[12]; int n; };
static bool dg_near_want(const char *n) {
    static const char *const no[] = {"Dm_Coop", "GameROMPlayer", "Tree", "Grass", "SoundPoint", "Area", "SpotBgm", "PlayerFar", "Armor_", "EventSystemActor", "Animal_Insect"};
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) if (!strncmp(n, no[i], strlen(no[i]))) return false;
    return true;
}
static void dg_near(Cpu *c, uint64_t a, const char *name, void *ctx) {
    struct DgNear *w = ctx;
    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
    float at[3] = {m[3], m[7], m[11]}, d = dg_dist(at, w->me);
    if (!(d < 40) || (w->n == 12 && d >= w->d[11])) return;
    int k = w->n < 12 ? w->n++ : 11;
    for (; k > 0 && w->d[k - 1] > d; k--) w->d[k] = w->d[k - 1], w->hash[k] = w->hash[k - 1], memcpy(w->name[k], w->name[k - 1], 40);
    w->d[k] = d, w->hash[k] = actor_hash(c, a), snprintf(w->name[k], 40, "%s", name);
}
static void dg_where(void) {
    local_area(dg.area, sizeof dg.area);
    memcpy(dg.at, (const void *)(uintptr_t)(player_info_ptr() + 0x88), 12);
}
static void dg_bug_frame(Cpu *c, uint64_t now) {
    if (__atomic_load_n(&dg_bug.state, __ATOMIC_ACQUIRE) != 2) return;
    static uint64_t next_ns;
    if (now < next_ns) { __atomic_store_n(&dg_bug.state, 0, __ATOMIC_RELEASE); return; }
    next_ns = now + 2000000000ull;
    char id[9], near_j[620] = "", said[460] = "";
    snprintf(id, sizeof id, "%08x", arc4random());
    static struct DgNear w;
    memset(&w, 0, sizeof w);
    if (c && code_matches() && local_in_world()) {
        dg_where();
        memcpy(w.me, dg.at, 12);
        walk_actors(c, dg_near_want, dg_near, &w);
    }
    memcpy(w.me, dg.at, 12);
    const char *area = dg.area;
    size_t at = 0;
    if (dg_bug.text[0]) snprintf(said, sizeof said, ",\"text\":%s", coop_diag_q(dg_bug.text));
    size_t room = dg_bug.text[0] ? 300 : sizeof near_j;  // (one line of the journal holds it all)
    for (int i = 0; i < w.n && at + 110 < room; i++)
        at += (size_t)snprintf(near_j + at, sizeof near_j - at, "%s{\"name\":%s,\"obj\":\"%u\",\"d\":%.1f}", i ? "," : "", coop_diag_q(w.name[i]), w.hash[i], w.d[i]);
    coop_diag_detail(60);  // (what follows, in full)
    char region[140];
    if (!strcmp(area, "MainField"))  // (the map's own squares: A-1 to J-8)
        snprintf(region, sizeof region, "MainField %c-%d", 'A' + (int)((w.me[0] + 5000) / 1000) % 10, 1 + (int)((w.me[2] + 4000) / 1000) % 8);
    else snprintf(region, sizeof region, "%s", area[0] ? area : "menu");
    coop_diag_ev(DG_ERROR, "bug", "\"id\":\"%s\",\"region\":%s,\"x\":%.1f,\"y\":%.1f,\"z\":%.1f%s,\"near\":[%s]", id, coop_diag_q(region), w.me[0],
                 w.me[1], w.me[2], said, near_j);
    LOG("[seamless] bug report %s: marked in the diagnostic journal\n", id);
    if (coop_diag_on()) rest_set_notice(now, SAY("Bug signalé (n° %s)", "Bug reported (no. %s)"), id);
    else rest_set_notice(now, SAY("Le journal de diagnostic est coupé", "The diagnostic journal is off"));
    __atomic_store_n(&dg_bug.state, 0, __ATOMIC_RELEASE);
}
static void dg_frame(Cpu *c, uint64_t coop_start) {
    uint64_t now = plat_now_ns();
    if (!coop_diag_on()) { dg_bug_frame(c, now); return; }
    if (!dg.head) {
        sid_load();
        coop_diag_hide(sid.name);
        coop_diag_player(coop_diag_who(sid.uid)), dg.head = true;
    }
    if (dg.frame) {
        double ms = (double)(now - dg.frame) / 1e6;
        if (ms > dg.worst_ms) dg.worst_ms = ms;
    }
    dg.frame = now, dg.frames++;
    if (coop_start) {
        uint64_t span = now - coop_start;
        dg.coop_frames++, dg.coop_sum_ns += span;
        if (span > dg.coop_max_ns) dg.coop_max_ns = span;
    }
    static uint64_t slow;
    if (now >= slow) {
        slow = now + 250000000ull, dg_players(now);
        if (c && code_matches()) dg_zone();
        if (c && code_matches() && now >= dg.seen_ns && local_in_world()) dg.seen_ns = now + 2000000000ull, dg_where();
    }
    dg_figures(now);
    if (c && code_matches()) dg_check(now);
    dg_bug_frame(c, now);
}
