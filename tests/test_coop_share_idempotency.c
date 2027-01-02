// Unit tests for generic co-op share reward idempotency (runtime/coop/world.inc + runtime/coop/gate.inc):
//   A1: EV_WORLD already-set bool flag skips duplicate rewards for all flags (including hashid==0 quest/story flags)
//   A2: menu_share_q deduplicates story/quest items already granted by our own event while preserving multi-item queues
//   A3: world_flag_open_acq priority prevents low-priority same-tick flags from evicting reward flags, and
//       Obj_DungeonClearSeal only attaches to Clear_Dungeon* without losing the pouch delta in pouch_prev
//   A4: peer_clear_name reset + per-origin isolation + eager orb_enter seeding before peer events
//
// Build & run:
//   clang -O1 -Wall -Wno-unused-function -Iruntime tests/test_coop_share_idempotency.c -o test_coop_share_idempotency.exe
//   ./test_coop_share_idempotency.exe

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "control_cells.h"
#include "coop_net.h"
#include "coop_switch.h"
#define COOP_COMMON_MATH_ONLY
#include "coop/coop_common.h"

// Minimal zlib crc32 shim so world.inc compiles standalone without -lz.
typedef unsigned char Bytef;
typedef unsigned int uInt;
typedef unsigned long uLong;
static uLong crc32(uLong crc, const Bytef *buf, uInt len) {
    uLong c = crc ^ 0xfffffffful;
    for (uInt i = 0; i < len; i++) {
        c ^= buf[i];
        for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xedb88320ul & (uLong)-(long)(c & 1));
    }
    return c ^ 0xfffffffful;
}

#define LOG(...) (0 ? printf(__VA_ARGS__) : 0)
#define PROC_UNIT 0x20
#define PROC_ID 0x60
#define PROC_STATE 0x18
#define UNIT_ID 0x08
#define UNIT_ACTOR 0x10
#define ACTOR_MTX 0x180
#define ENEMY_FLAGS 0x685
#define ENEMY_SKIP_AI 0x04
#define ENEMY_LIFE 0x848
#define ACTOR_DELETE_REASON 1
#define RIGID_BODY_VT 0x7001b87b20ull
#define A_SAFESTRING_VT_SLOT ((uint64_t)(uintptr_t)&fake_safestring_vt_slot)
#define REVIVE_MIN_M 5.0f

typedef struct { uint64_t x[31]; } Cpu;

static uint8_t fake_mem[524288];
static size_t fake_bump = 0x100;
static uint64_t fake_gdt_mgr_slot;
static uint64_t fake_pouch_mgr_slot;
static uint64_t fake_pinfo_slot;
static uint64_t fake_safestring_vt_slot;
static uint64_t fake_screen_mgr_slot;
static uint64_t fake_getdemo_data_slot;

static bool in_guest(uint64_t a) {
    return (a >= (uint64_t)(uintptr_t)fake_mem && a < (uint64_t)(uintptr_t)(fake_mem + sizeof fake_mem)) ||
           a == (uint64_t)(uintptr_t)&fake_gdt_mgr_slot ||
           a == (uint64_t)(uintptr_t)&fake_pouch_mgr_slot ||
           a == (uint64_t)(uintptr_t)&fake_pinfo_slot ||
           a == (uint64_t)(uintptr_t)&fake_safestring_vt_slot ||
           a == (uint64_t)(uintptr_t)&fake_screen_mgr_slot ||
           a == (uint64_t)(uintptr_t)&fake_getdemo_data_slot;
}
static uint64_t fake_alloc(size_t n) {
    n = (n + 15u) & ~(size_t)15u;
    assert(fake_bump + n <= sizeof fake_mem);
    uint64_t p = (uint64_t)(uintptr_t)(fake_mem + fake_bump);
    memset(fake_mem + fake_bump, 0, n);
    fake_bump += n;
    return p;
}
static void *hle_alloc(size_t n) { return (void *)(uintptr_t)fake_alloc(n); }

static uint8_t LD8(uint64_t a) { assert(in_guest(a)); return *(const uint8_t *)(uintptr_t)a; }
static void ST8(uint64_t a, uint8_t v) { assert(in_guest(a)); *(uint8_t *)(uintptr_t)a = v; }
static uint32_t LD32(uint64_t a) { assert(in_guest(a)); uint32_t v; memcpy(&v, (const void *)(uintptr_t)a, 4); return v; }
static void ST32(uint64_t a, uint32_t v) { assert(in_guest(a)); memcpy((void *)(uintptr_t)a, &v, 4); }
static uint64_t LD64(uint64_t a) {
    if (a == 0x7001e374b8ull || a == 0x7001d67960ull) return 0;  // A_SCREEN_MGR / A_GETDEMO_DATA_SLOT
    assert(in_guest(a));
    uint64_t v; memcpy(&v, (const void *)(uintptr_t)a, 8); return v;
}
static void ST64(uint64_t a, uint64_t v) { assert(in_guest(a)); memcpy((void *)(uintptr_t)a, &v, 8); }
static float LDF32(uint64_t a) { assert(in_guest(a)); float v; memcpy(&v, (const void *)(uintptr_t)a, 4); return v; }

static uint64_t fake_now_ns = 100000000000ull;
static uint64_t plat_now_ns(void) { return fake_now_ns; }


// Synthetic game state controls
static char fake_area_name[96] = "MainField";
static bool fake_in_world = true;
static bool fake_paused = false;
static bool fake_spawn_hold = false;
static bool fake_in_event = false;
static bool fake_shared_prog = false;
static bool fake_shared_inv = false;
static bool fake_shared_rupees = false;
static bool fake_oneworld = false;
static int32_t fake_rupees = 500;
static int32_t fake_smallkeys = 0;

static struct { uint64_t placed_since_ns; float vertical; } last_local = {1ull, 0.0f};
static struct { bool pending; uint64_t since_ns; } revive;
static bool fake_dbag;
static bool dbag_returning(void) { return fake_dbag; }  // (seamless_deathbag.inc)
int coop_net_my_id(void) { return 2; }
static int local_anim_now = 0;
static uint64_t local_chest_open_ns = 0;

// Enemy stubs referenced by gate.inc
static struct Enemy { uint32_t hash, unit_id; uint64_t actor; int32_t last, base; bool mine, spawned; uint64_t erag_wait_ns, peer_hit_ns, peer_dead_ns; char name[32]; } enemies[4];
static int enemy_count = 0;
static bool enemy_alive(const struct Enemy *e) { return e->actor && e->last > 0; }
static uint64_t enemy_body(uint64_t a) { return a; }
static const char *enemy_map_name(const struct Enemy *e) { return e->name; }

// Synthetic GDT bool store
#define FAKE_BOOLS_MAX 2048
static struct { char name[96]; uint32_t crc; uint8_t val; } fake_bools[FAKE_BOOLS_MAX];
static int fake_bool_n;

static void fake_gdt_set(const char *name, bool val) {
    uint32_t crc = (uint32_t)crc32(0, (const Bytef *)name, (uInt)strlen(name));
    for (int i = 0; i < fake_bool_n; i++) {
        if (fake_bools[i].crc == crc) {
            fake_bools[i].val = val ? 1 : 0;
            return;
        }
    }
    assert(fake_bool_n < FAKE_BOOLS_MAX);
    snprintf(fake_bools[fake_bool_n].name, sizeof fake_bools[0].name, "%s", name);
    fake_bools[fake_bool_n].crc = crc;
    fake_bools[fake_bool_n].val = val ? 1 : 0;
    fake_bool_n++;
}
static int gdt_get_bool(const char *name) {
    uint32_t crc = (uint32_t)crc32(0, (const Bytef *)name, (uInt)strlen(name));
    for (int i = 0; i < fake_bool_n; i++)
        if (fake_bools[i].crc == crc) return fake_bools[i].val;
    return -1;
}
static bool gdt_get_s32(const char *name, int32_t *out) { (void)name; if (out) *out = 0; return false; }
static bool gdt_set_s32(Cpu *c, const char *name, int32_t val) { (void)c, (void)name, (void)val; return false; }

// Synthetic Pouch (linked list at fake_pouch_mgr + 0x68 matching gate.inc::pouch_read)
#define FAKE_POUCH_SLOTS 32
static struct {
    char name[64];
    int32_t type;
    int32_t count;
    uint64_t item_addr;
    uint64_t name_addr;
} fake_pouch[FAKE_POUCH_SLOTS];
static int fake_pouch_n;

static void fake_pouch_rebuild_list(void) {
    uint64_t mgr = fake_pouch_mgr_slot;
    uint64_t head = mgr + 0x68;
    uint64_t prev = head;
    for (int i = 0; i < fake_pouch_n; i++) {
        if (fake_pouch[i].count <= 0) continue;
        uint64_t item = fake_pouch[i].item_addr;
        uint64_t node = item + 8;
        ST32(item + 0x18, (uint32_t)fake_pouch[i].type);
        ST32(item + 0x20, (uint32_t)fake_pouch[i].count);
        ST64(item + 0x30, fake_pouch[i].name_addr);
        ST64(prev + 8, node);
        prev = node;
    }
    ST64(prev + 8, head);
}
static void fake_pouch_set(const char *name, int32_t count) {
    // Use stackable type 8 (materials/key items) so count == value directly,
    // or expand armor/weapon entries when testing multiple unstackable pieces.
    bool unstackable = !strncmp(name, "Armor_", 6) || !strncmp(name, "Weapon_", 7);
    if (!unstackable) {
        for (int i = 0; i < fake_pouch_n; i++) {
            if (!strcmp(fake_pouch[i].name, name)) {
                fake_pouch[i].count = count;
                fake_pouch_rebuild_list();
                return;
            }
        }
        assert(fake_pouch_n < FAKE_POUCH_SLOTS);
        int idx = fake_pouch_n++;
        snprintf(fake_pouch[idx].name, sizeof fake_pouch[0].name, "%s", name);
        fake_pouch[idx].type = 8;
        fake_pouch[idx].count = count;
        fake_pouch[idx].item_addr = fake_alloc(0x40);
        fake_pouch[idx].name_addr = fake_alloc(64);
        memcpy((void *)(uintptr_t)fake_pouch[idx].name_addr, name, strlen(name) + 1);
        fake_pouch_rebuild_list();
        return;
    }
    // Remove existing entries for this unstackable item, then append `count` entries of type 1
    for (int i = 0; i < fake_pouch_n; i++)
        if (!strcmp(fake_pouch[i].name, name)) fake_pouch[i].count = 0;
    for (int c = 0; c < count; c++) {
        assert(fake_pouch_n < FAKE_POUCH_SLOTS);
        int idx = fake_pouch_n++;
        snprintf(fake_pouch[idx].name, sizeof fake_pouch[0].name, "%s", name);
        fake_pouch[idx].type = 1;
        fake_pouch[idx].count = 1;
        fake_pouch[idx].item_addr = fake_alloc(0x40);
        fake_pouch[idx].name_addr = fake_alloc(64);
        memcpy((void *)(uintptr_t)fake_pouch[idx].name_addr, name, strlen(name) + 1);
    }
    fake_pouch_rebuild_list();
}
static int32_t fake_pouch_get(const char *name) {
    int32_t total = 0;
    for (int i = 0; i < fake_pouch_n; i++)
        if (!strcmp(fake_pouch[i].name, name) && fake_pouch[i].count > 0)
            total += (fake_pouch[i].type == 2 || fake_pouch[i].type >= 7) ? fake_pouch[i].count : 1;
    return total;
}
static void fake_pouch_add_direct(const char *name, int32_t delta) {
    fake_pouch_set(name, fake_pouch_get(name) + delta);
}

