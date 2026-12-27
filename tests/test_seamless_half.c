// The half-life scene of Ganon and the Blights is started only for a copy that missed it (runtime/coop/seamless_half.inc).
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { int unused; } Cpu;
struct Enemy { char name[40]; int32_t base, raw; uint64_t actor; bool following; };
static struct Enemy enemies[4];
static int enemy_count, started, life = 8000;
static struct { uint64_t event_mgr; } g_site = {0x1000};
static const char *running, *run_entry = "Demo717_0_Down", *shown = "Walk";
static char last_flow[48], last_entry[48], said[256];
static uint64_t now_ns = 1000000000ull;
#define ENEMY_LIFE 0x848
#define sw_on_c(name, cache) ((void)(cache), true)
#define LOG(...) ((void)snprintf(said, sizeof said, __VA_ARGS__))
static uint64_t LD64(uint64_t a) { return a == 0x1000 ? 0x2000 : a == 0x2000 + 0x1d2b8 ? (running ? 0x3000 : 0) : a == 0x3000 + 0xc0 ? 2 : 1; }
static uint32_t LD32(uint64_t a) { (void)a; return (uint32_t)life; }
static bool in_guest(uint64_t a) { return a != 0; }
static bool text_at(uint64_t a, char *o, size_t n) { snprintf(o, n, "%s", a == 2 ? run_entry : running); return true; }
static bool reload_guard(void) { return false; }
static bool local_in_world(void) { return true; }
static bool local_paused(void) { return false; }
static uint64_t plat_now_ns(void) { return now_ns; }
static uint64_t player_info_ptr(void) { return 0x4000; }
static bool down;
static float far_m = 20;
static bool downed_is_alive(void) { return !down; }
static float actor_dist(uint64_t a, const float *p, float *o) { (void)a; (void)p; (void)o; return far_m; }
static void player_as_name(Cpu *c, uint64_t a, char *o, size_t n) { (void)c; (void)a; snprintf(o, n, "%s", shown); }
static bool event_start(Cpu *c, uint64_t a, const char *f, const char *e) {
    (void)c; (void)a;
    snprintf(last_flow, 48, "%s", f), snprintf(last_entry, 48, "%s", e);
    started++;
    return true;
}
#include "coop/seamless_half.inc"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
static void run(double s) {
    Cpu c = {0};
    for (int i = 0; i < (int)(s * 20); i++) now_ns += 50000000ull, seamless_half_frame(&c);
}
static void boss(const char *name) {
    static uint64_t actor = 0x5000;
    snprintf(enemies[1].name, sizeof enemies[1].name, "%s", name);
    enemies[1].base = 8000, enemies[1].actor = actor += 0x100, enemies[1].following = false, enemy_count = 2;
    life = 8000, running = NULL, shown = "Walk", started = 0;
    run(1);
}
int main(void) {
    snprintf(enemies[0].name, sizeof enemies[0].name, "Enemy_Bokoblin_Junior"), enemies[0].actor = 0x4800, enemies[0].base = 13;
    // The bug: half passed while following, then our AI is back on and waits.
    boss("Enemy_Ganon");
    enemies[1].following = true, life = 3974, shown = "Down_Start"; run(3);
    shown = "Wait"; run(20); CHECK(!started);  // (the partner's game still runs it)
    enemies[1].following = false; run(5); CHECK(!started);
    run(2); CHECK(started == 1 && !strcmp(last_flow, "Demo717_0") && !strcmp(last_entry, "Demo717_0"));
    running = "Demo717_0"; run(5); running = NULL; run(60); CHECK(started == 1);  // (it came: never again)
    // The scene came at the hit, as it does alone or shared: a boss that waits later is left alone.
    boss("Enemy_Ganon"); life = 3990; shown = "Damage_Big"; run(1); running = "Demo717_0"; run(8); running = NULL;
    shown = "Wait"; run(60); CHECK(!started);
    // A partner's scene that starts before their last hits reach our copy counts too, and theirs is not taken twice.
    boss("Enemy_Ganon"); CHECK(!seamless_half_passed("Demo717_0", "Demo717_0"));
    enemies[1].following = true, life = 4100; running = "Demo717_0"; run(8); running = NULL; life = 3900; run(1);
    enemies[1].following = false, shown = "Wait"; run(60); CHECK(!started && seamless_half_passed("Demo717_0", "Demo717_0"));
    CHECK(!seamless_half_passed("Demo712_0", "Demo712_0"));
    // A copy made below half (we came back after a death): the AI starts in its second phase, nothing is owed.
    boss("Enemy_Ganon"); enemies[1].actor += 8; life = 3000; shown = "Wait"; run(60); CHECK(!started);
    // Above half, moving, another event, or dead: nothing.
    boss("Enemy_Ganon"); life = 4001; shown = "Wait"; run(60); CHECK(!started);
    boss("Enemy_Ganon"); life = 3000; for (int i = 0; i < 10; i++) shown = "Wait", run(4), shown = "Walk", run(1);
    CHECK(!started);
    // Enemy life +100 %: the game's scene comes at half of the raised life, ours is never before half of the plain one.
    boss("Enemy_Ganon"); enemies[1].base = 16000, enemies[1].raw = 8000; life = 7900; shown = "Wait"; run(60); CHECK(!started);
    life = 3900; run(7); CHECK(started == 1); enemies[1].raw = 0;
    boss("Enemy_Ganon"); life = 3000; shown = "Wait"; running = "Demo006_0"; run(60); CHECK(!started);
    boss("Enemy_Ganon"); life = 3000; run(1); life = 0; shown = "Wait"; run(60); CHECK(!started);
    boss("Enemy_Ganon"); life = 3000; shown = "Wait"; down = true; run(60); CHECK(!started); down = false;
    far_m = 200; run(60); CHECK(!started); far_m = 20; run(7); CHECK(started == 1);
    // The Blight's death is in the same flow: not its half-life scene.
    boss("Enemy_SiteBoss_Bow_Castle"); running = "Demo712_0", run_entry = "Die_Castle"; run(2); running = NULL;
    CHECK(!seamless_half_passed("Demo712_0", "Demo712_0_Castle") && !half_is_scene(5, "Demo712_0", "Die_Castle"));
    // Refused by the game: three tries at most.
    boss("Enemy_Ganon"); life = 3000; shown = "Wait"; run(200); CHECK(started == HALF_TRIES);
    // The Blights: each its own scene and waiting animation.
    boss("Enemy_SiteBoss_Spear_Castle"); life = 4000; shown = "Wait"; run(5); CHECK(!started);
    shown = "Wait_Down"; run(6.2); CHECK(started == 1 && !strcmp(last_flow, "Demo712_3") && !strcmp(last_entry, "Demo712_3_Castle"));
    boss("Enemy_SiteBoss_Bow_R"); life = 4000; shown = "Wait"; run(7); CHECK(started == 1 && !strcmp(last_entry, "Demo620_1"));
    boss("Enemy_SiteBoss_Bow_ChildDevice"); life = 1; shown = "Wait"; run(20); CHECK(!started);
    puts(fails ? "seamless half: FAILED" : "PASS seamless half-life scene");
    return fails != 0;
}
