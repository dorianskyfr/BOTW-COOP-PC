// Part of runtime/coop.c (same translation unit).
// (BOTW Seamless Coop, HORSEMAP) Whose horse is that, and where did they leave it?
//
// The game itself knows it all: which registered horse is out of the stable (Horse_ActiveIndex, -1: none; one that is put back
// or dies leaves it), the names the player gave (Horse_UserName, six of them) and where the map draws it (Horse_Pos_For_Map).
// Each game tells its own, twice a second while it moves, every few seconds otherwise. The others draw a horse's head on the
// full map, with its name and its owner's, and the name over the horse when it is near. Drawn only: no actor, no stamp and
// nothing in the save. A horse is no longer shown once its owner puts it back, or as soon as nothing is heard of its owner:
// a place nobody vouches for any more is not shown as if it were one. SAVAGEWIND_COOP_HORSEMAP=0: off.
#include "../coop_horse_mark.h"
#define COOP_EV_SEAMLESS_HORSE 218
#define HM_SILENT_S 12.0
#define HM_LABEL_M 45.0f
_Static_assert(sizeof(CoopHorseTag) == 80 && sizeof(CoopHorseTag) <= COOP_EVENT_DATA, "horse tag");
static struct { CoopHorseTag t; uint64_t got_ns; } hm[COOP_MAX_PLAYERS];
static CoopHorseTag hm_sent;
static uint64_t hm_next_ns, hm_told_ns;
static bool horsemap_on(void) {
    static int on = -1;
    return sw_on_c(HORSEMAP, &on);
}

// A flag of the game's store that is neither a bool nor a number: found once by its name's crc, looked at again at each use.
// Layouts read in the running game (1.9.0): a vector's flag has its value at +0x30 and its name's crc at +0x3c; a text's
// (64 bytes) has an sead::FixedSafeString at +0x118 (its text's address at +8) and the crc at +0x170. An array is a list
// {count, room, flags} of such flags.
#define GDT_LIST_VEC3 0x78
#define GDT_LIST_STR64S 0xd8
#define GDT_VEC3_VALUE 0x30
#define GDT_VEC3_CRC 0x3c
#define GDT_STR64_VALUE 0x118
#define GDT_STR64_CRC 0x170
typedef struct { uint64_t tp, flag, flags, next_ns; } GdtAny;  // flag: the first one of an array; flags: its list
static uint64_t gdt_peek(uint64_t a) {
    uint64_t v = 0;
    return in_guest(a) && control_mem_peek(a, &v, sizeof v) && in_guest(v) ? v : 0;
}
static bool gdt_any(GdtAny *g, unsigned list, unsigned crc_at, uint32_t crc, bool array) {
    uint64_t tp = gdt_peek(LD64(A_GDT_MGR) + 0xc00), now = plat_now_ns();
    uint32_t have = 0, n = 0;
    if (!tp) return false;
    if (g->tp == tp && g->flag && control_mem_peek(g->flag + crc_at, &have, sizeof have) && have == crc) return true;
    if (g->tp == tp && now < g->next_ns) return false;
    *g = (GdtAny){.tp = tp, .next_ns = now + 5000000000ull};
    uint64_t ptrs = gdt_peek(tp + list + 8);
    if (!ptrs || !control_mem_peek(tp + list, &n, sizeof n) || n > 20000) return false;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t f = gdt_peek(ptrs + 8ull * i), in = 0;
        if (array) in = f ? gdt_peek(f + 8) : 0, f = in ? gdt_peek(in) : 0;
        if (!f || !control_mem_peek(f + crc_at, &have, sizeof have) || have != crc) continue;
        g->flag = f, g->flags = in;
        return true;
    }
    return false;
}
static bool hm_pos_flag(GdtAny *g, uint32_t crc, float out[3]) {
    return gdt_any(g, GDT_LIST_VEC3, GDT_VEC3_CRC, crc, false) && control_mem_peek(g->flag + GDT_VEC3_VALUE, out, 12) &&
           isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2]) && (out[0] != 0 || out[2] != 0);
}
static bool hm_pos(float out[3]) {  // (where the map draws it; before the game has set that, where it was left)
    static GdtAny map, left;
    static uint32_t map_crc, left_crc;
    if (!map_crc) map_crc = crc_of("Horse_Pos_For_Map"), left_crc = crc_of("Horse_Pos");
    return hm_pos_flag(&map, map_crc, out) || hm_pos_flag(&left, left_crc, out);
}
static bool hm_name(int index, char out[COOP_HORSE_NAME]) {
    static GdtAny g;
    static uint32_t crc;
    if (!crc) crc = crc_of("Horse_UserName");
    if (index < 0 || index > 5 || !gdt_any(&g, GDT_LIST_STR64S, GDT_STR64_CRC, crc, true)) return false;
    uint64_t f = gdt_peek(g.flags + 8ull * (unsigned)index), text = f ? gdt_peek(f + GDT_STR64_VALUE + 8) : 0;
    memset(out, 0, COOP_HORSE_NAME);
    return text && control_mem_peek(text, out, COOP_HORSE_NAME - 1) && coop_horse_name_ok(out, COOP_HORSE_NAME);
}