// Synthetic outbound event capture + inbound event queue
#define CAP_MAX 64
static struct { uint16_t type; int len; uint8_t data[COOP_EVENT_DATA]; } sent_ev[CAP_MAX];
static int sent_ev_n;

static struct { uint16_t type; int len; int origin; uint8_t data[COOP_EVENT_DATA]; } in_ev[CAP_MAX];
static int in_ev_head, in_ev_tail;

static void fake_in_push(uint16_t type, const void *data, int len, int origin) {
    assert(in_ev_tail < CAP_MAX && len <= COOP_EVENT_DATA);
    in_ev[in_ev_tail].type = type;
    in_ev[in_ev_tail].len = len;
    in_ev[in_ev_tail].origin = origin;
    memcpy(in_ev[in_ev_tail].data, data, (size_t)len);
    in_ev_tail++;
}

// Required host / coop runtime stubs
float test_warp_hour(bool *held) { if (held) *held = false; return 12.0f; }
void test_warp_set_hour(float hour) { (void)hour; }
static bool local_in_world(void) { return fake_in_world; }
static bool local_paused(void) { return fake_paused; }
static bool spawn_hold(void) { return fake_spawn_hold; }
static bool framepace_in_event(void) { return fake_in_event; }
const char *framepace_event_name(void) { return ""; }
static uint64_t player_info_ptr(void) { return fake_pinfo_slot; }
static bool player_pos(float out[3]) {
    memcpy(out, (const void *)(uintptr_t)(fake_pinfo_slot + 0x88), 12);
    return true;
}
static uint32_t local_area(char *out, size_t cap) {
    if (out && cap) snprintf(out, cap, "%s", fake_area_name);
    return (uint32_t)crc32(0, (const Bytef *)fake_area_name, (uInt)strlen(fake_area_name));
}

bool coop_net_on(void) { return true; }
bool coop_net_is_host(void) { return false; }
void coop_net_set_hour(float h) { (void)h; }
bool coop_net_remote_hour(float *h, double *age) { (void)h, (void)age; return false; }
int coop_net_partner_id(void) { return 0; }
void coop_net_view(int pid) { (void)pid; }
bool coop_net_get_remote(CoopState *out, double *age) {
    memset(out, 0, sizeof *out);
    if (age) *age = 0.0;
    return false;
}
uint32_t coop_net_players(double max_age) { (void)max_age; return 0; }
uint32_t coop_net_world_players(double max_age) { (void)max_age; return 0; }
bool coop_net_send_event(uint16_t type, const void *data, int len) {
    if (sent_ev_n < CAP_MAX && len <= COOP_EVENT_DATA) {
        sent_ev[sent_ev_n].type = type;
        sent_ev[sent_ev_n].len = len;
        memcpy(sent_ev[sent_ev_n].data, data, (size_t)len);
        sent_ev_n++;
    }
    return true;
}
bool coop_net_send_event_to(int pid, uint16_t type, const void *data, int len) {
    (void)pid;
    return coop_net_send_event(type, data, len);
}
bool coop_net_next_event_from(uint16_t *type, void *data, int *len, int *origin) {
    if (in_ev_head >= in_ev_tail) return false;
    *type = in_ev[in_ev_head].type;
    *len = in_ev[in_ev_head].len;
    *origin = in_ev[in_ev_head].origin;
    memcpy(data, in_ev[in_ev_head].data, (size_t)in_ev[in_ev_head].len);
    in_ev_head++;
    return true;
}

static bool beast_on(void) { return true; }
static void castle_named(void) {}
static void memories_named(void) {}
static bool castle_flag_private(const char *n) { (void)n; return false; }
static bool castle_whole(const float a[3], const float b[3]) { (void)a, (void)b; return false; }
static bool castle_item_own(const char *n) { (void)n; return false; }
struct WBonus;
static void wb_life_fix(Cpu *c, const char *n, const struct WBonus *b);
static bool shared_prog_on(void) { return fake_shared_prog; }
static bool shared_inv_on(void) { return fake_shared_inv; }
static bool shared_rupees_on(void) { return fake_shared_rupees; }
static bool sharedinv_handles_name(const char *n) { return (fake_shared_inv || fake_oneworld) && strncmp(n, "CurrentRupee", 12) && strncmp(n, "SmallKey", 8); }
static int32_t sinv_pouch_remove(Cpu *c, const char *name, int32_t count);
static void drop_pouch_now(const char *n) { (void)n; }
static void sharedinv_note_applied(const char *n, int32_t d) { (void)n, (void)d; }
static void sharedinv_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void sharedinv_dish_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void sinv_loc_peer(const char *f) { (void)f; }
static bool sinv_travel_peer(const char *f, const float p[3], const float m[3]) { (void)f, (void)p, (void)m; return false; }
static bool sinv_rupee_now(int32_t *out) { if (out) *out = fake_rupees; return true; }
static bool sinv_rupee_set(Cpu *c, int32_t target, int32_t *after) {
    (void)c;
    fake_rupees = target;
    if (after) *after = fake_rupees;
    return true;
}
static bool enemyloot_on(void) { return fake_oneworld; }
static bool fruitzone_on(void) { return false; }
static bool fardeath_on(void) { return enemy_count > 0; }
static void fardead_add(uint32_t h) { (void)h; }
static bool coop_save_busy(void) { return false; }
static bool gdtq_put(const char *n, bool s, int32_t v) { (void)n, (void)s, (void)v; return false; }
static bool event_running(void) { return fake_in_event; }
static bool beast_appear_from_partner(Cpu *c, const char *f, uint32_t a, uint32_t h) { (void)c, (void)f, (void)a, (void)h; return false; }
static bool event_start(Cpu *c, uint64_t a, const char *f, const char *e) { (void)c, (void)a, (void)f, (void)e; return false; }
static bool event_start_args(Cpu *c, uint64_t a, const char *f, const char *e, const char *sn, const char *sv, const char *bn, bool bv) {
    (void)c, (void)a, (void)f, (void)e, (void)sn, (void)sv, (void)bn, (void)bv;
    return false;
}
static bool local_chest_opening(uint64_t ns) { (void)ns; return false; }
static uint64_t fake_spawn_ret;
static int walk_actors(Cpu *c, bool (*pred)(const char *), void (*fn)(Cpu *, uint64_t, const char *, void *), void *ctx) {
    (void)c, (void)pred, (void)fn, (void)ctx;
    return 0;
}
static float actor_dist(uint64_t a, const float p[3], float out[3]) { (void)a, (void)p; out[0] = out[1] = out[2] = 0; return 0; }
static uint32_t actor_hash(Cpu *c, uint64_t a) { (void)c, (void)a; return 0; }
static bool despawn_now(Cpu *c, uint64_t a, int r) { (void)c, (void)a, (void)r; return false; }
static uint64_t spawn_now(Cpu *c, const char *n, const float p[3]) { (void)c, (void)n, (void)p; return fake_spawn_ret; }
static void play_anim(Cpu *c, uint64_t a, const char *n, int s) { (void)c, (void)a, (void)n, (void)s; }
static void as_list(Cpu *c, uint64_t a, char *out, size_t cap) { (void)c, (void)a; if (out && cap) out[0] = 0; }
static uint64_t as_layer_rec(uint64_t a, int l, int s) { (void)a, (void)l, (void)s; return 0; }
static const char *as_layer_name(uint64_t r) { (void)r; return ""; }
static void player_as_name(Cpu *c, uint64_t a, char *out, size_t cap) { (void)c, (void)a; if (out && cap) out[0] = 0; }
static uint64_t ew_weapon(uint64_t a, int k, char *n, size_t c) { (void)a, (void)k, (void)n, (void)c; return 0; }
static bool story_own(const char *f) { (void)f; return false; }
static bool monk_share_on(void) { return true; }
static bool revive_on(void) { return false; }
static bool downed_active(void) { return false; }
static bool fake_downed, fake_live_item;
static bool downed_is_alive(void) { return !fake_downed; }
static int respawn_mode(void) { return 2; }
static bool looks_world_ray(Cpu *c, const float f[3], const float t[3], float h[3]) { (void)c, (void)f, (void)t, (void)h; return false; }
uint64_t control_cell_addr(const ControlCell *cell) { (void)cell; return 0; }
bool control_mem_poke(uint64_t addr, const void *src, size_t len) { (void)addr, (void)src, (void)len; return false; }
const ControlCell control_cell_player_pos = {0};

