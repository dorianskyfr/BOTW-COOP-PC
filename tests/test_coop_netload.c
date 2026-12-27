// Reliable events under load: 2 to 8 real copies of runtime/coop_net.c, one process each, over loopback UDP with
// SAVAGEWIND_COOP_SIM's delay, jitter and loss. Every player sends numbered events like the game (a few per frame) and
// checks that each other player's arrive once each, in order. A simulation on one PC, not a test over the internet.
//   test_coop_netload                       the short set (CI)
//   test_coop_netload 1..4                  one test of the short set (they can run at the same time)
//   test_coop_netload PLAYERS EVENTS PER_FRAME SIM SECONDS [FREEZE_S] [EFFECTS_PER_FRAME]
//     FREEZE_S: the last guest stops completely (network thread too) for that long while the others go on;
//       SxN: every guest does, N times each, not all at the same moment
//     SIM: delay ms, jitter ms (packets overtake each other), lost %, received twice %
//     EFFECTS_PER_FRAME: short-lived effects sent on top (they may be refused, never at the cost of the others)
#define _GNU_SOURCE
#include <stdint.h>
#include "coop_net.c"
#include "coop_steam.c"
#ifndef _WIN32
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include <time.h>
#else
#include <process.h>
#include <psapi.h>
#endif
uint64_t rt_log_bytes;
void rt_log_capped(void) {}
void coop_upnp_start(int port) { (void)port; }
void coop_upnp_stop(void) {}
void coop_upnp_shutdown(void) {}
void coop_upnp_status(CoopUpnpStatus *out) { memset(out, 0, sizeof *out); }
#ifdef _WIN32
uint64_t plat_now_ns(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (uint64_t)((double)t.QuadPart * 1e9 / (double)f.QuadPart);
}
static void nap(int ms) { Sleep((DWORD)ms); }
static double cpu_s(void) {
    FILETIME a, b, k, u;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    return (double)((((uint64_t)k.dwHighDateTime + u.dwHighDateTime) << 32) + k.dwLowDateTime + (uint64_t)u.dwLowDateTime) / 1e7;
}
static void set_env(const char *k, const char *v) { _putenv_s(k, v); }
#else
uint64_t plat_now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
static void nap(int ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
static double cpu_s(void) {
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    return (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
}
static void set_env(const char *k, const char *v) { setenv(k, v, 1); }
#endif

#define KEEP 1      // EV_WORLD: must arrive
#define EFFECT COOP_EV_FIRE  // short-lived
typedef struct { uint32_t from, seq; uint64_t at; } Load;

static int lat_cmp(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}
static int player(int argc, char **argv) {
    if (argc < 11) return 2;
    int me = atoi(argv[2]), n = atoi(argv[3]), port = atoi(argv[4]), events = atoi(argv[5]), per = atoi(argv[6]);
    int times = strchr(argv[9], 'x') ? atoi(strchr(argv[9], 'x') + 1) : 0, stops = 0;
    int secs = atoi(argv[8]), freeze = atoi(argv[9]), effects = atoi(argv[10]);
    set_env("SAVAGEWIND_COOP_SIM", argv[7]);
    set_env("SAVAGEWIND_COOP_BIND", "127.0.0.1");
    CoopNetConfig c = {.mode = me ? COOP_MODE_JOIN : COOP_MODE_HOST, .port = me ? 0 : port};
    if (me) snprintf(c.peer, sizeof c.peer, "127.0.0.1:%d", port);
    snprintf(c.name, sizeof c.name, "P%d", me);
    if (!coop_net_start(&c)) return 3;
    CoopState st = {0};
    st.flags = COOP_FLAG_IN_WORLD, st.pos[0] = (float)(me + 1);
    snprintf(st.weapon, sizeof st.weapon, "Weapon_Sword_044");
    for (int i = 0; i < 3 && i < COOP_ARMOR_SLOTS; i++) snprintf(st.armor[i], 31, "Armor_00%d_Upper", i + 1);
    uint64_t t0 = plat_now_ns(), ready = 0, frozen = 0, done_at = 0;
    static uint8_t seen[COOP_MAX_PLAYERS][20001];
    uint32_t got[COOP_MAX_PLAYERS] = {0}, last[COOP_MAX_PLAYERS] = {0}, order = 0, eff_got = 0, eff_refused = 0, refused = 0;
    int next = 0, id = -1;
    static float lat[COOP_MAX_PLAYERS * 20000];
    int nlat = 0;
    double cpu0 = 0;
    uint64_t wait_sum = 0, wait_max = 0, wait_n = 0, tx0 = 0, rx0 = 0;
    while (plat_now_ns() - t0 < (uint64_t)secs * 1000000000ull) {
        uint64_t w0 = plat_now_ns();
        coop_net_set_local(&st);
        uint64_t held = plat_now_ns() - w0;  // (what the game waits for the network thread)
        wait_sum += held, wait_n++;
        if (held > wait_max) wait_max = held;
        uint32_t with = coop_net_players(5.0);
        id = coop_net_my_id();
        if (!ready && id >= 0 && __builtin_popcount(with) >= n - 1) ready = plat_now_ns(), cpu0 = cpu_s(), tx0 = net_tx_bytes, rx0 = net_rx_bytes;
        if (ready && plat_now_ns() - ready > 1500000000ull) {
            // (each stop of each guest at its own point of the events it sends)
            bool stop = times ? me && stops < times && next >= events * (stops * (n - 1) + me) / ((n - 1) * times + 1)
                              : me == n - 1 && !frozen && next >= events / 4;
            if (freeze && stop) {
                pthread_mutex_lock(&lock);  // (the network thread waits for it: nothing sent, nothing read)
                nap(freeze * 1000);
                pthread_mutex_unlock(&lock);
                frozen = 1, stops++;
            }
            for (int k = 0; k < effects && next < events; k++) {
                Load e = {(uint32_t)id, 0, 0};
                if (!coop_net_send_event(EFFECT, &e, sizeof e)) eff_refused++;
            }
            for (int k = 0; k < per && next < events; k++) {
                Load e = {(uint32_t)id, (uint32_t)next + 1, plat_now_ns()};
                if (!coop_net_send_event(KEEP, &e, sizeof e)) { refused++; break; }  // (asked again next frame)
                next++;
            }
        }
        uint16_t type;
        uint8_t data[COOP_EVENT_DATA];
        int len, origin;
        for (int k = 0; k < 64 && coop_net_next_event_from(&type, data, &len, &origin); k++) {
            Load e;
            memcpy(&e, data, sizeof e);
            if (type == EFFECT) { eff_got++; continue; }
            if (type != KEEP || e.from != (uint32_t)origin || origin >= COOP_MAX_PLAYERS) { order++; continue; }
            if (e.seq <= last[origin] || e.seq > 20000) order++;  // (twice, or out of order)
            else last[origin] = e.seq;
            if (e.seq <= 20000 && !seen[origin][e.seq]) seen[origin][e.seq] = 1, got[origin]++;
            if (nlat < (int)(sizeof lat / sizeof *lat)) lat[nlat++] = (float)((double)(plat_now_ns() - e.at) / 1e6);
        }
        int all = 0;
        for (int p = 0; p < COOP_MAX_PLAYERS; p++) all += p != id && got[p] >= (uint32_t)events;
        if (!done_at && all >= n - 1 && next >= events) done_at = plat_now_ns();
        nap(16);
    }
    double cpu = cpu_s() - cpu0;
    uint32_t lost = 0;
    for (int p = 0; p < n; p++) if (p != id) lost += (uint32_t)events - (got[p] < (uint32_t)events ? got[p] : (uint32_t)events);
    qsort(lat, (size_t)nlat, sizeof *lat, lat_cmp);
    uint32_t s, r;
    bool known;
    coop_net_stats(&s, &r, &known);
    printf("P%d id %d: sent %d (refused %u) missing %u wrong %u | effects %u refused %u | done %.1f s | delay ms median %.0f p99 %.0f"
           " | cpu %.2f s | net KB/s out %.0f in %.0f | game waits us %.1f max %.0f\n", me, id, next, refused, lost, order, eff_got, eff_refused,
           done_at ? (double)(done_at - ready) / 1e9 - 1.5 : -1.0, nlat ? lat[nlat / 2] : 0.0f, nlat ? lat[nlat * 99 / 100] : 0.0f, cpu,
           (double)(net_tx_bytes - tx0) * 1e6 / (double)(plat_now_ns() - ready), (double)(net_rx_bytes - rx0) * 1e6 / (double)(plat_now_ns() - ready),
           (double)wait_sum / 1e3 / (double)(wait_n ? wait_n : 1), (double)wait_max / 1e3);
    fflush(stdout);
    _Exit(lost || order || next < events);
}

static int run(const char *exe, int n, const char *events, const char *per, const char *sim, const char *secs, const char *freeze,
               const char *effects) {
    static int port = 0;
    if (!port) port = 42000 + (int)((plat_now_ns() / 1000000 + (uint64_t)getpid() * 37) % 6000);
    port += 7;
    printf("== %d players, %s events each, %s per frame, network %s, freeze %s s, effects %s\n", n, events, per, sim, freeze, effects);
    fflush(stdout);
    char me[8][4], np[4], po[8];
    snprintf(np, sizeof np, "%d", n), snprintf(po, sizeof po, "%d", port);
    int bad = 0;
#ifdef _WIN32
    intptr_t pid[8];
    for (int i = 0; i < n; i++) {
        snprintf(me[i], sizeof me[i], "%d", i);
        pid[i] = _spawnl(_P_NOWAIT, exe, "netload", "player", me[i], np, po, events, per, sim, secs, freeze, effects, NULL);
        if (!i) nap(300);
    }
    for (int i = 0; i < n; i++) { int st = 1; if (pid[i] == -1 || _cwait(&st, pid[i], 0) == -1 || st) bad++; }
#else
    pid_t pid[8];
    for (int i = 0; i < n; i++) {
        snprintf(me[i], sizeof me[i], "%d", i);
        if (!(pid[i] = fork())) { execl(exe, "netload", "player", me[i], np, po, events, per, sim, secs, freeze, effects, NULL); _exit(9); }
        if (!i) nap(300);
    }
    for (int i = 0; i < n; i++) { int st = 1; if (pid[i] < 0 || waitpid(pid[i], &st, 0) < 0 || st) bad++; }
#endif
    printf("%s\n", bad ? "FAIL" : "PASS");
    fflush(stdout);
    return bad != 0;
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "player")) return player(argc, argv);
    char exe[512];
#ifdef _WIN32
    GetModuleFileNameA(NULL, exe, sizeof exe);
#else
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (len <= 0) return 2;
    exe[len] = 0;
#endif
    if (argc >= 6)
        return run(exe, atoi(argv[1]), argv[2], argv[3], argv[4], argv[5], argc > 6 ? argv[6] : "0", argc > 7 ? argv[7] : "0");
    int bad = 0, only = argc == 2 ? atoi(argv[1]) : 0;
    if (!only || only == 1) bad += run(exe, 2, "600", "4", "60,20,10", "20", "0", "2");
    if (!only || only == 2) bad += run(exe, 4, "400", "2", "60,20,5", "25", "6", "2");
    if (!only || only == 3) bad += run(exe, 8, "150", "1", "40,10,3", "25", "0", "1");
    if (!only || only == 4) bad += run(exe, 5, "300", "1", "80,80,10,10", "40", "2x3", "1");  // (packets out of order, lost, twice; every guest away 3 times)
    return bad != 0;
}