static void horsemap_ev(const uint8_t *data, int len, int origin) {
    CoopHorseTag t;
    if (len != (int)sizeof t || origin < 0 || origin >= COOP_MAX_PLAYERS || origin == coop_net_my_id() || !horsemap_on()) return;
    memcpy(&t, data, sizeof t);
    if (!coop_horse_tag_ok(&t)) return;
    if (t.out != hm[origin].t.out) LOG("[seamless] horsemap: player %d's horse is %s\n", origin, t.out ? "out" : "no longer out");
    if (!t.out) memset(&t, 0, sizeof t);
    hm[origin].t = t, hm[origin].got_ns = plat_now_ns();
}
static void hm_tell(uint64_t now) {
    if (now < hm_next_ns) return;
    hm_next_ns = now + 500000000ull;
    static uint32_t players;
    uint32_t here = coop_net_players(5.0);
    bool fresh = here & ~players;
    players = here;
    if (!here) return;
    CoopHorseTag t = {0};
    int32_t index = -1;
    if (!gdt_get_s32("Horse_ActiveIndex", &index)) return;
    if (index >= 0 && !(hm_pos(t.pos) && hm_name(index, t.name))) {  // (not to be read now: what was told stays, until it is too old)
        static int said;
        if (!said++) LOG("[seamless] horsemap: horse %d is out, but its name or place cannot be read\n", (int)index);
        return;
    }
    t.out = index >= 0, t.ridden = t.out && gdt_get_bool("Horse_IsRide") == 1;
    float dx = t.pos[0] - hm_sent.pos[0], dz = t.pos[2] - hm_sent.pos[2];
    bool moved = dx * dx + dz * dz > 1.0f || t.out != hm_sent.out || t.ridden != hm_sent.ridden || strcmp(t.name, hm_sent.name);
    if (!moved && !fresh && now - hm_told_ns < 4000000000ull) return;
    if (coop_net_send_event(COOP_EV_SEAMLESS_HORSE, &t, sizeof t)) hm_sent = t, hm_told_ns = now;
}