// Event handler stubs referenced by gate.inc
static void korok_seen(Cpu *c, uint64_t a, const char *n, uint32_t h, const char *f, const float p[3]) { (void)c, (void)a, (void)n, (void)h, (void)f, (void)p; }
static void korok_found(const char *f, uint32_t h, const float p[3]) { (void)f, (void)h, (void)p; }
static bool korok_share_hold(Cpu *c, const void *w) { (void)c, (void)w; return false; }
static bool korok_hold_item(const void *it) { (void)it; return false; }
static void korok_cancel(uint32_t h) { (void)h; }
static void korok_note_shared(uint32_t h) { (void)h; }
static void korok_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void switch_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void switch_hit_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void story_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void story_ack_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void storyreq_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void objects_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void pvp_areafx_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void drops_ev(Cpu *c, uint16_t t, const uint8_t *d, int l) { (void)c, (void)t, (void)d, (void)l; }
static bool drops_owns_gain(const char *n, uint64_t now) { (void)n, (void)now; return false; }
static void beast_rot_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void gyro_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void ice_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void tree_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void tree_hit_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void tree_live_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void trunk_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void critter_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void fire_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void grassfire_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void lightning_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void swordbolt_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void waterpuz_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void beam_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void dragon_ev(const void *d, int l) { (void)d, (void)l; }
static void foodbuff_ev(const void *d, int l) { (void)d, (void)l; }
static void sharedinv_upgrades_opt_ev(const void *d, int l) { (void)d, (void)l; }
static void mapmark_ev(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void ping_ev(Cpu *c, const uint8_t *d, int l, int o) { (void)c, (void)d, (void)l, (void)o; }
static bool fruit_flag_rx(Cpu *c, uint64_t a, const char *f) { (void)c, (void)a, (void)f; return false; }
static bool fruit_flag_send(const char *f, uint32_t h, const float *m) { (void)f, (void)h, (void)m; return false; }
static void fruit_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void downed_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void gone_event(Cpu *c, const uint8_t *d, int l) { (void)c, (void)d, (void)l; }
static void gone_quiet(const char *f) { (void)f; }
static void enemyweapon_event(const uint8_t *d, int l) { (void)d, (void)l; }
static void ewloose_event(const uint8_t *d, int l) { (void)d, (void)l; }
static void hostsave_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void rest_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void bullet_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void party_ev(const uint8_t *d, int l, int o) { (void)d, (void)l, (void)o; }
static void arrow_fly_ev(const uint8_t *d, int l) { (void)d, (void)l; }
static void wildlife_event(Cpu *c, uint16_t t, const uint8_t *d, int l, int o) { (void)c, (void)t, (void)d, (void)l, (void)o; }
static void fauna_event(Cpu *c, const uint8_t *d, int l, int o) { (void)c, (void)d, (void)l, (void)o; }
static void dish_event(uint16_t t, const uint8_t *d, int l, int o) { (void)t, (void)d, (void)l, (void)o; }
bool coop_chest_shut_ok(const CoopChestShut *e) { (void)e; return true; }
bool coop_shrine_door_ok(const CoopShrineDoor *e) { (void)e; return true; }
bool coop_shrine_ride_ok(const CoopShrineRide *e) { (void)e; return true; }

// Guest call interceptor for A_GDT_SET_BOOL_EX, A_POUCH_ADD, A_MAP_NAME_NOW, A_SMALLKEY_GET/ADD
static uint64_t fake_map_name_obj;
static bool fake_pouch_full;
static void guest_call(Cpu *c, uint64_t fn) {
    if (fn == 0x7000bc162cull) {  // A_GDT_SET_BOOL_EX
        const char *name = (const char *)(uintptr_t)LD64(c->x[2] + 8);
        fake_gdt_set(name, (c->x[1] & 1) != 0);
        c->x[0] = 1;
    } else if (fn == 0x7000e81250ull) {  // A_POUCH_ADD
        const char *name = (const char *)(uintptr_t)LD64(c->x[0] + 8);
        int32_t count = (int32_t)(uint32_t)c->x[1];
        if (!fake_pouch_full) fake_pouch_add_direct(name, count);
    } else if (fn == 0x70012082f8ull) {  // A_MAP_NAME_NOW
        c->x[0] = fake_map_name_obj;
    } else if (fn == 0x7000d39620ull) {  // A_SMALLKEY_GET
        c->x[0] = (uint64_t)(uint32_t)fake_smallkeys;
    } else if (fn == 0x7000d39960ull) {  // A_SMALLKEY_ADD
        fake_smallkeys += (int32_t)(uint32_t)c->x[1];
    } else if (fn == 0x7000e7aee0ull || fn == 0x70013e8bccull) {
        c->x[0] = 0;
    }
}

// Redirect world.inc / gate.inc guest address macros to our synthetic slots
#include "../runtime/coop/world.inc"
#undef A_GDT_MGR
#define A_GDT_MGR ((uint64_t)(uintptr_t)&fake_gdt_mgr_slot)
#undef A_POUCH_MGR
#define A_POUCH_MGR ((uint64_t)(uintptr_t)&fake_pouch_mgr_slot)

// Forward-match signatures needed by gate.inc (since korok_share_hold/korok_hold_item took void* above)
#define korok_share_hold korok_share_hold_real
#define korok_hold_item korok_hold_item_real
static bool korok_share_hold_real(Cpu *c, const EvWorld *w) { (void)c, (void)w; return false; }
static bool korok_hold_item_real(const EvItem *it) { (void)it; return false; }

static bool hostsave_on(void) { return false; }
static void dbag_forget(void) {}
static void dbag_soon(void) {}
static bool fake_group_load;
static bool op_save_chosen(void) { return fake_group_load; }  // (seamless_onepouch.inc)
static void op_new_pouch(void) {}
static void bl_new_pouch(void) {}
static bool fake_bl_takes;
static bool bl_takes(void) { return fake_bl_takes; }  // (BAGLOG off here but for s17: tests/test_seamless_onepouch.c has it on)
static struct { char place[80], name[48]; int32_t count; bool once; } claimed[16];
static int claimed_n;
static void bl_claim(const char *place, const char *name, int32_t count, bool once, uint64_t now) {
    (void)now;
    snprintf(claimed[claimed_n].place, sizeof claimed[0].place, "%s", place), snprintf(claimed[claimed_n].name, sizeof claimed[0].name, "%s", name);
    claimed[claimed_n].count = count, claimed[claimed_n++].once = once;
}
static void op_forget(void) {}
static bool reload_guard(void) { return false; }
static int gdt_get_bool_at(uint32_t *at, uint32_t crc, const char *name) { (void)at, (void)crc; return gdt_get_bool(name); }
static bool hostsave_prohib_ours(void) { return false; }  // (Seamless: hostsave.inc is not part of this test)
// Stand-ins for weaponbonus.inc (included by gate.inc)
#include "control.h"
static uint64_t boot_mem(uint64_t *p, uint64_t size) { return *p ? *p : (*p = (uint64_t)(uintptr_t)hle_alloc(size)); }
void control_fail(ControlReply *r, const char *fmt, ...) { (void)r, (void)fmt; }
#include "../runtime/coop/gate.inc"
// (Seamless: what the fork calls from here, out of these tests)
static bool sl_owe(const char *name, const struct WBonus *b) { (void)name, (void)b; return false; }
static bool respawn_fade_on(void) { return false; }
static void sb_back(uint64_t now) { (void)now; }
static void sb_died(Cpu *c, uint64_t now) { (void)c, (void)now; }
static bool sb_stay(Cpu *c, const float there[3], const float here[3], float d, uint64_t now) { (void)c, (void)there, (void)here, (void)d, (void)now; return false; }
static void beastwp_event(const uint8_t *data, int len) { (void)data, (void)len; }  // (beastwp.inc is not in this test)
// (BOTW Seamless Coop) the journal hooks gate.inc calls: off here, the upstream behaviour is what this test checks
// (tests/test_seamless_progress.c tests the journal).
static bool seamless_prog_on(void) { return false; }
static bool seamless_story_flag(const char *f) { return strlen(f) > 7 && !strcmp(f + strlen(f) - 7, "_Finish"); }
static bool seamless_event(Cpu *c, uint16_t type, const uint8_t *data, int len, int origin) {
    (void)c, (void)type, (void)data, (void)len, (void)origin;
    return false;
}
static bool attempt_keep(void) { return false; }  // (tests/test_seamless_attempts.c)
static void seamless_note_local(const char *flag, uint32_t hashid, const EvItem *items, int n, int32_t rupees) {
    (void)flag, (void)hashid, (void)items, (void)n, (void)rupees;
}
static bool seamless_live_hold(const EvWorld *w, int origin) { (void)w, (void)origin; return false; }
static bool fake_seamless_money;
static bool seamless_money_on(void) { return fake_seamless_money; }
static bool seamless_money_receive(const EvWorld *w, int origin) { (void)w; (void)origin; return false; }
static bool seamless_live_item(const EvItem *it, int origin) { (void)it, (void)origin; return fake_live_item; }
static void korok_hold_of(int o, bool keep) { (void)o, (void)keep; }
static void seamless_note_peer(const char *flag, uint32_t hashid, int origin) { (void)flag, (void)hashid, (void)origin; }
static void seamless_note_peer_item(const char *name, int32_t count, int origin) { (void)name, (void)count, (void)origin; }
static void seamless_note_peer_bonus(const char *name, int32_t count, int origin, const struct WBonus *b) { (void)name, (void)count, (void)origin, (void)b; }
static bool seamless_flag_private(const char *actor) { (void)actor; return false; }
#include "coop_ownflags.h"
static bool seamless_flag_own(const char *flag) { return own_flag_name(flag); }
static bool own_flags_on(void) { return true; }
static bool seamless_placed_own(const char *flag) { return own_sword_placed(flag); }
static bool own_sword_item(const char *item) { return !strcmp(item, "Weapon_Sword_070"); }

// Drive world_flags() cleanly in unit tests via a programmable hook
static bool fake_world_flags_trigger;
static const char *fake_wf_flag;
static uint32_t fake_wf_hash;
static void world_flags(uint64_t now, const float *me) {
    if (fake_world_flags_trigger && fake_wf_flag) {
        fake_world_flags_trigger = false;
        world_flag_open_acq(fake_wf_flag, fake_wf_hash, now, me);
    }
}

static void reset_env(void) {
    memset(fake_mem, 0, sizeof fake_mem);
    fake_bump = 0x100;
    fake_bool_n = 0;
    fake_pouch_n = 0;
    sent_ev_n = 0;
    in_ev_head = in_ev_tail = 0;
    fake_now_ns = 100000000000ull;
    snprintf(fake_area_name, sizeof fake_area_name, "MainField");
    fake_in_world = true;
    fake_paused = false;
    fake_spawn_hold = false;
    fake_in_event = false;
    fake_shared_prog = false;
    fake_shared_inv = false;
    fake_shared_rupees = false;
    fake_oneworld = false;
    fake_rupees = 500;
    fake_smallkeys = 0;
    fake_world_flags_trigger = false;
    fake_wf_flag = NULL;
    fake_wf_hash = 0;

    fake_gdt_mgr_slot = fake_alloc(0x1000);
    fake_pouch_mgr_slot = fake_alloc(0x100);
    fake_pinfo_slot = fake_alloc(0x100);
    fake_safestring_vt_slot = fake_alloc(0x40);
    fake_map_name_obj = fake_alloc(0x40);
    ST64(fake_map_name_obj + 8, fake_map_name_obj + 0x10);
    fake_pouch_rebuild_list();

    world_mem = 0;
    pickup_win_mem = 0;
    getdemo_dlg_mem = 0;
    world_reset();
    share_boot_reset();
    memset(applied, 0, sizeof applied);
    applied_next = 0;
    session_world_flag_n = 0;
    named_n = 0;
    named_story();
}

static void send_peer_world_item(Cpu *c, int origin, const char *flag, uint32_t hashid,
                                 const char *item, int32_t count) {
    EvWorld w;
    memset(&w, 0, sizeof w);
    w.hashid = hashid;
    w.area = local_area(NULL, 0);
    snprintf(w.flag, sizeof w.flag, "%s", flag);
    world_event_from(c, EV_WORLD, (const uint8_t *)&w, (int)sizeof w, origin);
    if (item && count > 0) {
        EvItem it;
        memset(&it, 0, sizeof it);
        it.count = count;
        snprintf(it.name, sizeof it.name, "%s", item);
        world_event_from(c, EV_ITEM, (const uint8_t *)&it, (int)sizeof it, origin);
    }
}

// What world_frame runs once we are free again, over the settle time.
static void shares_frames(Cpu *c) {
    for (int i = 0; i < 2; i++) {
        menu_share_frame(c, fake_now_ns);
        sp_frame(c, fake_now_ns), sp_twin_frame(c);
        fake_now_ns += MENU_SHARE_SETTLE_NS + 1000ull;
    }
}

// A1: Any already-set EV_WORLD flag (including hashid==0 quest/story/beast flags with shared progression OFF)
// must never grant duplicate rewards.
static void test_a1_generic_flag_idempotency(void) {
    reset_env();
    Cpu cpu = {0};
    fake_shared_prog = false;

    // Case 1: Local player already got Zora Armor (Water_Relic_ArmorSend == 1, pouch has 1)
    fake_gdt_set("Water_Relic_ArmorSend", true);
    fake_pouch_set("Armor_006_Upper", 1);
    send_peer_world_item(&cpu, 0, "Water_Relic_ArmorSend", 0, "Armor_006_Upper", 1);
    assert(fake_pouch_get("Armor_006_Upper") == 1);

    // Case 2: Champion's Tunic already obtained locally
    fake_gdt_set("Kakariko001_GaveChampionShirt", true);
    fake_pouch_set("Armor_044_Upper", 1);
    send_peer_world_item(&cpu, 0, "Kakariko001_GaveChampionShirt", 0, "Armor_044_Upper", 1);
    assert(fake_pouch_get("Armor_044_Upper") == 1);

    // Case 3: Side-quest rupee reward already completed locally (shared progression OFF)
    fake_gdt_set("ZoraMini_DiveChallenge_Finish", true);
    fake_rupees = 600;
    send_peer_world_item(&cpu, 0, "ZoraMini_DiveChallenge_Finish", 0, FOUND_RUPEE_NAME, 100);
    assert(fake_rupees == 600);

    // Case 4: Non-far_quest progress flag (Clear_RemainsWater) already done locally
    fake_gdt_set("Clear_RemainsWater", true);
    fake_pouch_set("Obj_HeroSoul_Zora", 1);
    send_peer_world_item(&cpu, 0, "Clear_RemainsWater", 0, "Obj_HeroSoul_Zora", 1);
    assert(fake_pouch_get("Obj_HeroSoul_Zora") == 1);

    // Case 5: Negative test - flag NOT yet set locally (0) MUST still grant normally and flip flag to 1
    fake_gdt_set("Gerudo_Ch_Helmet_Finish", false);
    send_peer_world_item(&cpu, 0, "Gerudo_Ch_Helmet_Finish", 0, "Armor_022_Head", 1);
    assert(gdt_get_bool("Gerudo_Ch_Helmet_Finish") == 1);
    assert(fake_pouch_get("Armor_022_Head") == 1);

    printf("PASS test_a1_generic_flag_idempotency\n");
}

// A2: Story/quest items queued in menu_share_q while our own event runs must deduct what our own event granted,
// while preserving multiple legitimate queued rewards or paused map pickups.
static void test_a2_menu_share_event_dedup(void) {
    reset_env();
    Cpu cpu = {0};

    // Subcase 1: Partner finishes Zora King cutscene 1 s before us while our cutscene is still running (flag still 0)
    fake_gdt_set("Water_Relic_ArmorSend", false);
    fake_spawn_hold = true;
    fake_in_event = true;
    send_peer_world_item(&cpu, 0, "Water_Relic_ArmorSend", 0, "Armor_006_Upper", 1);
    assert(menu_share_n == 1);
    assert(fake_pouch_get("Armor_006_Upper") == 0);

    // Our own cutscene now awards the armor directly to our pouch
    fake_pouch_add_direct("Armor_006_Upper", 1);
    assert(fake_pouch_get("Armor_006_Upper") == 1);

    // Cutscene ends; settle and drain menu_share_q
    fake_spawn_hold = false;
    fake_in_event = false;
    menu_share_frame(&cpu, fake_now_ns);
    fake_now_ns += MENU_SHARE_SETTLE_NS + 1000ull;
    menu_share_frame(&cpu, fake_now_ns);
    assert(fake_pouch_get("Armor_006_Upper") == 1);

    // Subcase 2: Same race for quest rupees (wallet 500 -> 600 from our own cutscene -> must not become 700)
    fake_gdt_set("ZoraMini_ReliefSearch_Finish", false);
    fake_rupees = 500;
    fake_spawn_hold = true;
    fake_in_event = true;
    send_peer_world_item(&cpu, 0, "ZoraMini_ReliefSearch_Finish", 0, FOUND_RUPEE_NAME, 100);
    fake_rupees = 600;
    fake_spawn_hold = false;
    fake_in_event = false;
    menu_share_frame(&cpu, fake_now_ns);
    fake_now_ns += MENU_SHARE_SETTLE_NS + 1000ull;
    menu_share_frame(&cpu, fake_now_ns);
    assert(fake_rupees == 600);

    // Subcase 3: Two separate quest rewards for the same stackable item arrive during an UNRELATED cutscene:
    // neither was granted by our cutscene, so BOTH must be delivered (5 -> 7)
    fake_pouch_set("Item_Ore_A", 5);
    fake_gdt_set("RitoMini_Flint_Finish", false);
    fake_gdt_set("GoronMini_ImportGem_Finish", false);
    fake_spawn_hold = true;
    fake_in_event = true;
    send_peer_world_item(&cpu, 0, "RitoMini_Flint_Finish", 0, "Item_Ore_A", 1);
    send_peer_world_item(&cpu, 0, "GoronMini_ImportGem_Finish", 0, "Item_Ore_A", 1);
    assert(menu_share_n == 2);
    fake_spawn_hold = false;
    fake_in_event = false;
    menu_share_frame(&cpu, fake_now_ns);
    fake_now_ns += MENU_SHARE_SETTLE_NS + 1000ull;
    menu_share_frame(&cpu, fake_now_ns);
    assert(fake_pouch_get("Item_Ore_A") == 7);

    // Subcase 4: Two queued Item_Ore_A x1 while our own event grants 1 -> first is deduplicated, second still granted (7 -> 9)
    fake_gdt_set("Kakariko_Ch_004_Finish", false);
    fake_gdt_set("Kakariko_Ch_005_Finish", false);
    fake_spawn_hold = true;
    fake_in_event = true;
    send_peer_world_item(&cpu, 0, "Kakariko_Ch_004_Finish", 0, "Item_Ore_A", 1);
    send_peer_world_item(&cpu, 0, "Kakariko_Ch_005_Finish", 0, "Item_Ore_A", 1);
    fake_pouch_add_direct("Item_Ore_A", 1);  // our own event gave 1 (7 -> 8)
    fake_spawn_hold = false;
    fake_in_event = false;
    menu_share_frame(&cpu, fake_now_ns);
    fake_now_ns += MENU_SHARE_SETTLE_NS + 1000ull;
    menu_share_frame(&cpu, fake_now_ns);
    assert(fake_pouch_get("Item_Ore_A") == 9);

    // Subcase 5: Pause menu open (not an event), partner picks 3 placed mushrooms -> all 3 granted on close
    fake_pouch_set("Item_Mushroom_E", 10);
    fake_paused = true;
    fake_spawn_hold = false;
    fake_in_event = false;
    send_peer_world_item(&cpu, 0, "MainField_Item_Mushroom_E_101", 101, "Item_Mushroom_E", 1);
    send_peer_world_item(&cpu, 0, "MainField_Item_Mushroom_E_102", 102, "Item_Mushroom_E", 1);
    send_peer_world_item(&cpu, 0, "MainField_Item_Mushroom_E_103", 103, "Item_Mushroom_E", 1);
    fake_paused = false;
    shares_frames(&cpu);
    assert(fake_pouch_get("Item_Mushroom_E") == 13);

    printf("PASS test_a2_menu_share_event_dedup\n");
}

// A3: Same-tick flag priority keeps reward flags in `acq`, and Obj_DungeonClearSeal only binds to Clear_Dungeon*
// without losing its delta in pouch_prev.
static void test_a3_sender_flag_priority_and_orb_binding(void) {
    reset_env();
    Cpu cpu = {0};
    float pos[3] = {0, 0, 0};

    // Priority 1: Clear_Dungeon005 stays in `acq` when Dungeon_Clear_4 and CompleteTreasure_Dungeon005 flip same tick
    world_flag_open_acq("Clear_Dungeon005", 0, fake_now_ns, pos);
    world_flag_open_acq("Dungeon_Clear_4", 0, fake_now_ns, pos);
    world_flag_open_acq("CompleteTreasure_Dungeon005", 0, fake_now_ns, pos);
    assert(acq.open && !strcmp(acq.w.flag, "Clear_Dungeon005"));
    assert(sent_ev_n == 2);  // the two lower-priority flags were sent as flag-only EV_WORLD

    // Priority 2: Water_Relic_ArmorSend stays in `acq` when _Activated/_Ready flip same tick
    acq.open = false;
    sent_ev_n = 0;
    fake_now_ns += 500000000ull;
    world_flag_open_acq("Water_Relic_ArmorSend", 0, fake_now_ns, pos);
    world_flag_open_acq("Water_Relic_Activated", 0, fake_now_ns, pos);
    world_flag_open_acq("ZoraMini_HarvestingStone_Ready", 0, fake_now_ns, pos);
    assert(acq.open && !strcmp(acq.w.flag, "Water_Relic_ArmorSend"));
    assert(sent_ev_n == 2);

    // Priority 3: Higher-priority flag arriving second DOES replace a lower-priority flag
    acq.open = false;
    sent_ev_n = 0;
    fake_now_ns += 500000000ull;
    world_flag_open_acq("Water_Relic_Activated", 0, fake_now_ns, pos);
    world_flag_open_acq("Water_Relic_ArmorSend", 0, fake_now_ns, pos);
    assert(acq.open && !strcmp(acq.w.flag, "Water_Relic_ArmorSend"));
    assert(sent_ev_n == 1);

    // Orb binding guard: Obj_DungeonClearSeal only allowed on Clear_Dungeon*
    assert(acq_allows_item("Clear_Dungeon005", "Obj_DungeonClearSeal"));
    assert(!acq_allows_item("CompleteTreasure_Dungeon005", "Obj_DungeonClearSeal"));
    assert(!acq_allows_item("Dungeon_Clear_4", "Obj_DungeonClearSeal"));
    assert(!acq_allows_item("FindDungeon_1stClear", "Obj_DungeonClearSeal"));
    assert(acq_allows_item("Water_Relic_ArmorSend", "Armor_006_Upper"));

    // End-to-end pouch_prev preservation: orb arrives while CompleteTreasure_Dungeon005 is open,
    // must NOT bind to CompleteTreasure_Dungeon005 and MUST be captured when Clear_Dungeon005 flips next tick.
    reset_env();
    snprintf(fake_area_name, sizeof fake_area_name, "CDungeon/Dungeon005");
    fake_pouch_set("Obj_DungeonClearSeal", 3);
    // Establish baseline (first frame resets area_was, second frame snapshots pouch_prev at 3)
    fake_now_ns += 1000000000ull;
    world_frame(&cpu);
    fake_now_ns += 300000000ull;
    world_frame(&cpu);
    assert(pouch_prev_n >= 1);

    // CompleteTreasure_Dungeon005 opens right as orb increases 3 -> 4
    fake_pouch_set("Obj_DungeonClearSeal", 4);
    fake_world_flags_trigger = true;
    fake_wf_flag = "CompleteTreasure_Dungeon005";
    fake_wf_hash = 0;
    fake_now_ns += 300000000ull;
    world_frame(&cpu);
    assert(acq.open && !strcmp(acq.w.flag, "CompleteTreasure_Dungeon005"));
    assert(acq.n == 0);  // orb NOT attached to CompleteTreasure_Dungeon005

    // Next tick Clear_Dungeon005 turns on -> flushes CompleteTreasure_Dungeon005 (empty), captures orb x1!
    fake_world_flags_trigger = true;
    fake_wf_flag = "Clear_Dungeon005";
    fake_wf_hash = 0;
    fake_now_ns += 300000000ull;
    world_frame(&cpu);
    assert(acq.open && !strcmp(acq.w.flag, "Clear_Dungeon005"));
    assert(acq.n == 1 && !strcmp(acq.items[0].name, "Obj_DungeonClearSeal") && acq.items[0].count == 1);

    printf("PASS test_a3_sender_flag_priority_and_orb_binding\n");
}

// A4: peer_clear_name must clear on each EV_WORLD and isolate per origin; orb_enter seeds eagerly before peer events.
static void test_a4_orb_context_and_eager_entry(void) {
    reset_env();
    Cpu cpu = {0};

    // Step 1: Peer 0 clears Dungeon012 earlier (sets peer_clear_name = "Dungeon012")
    snprintf(fake_area_name, sizeof fake_area_name, "MainField");
    fake_gdt_set("Clear_Dungeon012", false);
    fake_pouch_set("Obj_DungeonClearSeal", 2);
    send_peer_world_item(&cpu, 0, "Clear_Dungeon012", 0, "Obj_DungeonClearSeal", 1);
    assert(fake_pouch_get("Obj_DungeonClearSeal") == 3);

    // Step 2: Enter Dungeon005 with 3 orbs. Immediately (within the same 250 ms tick window!) receive an older
    // peer's non-shrine flag carrying an orb -> peer_clear_name MUST be cleared (not stale "Dungeon012"),
    // so the orb goes into orb_wait.count (capped at 1, deduplicated against our own clear), NOT orb_wait.other!
    snprintf(fake_area_name, sizeof fake_area_name, "CDungeon/Dungeon005");
    fake_gdt_set("FindDungeon_1stClear", false);
    {
        EvWorld w;
        memset(&w, 0, sizeof w);
        w.area = local_area(NULL, 0);
        snprintf(w.flag, sizeof w.flag, "FindDungeon_1stClear");
        fake_in_push(EV_WORLD, &w, (int)sizeof w, 0);

        EvItem it;
        memset(&it, 0, sizeof it);
        it.count = 1;
        snprintf(it.name, sizeof it.name, "Obj_DungeonClearSeal");
        fake_in_push(EV_ITEM, &it, (int)sizeof it, 0);
    }
    // Note: advance only 10 ms (< 250 ms world_frame throttle) to test eager orb_enter seeding before peer events
    fake_now_ns += 10000000ull;
    world_frame(&cpu);
    assert(orb_enter.area == local_area(NULL, 0));
    assert(!strcmp(orb_enter.name, "Dungeon005"));
    assert(orb_enter.had == 3);
    assert(orb_wait.count == 1 && orb_wait.other == 0);

    // Local player finishes Dungeon005 themselves (3 -> 4), then exits to MainField -> must NOT get a 2nd orb (stays 4)
    fake_pouch_set("Obj_DungeonClearSeal", 4);
    snprintf(fake_area_name, sizeof fake_area_name, "MainField");
    fake_now_ns += 1000000000ull;
    world_frame(&cpu);
    assert(fake_pouch_get("Obj_DungeonClearSeal") == 4);

    // Step 3: Multi-player origin isolation of peer_clear_name:
    // Peer 1 sends Clear_Dungeon007 (while we are in Dungeon005), peer 2 interleaves another EV_WORLD,
    // then peer 1's EV_ITEM(Obj_DungeonClearSeal) arrives -> must still be recognized as Dungeon007 (other shrine).
    reset_env();
    snprintf(fake_area_name, sizeof fake_area_name, "CDungeon/Dungeon005");
    fake_pouch_set("Obj_DungeonClearSeal", 3);
    fake_shared_prog = true;
    fake_now_ns += 1000000000ull;
    world_frame(&cpu);
    assert(!strcmp(orb_enter.name, "Dungeon005") && orb_enter.had == 3);

    fake_gdt_set("Clear_Dungeon007", false);
    EvWorld w1;
    memset(&w1, 0, sizeof w1);
    w1.area = (uint32_t)crc32(0, (const Bytef *)"CDungeon/Dungeon007", 19);
    snprintf(w1.flag, sizeof w1.flag, "Clear_Dungeon007");
    world_event_from(&cpu, EV_WORLD, (const uint8_t *)&w1, (int)sizeof w1, 1);

    // Interleaved event from peer 2 must NOT clobber peer 1's peer_clear_name
    fake_gdt_set("MainField_Item_Fruit_A_999", false);
    EvWorld w2;
    memset(&w2, 0, sizeof w2);
    w2.hashid = 999;
    w2.area = local_area(NULL, 0);
    snprintf(w2.flag, sizeof w2.flag, "MainField_Item_Fruit_A_999");
    world_event_from(&cpu, EV_WORLD, (const uint8_t *)&w2, (int)sizeof w2, 2);

    EvItem orb;
    memset(&orb, 0, sizeof orb);
    orb.count = 1;
    snprintf(orb.name, sizeof orb.name, "Obj_DungeonClearSeal");
    world_event_from(&cpu, EV_ITEM, (const uint8_t *)&orb, (int)sizeof orb, 1);
    // (Seamless: the clear waits with its orb now, both go in when we leave)
    assert(gdt_get_bool("Clear_Dungeon007") == 0 && fake_pouch_get("Obj_DungeonClearSeal") == 3);
    snprintf(fake_area_name, sizeof fake_area_name, "MainField");
    shares_frames(&cpu);
    assert(gdt_get_bool("Clear_Dungeon007") == 1 && fake_pouch_get("Obj_DungeonClearSeal") == 4);

    printf("PASS test_a4_orb_context_and_eager_entry\n");
}

static void wb_life_fix(Cpu *c, const char *n, const struct WBonus *b) { (void)c, (void)n, (void)b; }
// W1: a weapon's bonus behind its name (WEAPONBONUS): there and back, and nothing read from leftovers of older versions.
static void test_w1_bonus_tail(void) {
    struct WBonus in[3] = {{0x1, 22}, {0x80000002u, 1500}, {0x100, 18}}, out[WB_MAX];
    char n[48];
    wb_name_set(n, sizeof n, "Weapon_Lsword_056");
    assert(wb_unpack(n, sizeof n, out) == 0);
    assert(wb_pack(n, sizeof n, in, 3) == 3 && !strcmp(n, "Weapon_Lsword_056"));
    assert(wb_unpack(n, sizeof n, out) == 3);
    for (int i = 0; i < 3; i++) assert(wb_same(&in[i], &out[i]));
    for (size_t at = 18; at < 18 + 20; at++) {  // (any byte changed: refused)
        char bad[48];
        memcpy(bad, n, sizeof bad);
        bad[at] ^= 0x15;
        assert(wb_unpack(bad, sizeof bad, out) == 0);
    }
    char old[64];  // (an older version's buffer: a longer name was there before)
    memset(old, 'x', sizeof old), old[63] = 0;
    strcpy(old, "Weapon_Sword_024");
    assert(wb_unpack(old, sizeof old, out) == 0);
    struct WBonus wrong = {0x4000, 5};
    wb_name_set(n, sizeof n, "Weapon_Sword_024");
    wb_pack(n, sizeof n, &wrong, 1);
    assert(wb_unpack(n, sizeof n, out) == 0);
    wb_name_set(n, sizeof n, "Item_Fruit_A");  // (only weapons)
    wb_pack(n, sizeof n, in, 1);
    assert(wb_unpack(n, sizeof n, out) == 0);
    memset(n, 'W', 47), n[47] = 0;  // (no room: the name stays whole)
    assert(wb_pack(n, sizeof n, in, 1) == 0 && strlen(n) == 47);
    // W2 (WEAPONLIFE): durabilities behind the bonuses, plain weapons after them; 0.7.6's block stays where it was
    struct WBonus mix[4] = {{0, 0, 2000}, {0x2, 12, 4600}, {0, 0, 0}, {0x1, 5, 0}};
    wb_name_set(n, sizeof n, "Weapon_Lsword_056");
    assert(wb_pack(n, sizeof n, mix, 2) == 1 && (uint8_t)n[18] == 0xb1 && wb_unpack(n, sizeof n, out) == 2);
    assert(wb_same(&out[0], &mix[1]) && out[0].life == 4600 && !out[1].kind && out[1].life == 2000);
    n[27] ^= 0x15;  // (a broken durability block: the bonus alone)
    assert(wb_unpack(n, sizeof n, out) == 1 && wb_same(&out[0], &mix[1]) && !out[0].life);
    wb_name_set(n, sizeof n, "Weapon_Sword_024");
    assert(wb_pack(n, sizeof n, mix, 1) == 0 && wb_unpack(n, sizeof n, out) == 1 && !out[0].kind && out[0].life == 2000);
    wb_name_set(n, sizeof n, "Weapon_Sword_024");
    assert(wb_pack(n, sizeof n, mix + 2, 1) == 0 && !n[17] && wb_unpack(n, sizeof n, out) == 0);
    wb_name_set(n, sizeof n, "Weapon_Sword_024");
    assert(wb_pack(n, sizeof n, mix, 4) == 2 && wb_unpack(n, sizeof n, out) >= 2);
    static struct WbSnap was, is;  // (one of two equal swords wore, a third came: the new one is the third)
    was.n = 2, is.n = 3;
    for (int i = 0; i < 3; i++) wb_name_set(was.e[i].name, 48, "Weapon_Sword_024"), wb_name_set(is.e[i].name, 48, "Weapon_Sword_024");
    was.e[0].b.life = 3600, was.e[1].b.life = 1500;
    is.e[0].b.life = 900, is.e[1].b.life = 3600, is.e[2].b.life = 1500;
    assert(wb_diff(&is, &was, "Weapon_Sword_024", out) == 1 && out[0].life == 900);
    printf("W1 weapon bonus tail: PASS\n");
}

// (Seamless) Two partners' shares mixed on the way, one world for all: a chest's loot stays with who opened it, a quest's
// reward reaches us, whichever flag came last.
static void test_s1_mixed_senders(void) {
    Cpu cpu = {0};
    for (int order = 0; order < 2; order++) {
        reset_env();
        fake_oneworld = true;
        fake_gdt_set("MainField_TBox_Field_Iron_0000000001", false);
        fake_gdt_set("Gerudo_Ch_Helmet_Finish", false);
        if (order) send_peer_world_item(&cpu, 2, "Gerudo_Ch_Helmet_Finish", 0, NULL, 0);
        send_peer_world_item(&cpu, 1, "MainField_TBox_Field_Iron_0000000001", 1, NULL, 0);
        if (!order) send_peer_world_item(&cpu, 2, "Gerudo_Ch_Helmet_Finish", 0, NULL, 0);
        EvItem loot = {1, "Weapon_Sword_044"}, reward = {7, "Item_Fruit_B"};
        world_event_from(&cpu, EV_ITEM, (const uint8_t *)&loot, (int)sizeof loot, 1);
        world_event_from(&cpu, EV_ITEM, (const uint8_t *)&reward, (int)sizeof reward, 2);
        assert(fake_pouch_get("Weapon_Sword_044") == 0);
        assert(fake_pouch_get("Item_Fruit_B") == 7);
    }
    printf("PASS test_s1_mixed_senders\n");
}

// The sinv pouch remove, as the game does it.
static int32_t sinv_pouch_remove(Cpu *c, const char *name, int32_t count) {
    (void)c;
    int32_t had = fake_pouch_get(name);
    fake_pouch_set(name, had - count);
    return count;
}
#define CHEST "MainField_TBox_Field_Iron_0000000077"
// s2: every kind of loot of a partner's chest that comes while we are in the menu: never a moment with the chest open and
// its item missing (a save made then lost it), once in all, whatever is sent again.
static void test_s2_flag_and_item_together(void) {
    static const char *const loot[] = {"Weapon_Sword_044", "Weapon_Shield_030", "Weapon_Bow_001", "Armor_001_Upper",
                                       "Item_Ore_A", "NormalArrow", "Obj_Maracas"};
    for (int i = 0; i < (int)(sizeof loot / sizeof *loot); i++)
        for (int busy = 0; busy < 3; busy++) {
            reset_env();
            Cpu cpu = {0};
            fake_gdt_set(CHEST, false);
            fake_paused = busy == 0, fake_spawn_hold = fake_in_event = busy == 1, fake_dbag = busy == 2;
            send_peer_world_item(&cpu, 0, CHEST, 77, loot[i], 1);
            shares_frames(&cpu);
            assert(gdt_get_bool(CHEST) == 0 && fake_pouch_get(loot[i]) == 0);
            send_peer_world_item(&cpu, 1, CHEST, 77, loot[i], 1);  // (another partner's copy of the same chest)
            fake_paused = fake_spawn_hold = fake_in_event = fake_dbag = false;
            shares_frames(&cpu);
            assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get(loot[i]) == 1);
            send_peer_world_item(&cpu, 0, CHEST, 77, loot[i], 1);
            shares_frames(&cpu);
            assert(fake_pouch_get(loot[i]) == 1 && sp_n == 0);
        }
    reset_env();  // (rupees)
    Cpu cpu = {0};
    fake_gdt_set(CHEST, false);
    fake_paused = true;
    send_peer_world_item(&cpu, 0, CHEST, 77, FOUND_RUPEE_NAME, 100);
    assert(gdt_get_bool(CHEST) == 0 && fake_rupees == 500);
    fake_paused = false;
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 1 && fake_rupees == 600);
    printf("PASS test_s2_flag_and_item_together\n");
}
// s3: a save loaded while something waits. The chest's share is dropped whole (it can still be opened); a quest's queued reward too (the
// journal gives the step back with it); the flags of before are not put over that save after a later death.
static void test_s3_save_loaded(void) {
    reset_env();
    Cpu cpu = {0};
    fake_gdt_set(CHEST, false);
    fake_gdt_set("Gerudo_Ch_Helmet_Finish", false);
    fake_paused = true;
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    send_peer_world_item(&cpu, 0, "Gerudo_Ch_Helmet_Finish", 0, "Armor_022_Head", 1);
    shares_save_loaded();
    fake_gdt_set("Gerudo_Ch_Helmet_Finish", false);
    fake_paused = false;
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 0 && fake_pouch_get("Item_Ore_A") == 0 && sp_n == 0);
    assert(fake_pouch_get("Armor_022_Head") == 0);
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get("Item_Ore_A") == 1);
    // (now loaded: a save from before the chest; then a death)
    shares_save_loaded();
    fake_gdt_set(CHEST, false);
    fake_pouch_set("Item_Ore_A", 0);
    reloadsync_apply(&cpu, fake_now_ns);
    assert(gdt_get_bool(CHEST) == 0);
    // (a Game Over's load keeps them)
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    revive.pending = true;
    shares_save_loaded();
    fake_gdt_set(CHEST, false);
    reloadsync_apply(&cpu, fake_now_ns);
    assert(gdt_get_bool(CHEST) == 1);
    revive.since_ns = 1;  // (back from it, not next to the partner yet: a load now is one we chose)
    sinv_reload = 2;
    shares_save_loaded();
    assert(session_world_flag_n == 0 && sinv_reload == 0 && !revive.pending);
    revive.pending = false, revive.since_ns = 0;
    printf("PASS test_s3_save_loaded\n");
}
// s4: more things taken in one session than the old list held: after a death every chest is still open.
static void test_s4_long_session(void) {
    reset_env();
    Cpu cpu = {0};
    char flag[80];
    for (int i = 0; i < 3000; i++) {
        snprintf(flag, sizeof flag, "MainField_Item_Fruit_A_%d", i);
        session_flag_record(flag, 1000 + (uint32_t)i, 0);
    }
    session_flag_record(CHEST, 77, 0);
    fake_gdt_set(CHEST, false);
    reloadsync_apply(&cpu, fake_now_ns);
    assert(gdt_get_bool(CHEST) == 1);
    sk_clear("test: a blood moon");  // (placed items are back in the world, chests are not)
    assert(session_world_flag_n == 1);
    printf("PASS test_s4_long_session\n");
}
// s5: a small key counts in the save: after a death its chest is shut again, or the shrine's door could never be opened.
static void test_s5_small_key(void) {
    for (int ours = 0; ours < 2; ours++) {
        reset_env();
        Cpu cpu = {0};
        const char *chest = "CDungeon_TBox_Dungeon_Stone_NoReaction_55";
        snprintf(fake_area_name, sizeof fake_area_name, "CDungeon/Dungeon009");
        fake_gdt_set(chest, false);
        if (ours) {
            float me[3] = {0};
            world_flag_open_acq(chest, 55, fake_now_ns, me);
            acq.keys = 1;
            acq_send();
        } else {
            send_peer_world_item(&cpu, 0, chest, 55, FOUND_KEY_NAME, 1);
            assert(fake_smallkeys == 1 && gdt_get_bool(chest) == 1);
        }
        fake_gdt_set(chest, false), fake_smallkeys = 0;  // (the older save)
        reloadsync_apply(&cpu, fake_now_ns);
        assert(gdt_get_bool(chest) == 0);
    }
    printf("PASS test_s5_small_key\n");
}
// s6: a shrine cleared by a partner while we are in it: clear and orb together when we leave, one orb in all.
static void test_s6_shrine_orb(void) {
    // 0: we never did it, 1: our own scene too, 2: only the flag came another way, 3: two partners cleared it,
    // 4: our own scene, after a trade at a statue, 5: more orbs than at first, not from this shrine
    for (int how = 0; how < 6; how++) {
        reset_env();
        Cpu cpu = {0};
        fake_pouch_set("Obj_DungeonClearSeal", 3);
        fake_gdt_set("Clear_Dungeon005", false);
        snprintf(fake_area_name, sizeof fake_area_name, "CDungeon/Dungeon005");
        fake_now_ns += 1000000000ull;
        world_frame(&cpu);
        send_peer_world_item(&cpu, 0, "Clear_Dungeon005", 0, "Obj_DungeonClearSeal", 1);
        shares_frames(&cpu);
        assert(gdt_get_bool("Clear_Dungeon005") == 0 && fake_pouch_get("Obj_DungeonClearSeal") == 3);
        assert(sp_waits("Clear_Dungeon005"));
        if (how == 3) send_peer_world_item(&cpu, 1, "Clear_Dungeon005", 0, "Obj_DungeonClearSeal", 1);
        if (how == 4) {
            fake_pouch_set("Obj_DungeonClearSeal", 0);
            fake_now_ns += 1000000000ull;
            world_frame(&cpu);
            fake_pouch_set("Obj_DungeonClearSeal", 1);
        }
        if (how == 1 || how == 2 || how == 4) fake_gdt_set("Clear_Dungeon005", true);
        if (how == 1) fake_pouch_set("Obj_DungeonClearSeal", 4);
        if (how == 5) fake_pouch_set("Obj_DungeonClearSeal", 6);
        snprintf(fake_area_name, sizeof fake_area_name, "MainField");
        shares_frames(&cpu);
        assert(gdt_get_bool("Clear_Dungeon005") == 1 && sp_n == 0);
        assert(fake_pouch_get("Obj_DungeonClearSeal") == (how == 4 ? 1 : how == 5 ? 7 : 4));
    }
    printf("PASS test_s6_shrine_orb\n");
}
// s7: a full pouch and the game refusing to make the weapon on the ground: tried again, not lost.
static void test_s7_refused_drop(void) {
    reset_env();
    Cpu cpu = {0};
    fake_pouch_full = true, fake_spawn_ret = 0;
    fake_gdt_set(CHEST, false);
    send_peer_world_item(&cpu, 0, CHEST, 77, "Weapon_Sword_044", 1);
    shares_frames(&cpu);
    assert(menu_share_n == 1);
    fake_pouch_full = false;
    shares_frames(&cpu);
    assert(menu_share_n == 0 && fake_pouch_get("Weapon_Sword_044") == 1);
    printf("PASS test_s7_refused_drop\n");
}
// s8: one pouch for all. A chest opened far away is shut for us too (its content is in our pouch); two players opening one
// at the same moment: the content once in all, put back by the higher number.
static void test_s8_one_pouch(void) {
    reset_env();
    Cpu cpu = {0};
    fake_shared_inv = true;
    fake_gdt_set(CHEST, false);
    EvWorld w = {{900, 0, 900}, 77, CHEST, 0};
    w.area = crc_of("MainField");
    world_event_from(&cpu, EV_WORLD, (const uint8_t *)&w, (int)sizeof w, 0);
    assert(gdt_get_bool(CHEST) == 1);
    for (int origin = 0; origin < 4; origin += 3) {  // (we are player 2)
        reset_env();
        fake_shared_inv = true;
        fake_pouch_set("Item_Ore_A", 2);  // (ours and theirs)
        fake_gdt_set(CHEST, true);
        float me[3] = {0};
        world_flag_open_acq(CHEST, 77, fake_now_ns, me);
        acq.n = 1, acq.items[0] = (EvItem){1, "Item_Ore_A"};
        acq_send();
        send_peer_world_item(&cpu, origin, CHEST, 77, "Item_Ore_A", 1);
        send_peer_world_item(&cpu, origin, CHEST, 77, "Item_Ore_A", 1);
        shares_frames(&cpu);
        assert(fake_pouch_get("Item_Ore_A") == (origin < 2 ? 1 : 2));
    }
    reset_env();  // (what we picked up beside our chest stays ours)
    fake_shared_inv = true;
    fake_pouch_set("Item_Ore_A", 2), fake_pouch_set("Item_Fruit_A", 1);
    fake_gdt_set(CHEST, true);
    float me[3] = {0};
    world_flag_open_acq(CHEST, 77, fake_now_ns, me);
    acq.n = 2, acq.items[0] = (EvItem){1, "Item_Fruit_A"}, acq.items[1] = (EvItem){1, "Item_Ore_A"};
    acq_send();
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    shares_frames(&cpu);
    assert(fake_pouch_get("Item_Ore_A") == 1 && fake_pouch_get("Item_Fruit_A") == 1);
    printf("PASS test_s8_one_pouch\n");
}
// s16 (ONETAKE): the same placed thing taken by two at once. Shared pouch or unique loot: once in all, the higher number's
// goes back. Classic: each keeps their share. A Korok's seed: once with a shared pouch, one each in unique loot.
static void test_s16_one_take(void) {
    static const char *const flags[] = {"MainField_Item_Mushroom_E_501", "MainField_Weapon_Sword_004_501", CHEST, "MainField_Npc_HiddenKorok_501"};
    static const char *const names[] = {"Item_Mushroom_E", "Weapon_Sword_004", "Item_Ore_A", "Obj_KorokNuts"};
    Cpu cpu = {0};
    for (int mode = 0; mode < 3; mode++)
        for (int f = 0; f < 4; f++)
            for (int origin = 0; origin < 4; origin += 3) {  // (we are player 2)
                reset_env();
                fake_shared_inv = mode == 1, fake_oneworld = mode == 2;
                fake_pouch_set(names[f], 2);
                fake_gdt_set(flags[f], true);
                float me[3] = {0};
                world_flag_open_acq(flags[f], 501, fake_now_ns, me);
                acq.n = 1, acq.items[0].count = 1;
                snprintf(acq.items[0].name, sizeof acq.items[0].name, "%s", names[f]);
                acq_send();
                send_peer_world_item(&cpu, origin, flags[f], 501, names[f], 1);
                send_peer_world_item(&cpu, origin, flags[f], 501, names[f], 1);
                shares_frames(&cpu);
                assert(fake_pouch_get(names[f]) == ((f < 3 ? mode : mode == 1) && origin < 2 ? 1 : 2));
            }
    reset_env();
    printf("PASS test_s16_one_take\n");
}
// s9: a chest's share that waited is not taken for the reward of a quest step that waits too; what comes while we lie on
// the ground waits; an event of our own (a Korok put back, nobody's) does not cut player 7's share; and another game
// begins (a restart, a save loaded with co-op off): nothing of the session is left.
static void test_s9_second_review(void) {
    reset_env();
    Cpu cpu = {0};
    fake_gdt_set(CHEST, false);
    fake_paused = true;
    send_peer_world_item(&cpu, 1, CHEST, 77, "Item_Ore_A", 1);
    fake_paused = false, fake_live_item = true;
    shares_frames(&cpu);
    fake_live_item = false;
    assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get("Item_Ore_A") == 1);
    reset_env();
    fake_gdt_set(CHEST, false);
    fake_downed = true;
    send_peer_world_item(&cpu, 1, CHEST, 77, "Item_Ore_A", 1);
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 0 && fake_pouch_get("Item_Ore_A") == 0);
    fake_downed = false;
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get("Item_Ore_A") == 1);
    reset_env();
    fake_gdt_set(CHEST, false);
    fake_paused = true;
    EvWorld w = {{0, 0, 0}, 77, CHEST, 0};
    w.area = crc_of("MainField");
    world_event_from(&cpu, EV_WORLD, (const uint8_t *)&w, (int)sizeof w, 7);
    EvWorld k = {{0, 0, 0}, 78, "MainField_Npc_HiddenKorok_78", 0};
    k.area = w.area;
    world_event(&cpu, EV_WORLD, (const uint8_t *)&k, (int)sizeof k);  // (as korok.inc puts it back)
    EvItem it = {1, "Item_Ore_A"};
    world_event_from(&cpu, EV_ITEM, (const uint8_t *)&it, (int)sizeof it, 7);
    fake_paused = false;
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get("Item_Ore_A") == 1);
    revive.pending = true;  // (left co-op at the Game Over screen)
    fake_paused = true;
    fake_shared_inv = true;
    send_peer_world_item(&cpu, 1, "MainField_TBox_Field_Iron_0000000079", 79, "Item_Ore_A", 1);
    shares_forget();
    assert(!revive.pending && !session_world_flag_n && !sp_n && !menu_share_n);
    reset_env();
    printf("PASS test_s9_second_review\n");
}

// s10: a challenge puts our things aside (Eventide). What a partner's chest gives meanwhile waits for our own pouch, and
// what comes back at the end is not taken for something we found. A minigame turns saving off too, and takes nothing.
static void trial_frames(uint64_t seconds) {
    for (uint64_t i = 0; i < seconds * 10; i++) fake_now_ns += 100000000ull, trial_frame(fake_now_ns);
}
// One wallet for all: a chest of rupees two (or three) open at once is paid once. Each game adds its own and tells the
// others (sharedinv.inc): the wallet here holds all of them already.
static void test_s11_one_wallet(void) {
    Cpu cpu = {0};
    float me[3] = {0};
    for (int others = 0; others <= 2; others++) {  // (we are player 2; 0: alone at it; players 0 and 1 beside us)
        reset_env();
        fake_shared_inv = fake_shared_rupees = true;
        fake_gdt_set(CHEST, true);
        fake_rupees = 500 + 100 * (1 + others);
        world_flag_open_acq(CHEST, 77, fake_now_ns, me);
        acq.rupees = 100;
        acq_send();
        assert(sent_ev_n == 2);  // (the chest, and its rupees so that the others can tell)
        for (int o = 0; o < others; o++) {
            send_peer_world_item(&cpu, o, CHEST, 77, FOUND_RUPEE_NAME, 100);
            send_peer_world_item(&cpu, o, CHEST, 77, FOUND_RUPEE_NAME, 100);
        }
        shares_frames(&cpu);
        assert(fake_rupees == 500 + 100 * others + (others ? 0 : 100));
        shares_frames(&cpu);
        assert(fake_rupees == 500 + 100 * others + (others ? 0 : 100));
    }
    reset_env();  // (the player with the higher number: they put theirs back, not we)
    fake_shared_inv = fake_shared_rupees = true;
    fake_gdt_set(CHEST, true);
    fake_rupees = 700;
    world_flag_open_acq(CHEST, 77, fake_now_ns, me);
    acq.rupees = 100;
    acq_send();
    send_peer_world_item(&cpu, 3, CHEST, 77, FOUND_RUPEE_NAME, 100);
    shares_frames(&cpu);
    assert(fake_rupees == 700);
    reset_env();  // (a quest's pay is not named: no chest to compare)
    fake_shared_inv = fake_shared_rupees = true;
    world_flag_open_acq("Some_Quest_Finish", 0, fake_now_ns, me);
    acq.rupees = 100;
    acq_send();
    assert(sent_ev_n == 1);
    reset_env();  // (what a partner earned while our chest opened is not our find)
    rupee_prev = 500, rupee_buf_ns = 1, rupee_buf_base = 480;
    wallet_moved(100);
    assert(rupee_prev == 600 && rupee_buf_base == 580);
    printf("PASS test_s11_one_wallet\n");
}
// A long stay in a menu while seven partners play: all of it waits, all of it comes, each once.
static void test_s12_long_menu(void) {
    reset_env();
    Cpu cpu = {0};
    char name[64];
    fake_paused = true;
    for (int i = 0; i < 1000; i++) {
        snprintf(name, sizeof name, "MainField_TBox_Field_Stone_%d", 1000 + i);
        fake_gdt_set(name, false);
        send_peer_world_item(&cpu, i % 2, name, 1000 + (uint32_t)i, "Item_Ore_A", 1);
        assert(gdt_get_bool(name) == 0);
    }
    assert(sp_n == 1000 && fake_pouch_get("Item_Ore_A") == 0);
    fake_paused = false;
    for (int i = 0; i < 70; i++) shares_frames(&cpu);
    int open = 0;
    for (int i = 0; i < 1000; i++) {
        snprintf(name, sizeof name, "MainField_TBox_Field_Stone_%d", 1000 + i);
        open += gdt_get_bool(name) == 1;
    }
    assert(sp_n == 0 && open == 1000 && fake_pouch_get("Item_Ore_A") == 1000);
    for (int i = 0; i < 300; i++) menu_share_push("Item_Fruit_A", 1, false, false, -1, fake_now_ns, NULL, 0);
    assert(menu_share_n == 300);
    for (int i = 0; i < 3; i++) menu_share_frame(&cpu, fake_now_ns), fake_now_ns += 300000000ull;
    assert(menu_share_n == 0 && fake_pouch_get("Item_Fruit_A") == 300);
    reset_env();
    printf("PASS test_s12_long_menu\n");
}