static struct { volatile int seq; int n; CoopHorseMark m[COOP_MAX_PLAYERS]; } hm_marks;  // (as ping.inc's: odd while written)
static void hm_store(const CoopHorseMark *m, int n) {
    if (!n && !hm_marks.n) return;
    __atomic_add_fetch(&hm_marks.seq, 1, __ATOMIC_SEQ_CST);
    if (n > 0) memcpy(hm_marks.m, m, sizeof *m * (size_t)n);
    hm_marks.n = n;
    __atomic_add_fetch(&hm_marks.seq, 1, __ATOMIC_SEQ_CST);
}
int coop_horse_marks(CoopHorseMark *out, int max) {
    for (int tries = 0; tries < 4; tries++) {
        int s0 = __atomic_load_n(&hm_marks.seq, __ATOMIC_SEQ_CST);
        if (s0 & 1) continue;
        int n = hm_marks.n;
        if (n > max && out) n = max;
        if (out && n > 0) memcpy(out, hm_marks.m, sizeof *out * (size_t)n);
        if (__atomic_load_n(&hm_marks.seq, __ATOMIC_SEQ_CST) == s0) return n;
    }
    return 0;
}
// Where in the 3D picture a spot of the world is (false: behind us or out of it).
static bool hm_screen(const float at[3], CoopHorseMark *m) {
    float eye[3], to[3], proj[4] = {0};
    if (framepace_loading_ui() || framepace_paused() || framepace_menu_ui() || framepace_in_event() || freecam_active() ||
        !freecam_game_view(eye, to)) return false;
    rt_world_projection(proj);
    if (!(proj[0] > 1e-4f && proj[1] > 1e-4f)) return false;
    float f[3] = {to[0] - eye[0], to[1] - eye[1], to[2] - eye[2]}, fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1e-4f) return false;
    for (int i = 0; i < 3; i++) f[i] /= fl;
    float rl = sqrtf(f[0] * f[0] + f[2] * f[2]);
    if (rl < 1e-4f) return false;
    float r[2] = {-f[2] / rl, f[0] / rl}, u[3] = {-r[1] * f[1], r[1] * f[0] - r[0] * f[2], r[0] * f[1]};
    float d[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    float z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (z < 0.5f) return false;
    float x = (d[0] * r[0] + d[2] * r[1]) / (z * proj[0] * proj[1]), y = (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / (z * proj[0]);
    if (fabsf(x) > 1 || fabsf(y) > 1) return false;
    m->sx = x * 0.5f + 0.5f, m->sy = 0.5f - y * 0.5f, m->aspect = proj[1];
    return true;
}
static void hm_show(uint64_t now) {
    CoopHorseMark out[COOP_MAX_PLAYERS];
    char area[96];
    int n = 0, partner = coop_net_partner_id();
    local_area(area, sizeof area);
    uint32_t heard = coop_net_players(HM_SILENT_S);
    float me[3];
    bool have_me = player_pos(me) != 0;
    for (int p = 0; p < COOP_MAX_PLAYERS; p++) {
        if (!hm[p].got_ns) continue;
        if (!(heard >> p & 1) || now - hm[p].got_ns > (uint64_t)(HM_SILENT_S * 1e9)) {
            if (hm[p].t.out) LOG("[seamless] horsemap: nothing heard of player %d: their horse is no longer shown\n", p);
            memset(&hm[p], 0, sizeof hm[p]);
            continue;
        }
        if (!hm[p].t.out || strcmp(area, "MainField")) continue;  // (a shrine's map is not the one the horse is on)
        CoopHorseMark *m = &out[n++];
        memset(m, 0, sizeof *m);
        m->pid = p, m->tint = coop_net_player_tint(p), m->ridden = hm[p].t.ridden;
        memcpy(m->pos, hm[p].t.pos, 12);
        memcpy(m->name, hm[p].t.name, sizeof m->name);
        if (!coop_net_player_name(p, m->owner, sizeof m->owner) || !m->owner[0]) snprintf(m->owner, sizeof m->owner, "P%d", p + 1);
        CoopHorse h;  // the copy of it that stands in our world, if any: its own place, every frame
        double age = 99;
        coop_net_view(p == partner ? -1 : p);
        bool near = coop_net_remote_horse(&h, &age) && age < 1.0 && (h.flags & COOP_HORSE_SHOWN) && horse_body_name(h.body);
        coop_net_view(-1);
        float at[3] = {h.mtx[3], h.mtx[7], h.mtx[11]};
        if (!near || !have_me || dist3(at, m->pos) > 25.0f || (m->dist = dist3(at, me)) > HM_LABEL_M) continue;
        at[1] += m->ridden ? 1.1f : 2.4f;  // (ridden: on its flank, its rider's name is above)
        m->label = hm_screen(at, m);
    }
    hm_store(out, n);
}
static void horsemap_frame(uint64_t now) {
    if (!horsemap_on() || !coop_net_on() || !local_in_world()) { hm_store(NULL, 0); return; }
    hm_tell(now);
    hm_show(now);
}
static void horsemap_cmd(ControlReply *r) {  // coop horsemap (dev)
    int32_t index = -1;
    float p[3] = {0};
    char name[COOP_HORSE_NAME] = "";
    gdt_get_s32("Horse_ActiveIndex", &index);
    bool pos = hm_pos(p), named = hm_name(index, name);
    LOG("[seamless] horsemap (dev): ours %d, place %d (%.1f %.1f %.1f), name %d (%d bytes)\n", (int)index, pos, p[0], p[1], p[2], named, (int)strlen(name));
    control_field_num(r, "ours", index), control_field_num(r, "place", pos), control_field_num(r, "named", named);
    control_field_num(r, "shown", coop_horse_marks(NULL, 0));
}
RT_ON_RESET(seamless_horsemap_reset) {
    memset(hm, 0, sizeof hm), memset(&hm_sent, 0, sizeof hm_sent);
    hm_next_ns = hm_told_ns = 0;
    hm_store(NULL, 0);
}