// One pouch for all: a save chosen from the menu keeps the group's chests, and a player who comes back after a crash gets
// them from those who stayed (their content is in the pouch already: opened again it would be there twice).
static void test_s13_one_pouch_back(void) {
    reset_env();
    Cpu cpu = {0};
    fake_shared_inv = true;
    fake_gdt_set(CHEST, false);
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    assert(gdt_get_bool(CHEST) == 1);
    fake_group_load = true;
    shares_save_loaded();
    fake_gdt_set(CHEST, false);  // (the save has it shut)
    last_local.placed_since_ns = 1;
    for (int i = 0; i < 4; i++) shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 1);
    fake_group_load = false;
    reset_env();
    EvWorld w = {{SP_DONE_POS, 0, 0}, 77, CHEST, 0};
    w.area = crc_of("MainField");
    for (int one = 0; one < 2; one++) {  // (each their own things: nothing of it)
        fake_shared_inv = one;
        fake_gdt_set(CHEST, false);
        world_event_from(&cpu, EV_WORLD, (const uint8_t *)&w, (int)sizeof w, 0);
        for (int i = 0; i < 4; i++) shares_frames(&cpu);
        assert(gdt_get_bool(CHEST) == one && fake_pouch_get("Item_Ore_A") == 0);
    }
    reset_env();
    printf("PASS test_s13_one_pouch_back\n");
}

static void test_s10_trial(void) {
    reset_env();
    Cpu cpu = {0};
    trial_reset();
    fake_gdt_set("AutoSaveOnOff", true);
    fake_pouch_set("Weapon_Sword_044", 1), fake_pouch_set("Item_Ore_A", 3), fake_pouch_set("Armor_001_Upper", 1);
    fake_pouch_set("Obj_Maracas", 1);
    trial_frames(1);
    fake_gdt_set("AutoSaveOnOff", false);  // (a minigame)
    trial_frames(5);
    assert(!trial_on());
    fake_pouch_set("Weapon_Sword_044", 0), fake_pouch_set("Item_Ore_A", 0), fake_pouch_set("Armor_001_Upper", 0);
    trial_frame(fake_now_ns);
    assert(trial_on());
    fake_gdt_set(CHEST, false);
    send_peer_world_item(&cpu, 0, CHEST, 77, "Item_Ore_A", 1);
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 0 && fake_pouch_get("Item_Ore_A") == 0);
    pouch_prev_n = 1;
    fake_in_event = true;
    fake_gdt_set("AutoSaveOnOff", true);
    trial_frames(5);
    assert(trial_on() && pouch_prev_n == -1);
    fake_pouch_set("Weapon_Sword_044", 1), fake_pouch_set("Item_Ore_A", 3), fake_pouch_set("Armor_001_Upper", 1);
    fake_in_event = false;
    trial_frames(1);
    assert(trial_on());
    trial_frames(2);
    assert(!trial_on());
    shares_frames(&cpu);
    assert(gdt_get_bool(CHEST) == 1 && fake_pouch_get("Item_Ore_A") == 4);
    trial_reset();  // (co-op begins in the middle: of a minigame, then of the island)
    fake_gdt_set("AutoSaveOnOff", false);
    trial_frames(1);
    assert(!trial_on());
    trial_reset();
    fake_gdt_set("NakedIsland_Activated", true);
    trial_frames(1);
    assert(trial_on());
    fake_gdt_set("AutoSaveOnOff", true);
    trial_frames(4);
    assert(!trial_on());
    trial_reset();
    reset_env();
    printf("PASS test_s10_trial\n");
}

// A flag that goes with a number of the player's own is never a partner's; a hunt's chests are everybody's.
static void test_s14_own_progress(void) {
    reset_env();
    Cpu cpu = {0};
    static const char *const own[] = {"RevivalGreatFairy3", "100enemy_Finish", "100enemy_Active2", "100enemy_Active3"};
    for (int i = 0; i < 4; i++) {
        assert(!far_quest_flag(own[i]));
        for (int k = 0; k < named_n; k++) assert(strcmp(named[k].name, own[i]));
        fake_gdt_set(own[i], false);
        send_peer_world_item(&cpu, 0, own[i], 0, NULL, 0);  // (an older version still sends it, right beside us)
        assert(gdt_get_bool(own[i]) == 0);
    }
    static const char *const hunt[] = {"TreasureHunt03_Open01", "TreasureHunt03_Open02", "TreasureHunt04_Open03",
        "TreasureHunt_touzoku03_Open03", "TreasureHunt_touzoku04_Open01", "TreasureHunt_touzoku08_Open02", "bf2_collabo_open03"};
    for (int i = 0; i < 7; i++) {
        assert(far_quest_flag(hunt[i]));
        fake_gdt_set(hunt[i], false);
        send_peer_world_item(&cpu, 0, hunt[i], 0, NULL, 0);
        assert(gdt_get_bool(hunt[i]) == 1);
    }
    for (size_t i = 0; i < sizeof rise_flags / sizeof *rise_flags; i++) {  // (a shrine that comes up: there for everybody)
        assert(far_quest_flag(rise_flags[i]));
        fake_gdt_set(rise_flags[i], false);
        send_peer_world_item(&cpu, 0, rise_flags[i], 0, NULL, 0);
        assert(gdt_get_bool(rise_flags[i]) == 1);
    }
    // The map sets a hunt's chest flag a moment after the chest's own flag, whose content is not in the pouch yet: the
    // chest keeps its content, and a hunt's flag never takes one (it would go to a partner who still has the chest).
    float pos[3] = {0, 0, 0};
    acq.open = false, sent_ev_n = 0;
    fake_now_ns += 500000000ull;
    world_flag_open_acq("MainField_TBox_Field_Iron_123", 123, fake_now_ns, pos);
    fake_now_ns += 200000000ull;
    world_flag_open_acq("TreasureHunt03_Open01", 0, fake_now_ns, pos);
    assert(acq.open && acq.w.hashid == 123 && sent_ev_n == 1);
    acq.open = false, sent_ev_n = 0;
    world_flag_open_acq("TreasureHunt03_Open02", 0, fake_now_ns, pos);
    assert(!acq.open && sent_ev_n == 1);
    world_flag_open_acq(rise_flags[0], 0, fake_now_ns, pos);
    assert(!acq.open && sent_ev_n == 2);
    assert(!rise_flag("Enter_Dungeon043") && !rise_flag("ShieldofKolog_Minigame") && named_n < NAMED_MAX);
    printf("PASS test_s14_own_progress\n");
}

// The Master Sword: whatever an older version sends right beside us, ours stays in its pedestal, and none is given.
static void test_s15_own_sword(void) {
    reset_env();
    Cpu cpu = {0};
    fake_gdt_set(OWN_SWORD_PLACED, false), fake_gdt_set("Get_MasterSword_Finish", false);
    fake_gdt_set("Gerudo_Ch_Helmet_Finish", false);
    send_peer_world_item(&cpu, 0, OWN_SWORD_PLACED, 2427157272u, "Weapon_Sword_070", 1);
    send_peer_world_item(&cpu, 0, "Get_MasterSword_Finish", 0, "Weapon_Sword_070", 1);
    send_peer_world_item(&cpu, 0, "Gerudo_Ch_Helmet_Finish", 0, "Weapon_Sword_070", 1);  // (beside another flag)
    assert(gdt_get_bool(OWN_SWORD_PLACED) == 0 && gdt_get_bool("Get_MasterSword_Finish") == 0);
    assert(gdt_get_bool("Gerudo_Ch_Helmet_Finish") == 1 && fake_pouch_get("Weapon_Sword_070") <= 0);
    printf("PASS test_s15_own_sword\n");
}

// (QUESTTWICE) A quest's reward is told with its step's name, what was picked up beside it is not.
static void test_s17_quest_twice(void) {
    reset_env();
    const float pos[3] = {0, 0, 0};
    fake_shared_inv = fake_shared_rupees = true, fake_bl_takes = true, claimed_n = 0;
    world_flag_open_acq("BalladOfHeroes_Finish", 0, fake_now_ns, pos);
    acq.items[0] = (EvItem){3, "Item_Fruit_A"}, acq.scene[0] = 0;       // (picked up)
    acq.items[1] = (EvItem){5, "Item_Ore_A"}, acq.scene[1] = 2;         // (two given, three found)
    acq.items[2] = (EvItem){1, "Obj_DungeonClearSeal"}, acq.scene[2] = 1;
    acq.n = 3, acq.rupees = 120, acq.scene_rupees = 100;
    acq_send();
    int ore = 0, rupees = 0;
    for (int i = 0; i < claimed_n; i++) {
        assert(!strcmp(claimed[i].place, "BalladOfHeroes_Finish") && claimed[i].once && strcmp(claimed[i].name, "Item_Fruit_A"));
        if (!strcmp(claimed[i].name, "Item_Ore_A")) ore += claimed[i].count;
        if (!claimed[i].name[0]) rupees += claimed[i].count;
    }
    assert(ore == 2 && rupees == 100);
    fake_shared_inv = fake_shared_rupees = false, fake_bl_takes = false;
    printf("PASS test_s17_quest_twice\n");
}

static void test_loaded_camp_death(void) {
    reset_env();
    Cpu cpu = {0};
    const char *flag = "MainField_Enemy_Bokoblin_Junior_844535813";
    struct Enemy *e = &enemies[0];
    *e = (struct Enemy){.hash = 844535813u, .actor = 1, .last = 30, .base = 30, .name = "Enemy_Bokoblin_Junior"};
    enemy_count = 1;
    fake_gdt_set(flag, false);
    fake_gdt_set("MainField_Enemy_Bokoblin_Senior_844535813", false);
    send_peer_world_item(&cpu, 0, "MainField_Enemy_Bokoblin_Senior_844535813", e->hash, NULL, 0);
    assert(!e->peer_dead_ns);
    send_peer_world_item(&cpu, 0, flag, e->hash, NULL, 0);
    assert(e->peer_dead_ns == fake_now_ns);
    fake_now_ns += 10000000ull;
    send_peer_world_item(&cpu, 0, flag, e->hash, NULL, 0);
    assert(e->peer_dead_ns < fake_now_ns);
    enemy_count = 0;
    printf("PASS confirmed placed camp death without a recent hit\n");
}

static void test_placed_rupee_skips_wallet_diff(void) {
    reset_env();
    fake_seamless_money = true;
    const float pos[3] = {0, 0, 0};
    rupee_prev = 500;
    fake_rupees = 521;  // 20 from the placed red rupee, one other rupee already in the wallet.
    world_flag_open_acq("MainField_PutRupee_Red_123", 123, fake_now_ns, pos);
    assert(!acq.open && rupee_prev == 520 && sent_ev_n == 1);
    fake_seamless_money = false;
    printf("PASS placed rupee sends only its persistent flag and stays outside wallet diffs\n");
}

int main(void) {
    test_placed_rupee_skips_wallet_diff();
    test_loaded_camp_death();
    test_s15_own_sword();
    test_s17_quest_twice();
    test_s14_own_progress();
    test_s2_flag_and_item_together();
    test_s3_save_loaded();
    test_s4_long_session();
    test_s5_small_key();
    test_s7_refused_drop();
    test_s8_one_pouch();
    test_s16_one_take();
    test_s9_second_review();
    test_s10_trial();
    test_s11_one_wallet();
    test_s12_long_menu();
    test_s13_one_pouch_back();
    test_s1_mixed_senders();
    test_w1_bonus_tail();
    test_a1_generic_flag_idempotency();
    test_a2_menu_share_event_dedup();
    test_a3_sender_flag_priority_and_orb_binding();
    test_a4_orb_context_and_eager_entry();
    test_s6_shrine_orb();  // (last: world_frame's own clock stays ahead of the next test's)
    printf("PASS all share idempotency tests\n");
    return 0;
}
