// A guest whose place the host gave away comes back in the same game (no restart): 2 or 3 real copies of
// runtime/coop_net.c over loopback UDP. Shorter delays than the game's, so that it ends. A simulation on one PC.
//   full:  silent while the room is full: somebody else takes its place, then leaves
//   queue: silent for so long that the host cannot keep what waits for it (evq_full_player)
//   old:   the same, with a guest of a version that does not know how to come back: it keeps its place and its session
//          (it was ignored until its game was closed), and only misses some of what the host sent
// In the first two it must be a player again, under a new session (the journal is then sent to it again), what it had sent must
// reach the host once each, in order, and what the host sends after that must reach it.
#define _GNU_SOURCE
#include <stdint.h>
#define CONN_LIVE_NS 1500000000ull
#define CONN_FORGET_NS 3000000000ull
#define EVQ_HARD 300
static unsigned hello_bit = 0x100;
#define SZ_HELLO_REJOINS hello_bit
#include "coop_net.c"
#include "coop_steam.c"
#ifndef _WIN32
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#else
#include <process.h>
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
static void set_env(const char *k, const char *v) { _putenv_s(k, v); }
#else
uint64_t plat_now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
static void nap(int ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
static void set_env(const char *k, const char *v) { setenv(k, v, 1); }
#endif


typedef struct { uint32_t from, seq; } Load;
#define LAST 0xffffffu  // the host's last event
#define N_GUEST 140     // events the guest sends in all

static uint64_t t0;
static double t(void) { return (double)(plat_now_ns() - t0) / 1e9; }
static int next_seq;
static bool say(uint32_t seq) {
    Load e = {(uint32_t)coop_net_my_id(), seq};
    return coop_net_send_event(1, &e, sizeof e);  // (EV_WORLD: must arrive)
}
// one frame; what arrived from `who` is checked: once each, in order (gaps: the host's events while we were away)
static uint32_t last_in, wrong, got, gaps;
static bool ended;
static void frame(int who) {
    static CoopState st = {.flags = COOP_FLAG_IN_WORLD};
    coop_net_set_local(&st);
    uint16_t type;
    uint8_t data[COOP_EVENT_DATA];
    int len, origin;
    while (coop_net_next_event_from(&type, data, &len, &origin)) {
        Load e;
        memcpy(&e, data, sizeof e);
        if (type != 1 || origin != who) continue;
        if (e.seq == LAST) { ended = true; continue; }
        if (e.seq <= last_in) wrong++;
        else if (e.seq != last_in + 1) gaps++;
        if (e.seq > last_in) last_in = e.seq;
        got++;
    }
    nap(16);
}
static int player(const char *role, const char *mode, int port) {
    bool host = !strcmp(role, "host"), full = !strcmp(mode, "full"), old = !strcmp(mode, "old");
    if (old && !host) hello_bit = 0x300;
    set_env("SAVAGEWIND_COOP_BIND", "127.0.0.1");
    if (full) set_env("SAVAGEWIND_COOP_MAX_PLAYERS", "2");
    CoopNetConfig c = {.mode = host ? COOP_MODE_HOST : COOP_MODE_JOIN, .port = host ? port : 0};
    if (!host) snprintf(c.peer, sizeof c.peer, "127.0.0.1:%d", port);
    snprintf(c.name, sizeof c.name, "%s", role);
    t0 = plat_now_ns();
    if (!coop_net_start(&c)) return 3;
    if (!strcmp(role, "other")) {  // (takes the free place for a second)
        while (t() < 10 && !(coop_net_my_id() >= 0 && coop_net_players(1.0))) frame(0);
        bool in = coop_net_my_id() >= 0;
        for (double end = t() + 1; t() < end;) frame(0);
        printf("other: %s\n", in ? "took the place" : "never got in"), fflush(stdout);
        _Exit(!in);
    }
    if (host) {
        uint64_t first = 0, now = 0;
        bool burst = false;
        double away = 0;
        while (t() < 19) {
            frame(1);
            uint64_t s = coop_net_player_session(1);
            if (s) { if (!first) first = s; now = s; }
            if (last_in >= 50 && !away) away = t();
            if (!full && away && !burst && t() > away + 1.2) {  // (the guest is silent now)
                burst = true;
                for (int i = 0; i < 500; i++) say((uint32_t)++next_seq);
            } else if (first && t() < 17) say((uint32_t)++next_seq);
            if (t() > 17 && !ended) ended = say(LAST);
        }
        bool ok = got == N_GUEST && !wrong && !gaps && (now != first) == !old;
        printf("host: %u of the guest's %d events, %u wrong, %u missing, session %s\n", got, N_GUEST, wrong, gaps,
               now != first ? "new" : "the SAME"), fflush(stdout);
        _Exit(!ok);
    }
    uint64_t mine = 0;
    double away = 0;
    while (t() < 21) {
        frame(0);
        if (coop_net_my_id() < 0 || !coop_net_players(1.0)) continue;
        if (!mine) mine = coop_net_player_session(coop_net_my_id());
        if (next_seq < 60 || (away && next_seq < N_GUEST)) next_seq += say((uint32_t)next_seq + 1);
        if (next_seq == 60 && !away) {
            for (int i = 0; i < 4; i++) frame(0);
            for (int i = 0; i < 20; i++) next_seq += say((uint32_t)next_seq + 1);  // (on their way when it stops)
            nap(30);
            pthread_mutex_lock(&lock);  // (the network thread waits for it: nothing sent, nothing read)
            nap(full ? 7000 : 4000);
            pthread_mutex_unlock(&lock);
            away = t();
        }
    }
    bool renewed = coop_net_player_session(coop_net_my_id()) != mine;
    printf("guest: %u events, %u wrong, %s, the host's last one %s, slot %d\n", got, wrong, renewed ? "new session" : "SAME session",
           ended ? "came" : "NEVER came", coop_net_my_id()), fflush(stdout);
    _Exit(!(ended && !wrong && renewed == !old));
}
// (Windows keeps ranges of ports for itself: a GitHub runner refused 52528 and 52535, 2026-12-26)
static bool port_free(int port) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
#ifdef _WIN32
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return false;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    bool ok = s != INVALID_SOCKET && !bind(s, (struct sockaddr *)&a, sizeof a);
    if (s != INVALID_SOCKET) closesocket(s);
#else
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    bool ok = s >= 0 && !bind(s, (struct sockaddr *)&a, sizeof a);
    if (s >= 0) close(s);
#endif
    return ok;
}
static int run(const char *exe, const char *mode) {
    static int port;
    // each scenario its own ports: run_tests.ps1 runs them at the same time
    if (!port) port = 20000 + (!strcmp(mode, "queue") ? 10000 : !strcmp(mode, "old") ? 20000 : 0) + (int)(plat_now_ns() / 1000000 % 8000);
    for (int i = 0; i < 200; i++) if (port_free(port += 7)) break;
    char po[8];
    snprintf(po, sizeof po, "%d", port);
    const char *roles[] = {"host", "guest", "other"};
    int n = strcmp(mode, "full") ? 2 : 3, bad = 0;
    printf("== %s\n", mode), fflush(stdout);
#ifdef _WIN32
    intptr_t pid[3];
#else
    pid_t pid[3];
#endif
    for (int i = 0; i < n; i++) {
        nap(i == 2 ? 4500 : i ? 300 : 0);
#ifdef _WIN32
        pid[i] = _spawnl(_P_NOWAIT, exe, "rejoin", roles[i], mode, po, NULL);
#else
        if (!(pid[i] = fork())) { execl(exe, "rejoin", roles[i], mode, po, NULL); _exit(9); }
#endif
    }
    for (int i = 0; i < n; i++) {
        int st = 1;
#ifdef _WIN32
        if (pid[i] == -1 || _cwait(&st, pid[i], 0) == -1 || st) bad++;
#else
        if (pid[i] < 0 || waitpid(pid[i], &st, 0) < 0 || st) bad++;
#endif
    }
    printf("%s\n", bad ? "FAIL" : "PASS"), fflush(stdout);
    return bad != 0;
}
// Three players: one starts its game again while another says nothing (a loading screen, a bad line). What waits for the silent
// one must still wait for it: its link was cleared too, and it came back without the chests and kills of that time.
static int silent_kept(void) {
    set_env("SAVAGEWIND_COOP_MULTIWORLD", "1");
    host_mode = true, my_id = 0, partner_pid = 1;
    uint64_t now = plat_now_ns();
    for (int g = 1; g <= 2; g++) conn[g].used = true, conn[g].session = 100u + (unsigned)g;
    conn[1].last_ns = now, conn[2].last_ns = now - (now > 60000000000ull ? 60000000000ull : now - 1);
    Load e = {0, 7};
    bool put = link_push(2, 1, &e, sizeof e, 0);
    int before = wl[2].out_count;
    conn[1].session = 201;
    link_new_session(1);
    bool ok = put && before == 1 && wl[2].out_count == 1 && !wl[1].out_count;
    // alone with the one that starts again: everything starts again, as with two players
    conn[2] = (typeof(conn[2])){0};
    link_new_session(1);
    ok = ok && wl[2].out_count == 0;
    printf("== a silent third player\n%s\n", ok ? "PASS" : "FAIL"), fflush(stdout);
    link_reset(1), link_reset(2), host_mode = false, partner_pid = -1;
    memset(conn, 0, sizeof conn);
    return !ok;
}
int main(int argc, char **argv) {
    if (argc == 4) return player(argv[1], argv[2], atoi(argv[3]));
    char exe[512];
#ifdef _WIN32
    GetModuleFileNameA(NULL, exe, sizeof exe);
#else
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (len <= 0) return 2;
    exe[len] = 0;
#endif
    if (argc == 2) return run(exe, argv[1]) != 0;  // (one scenario)
    int bad = silent_kept();
    if (argc == 3) return bad != 0;  // (that one alone)
    bad += run(exe, "full");
    bad += run(exe, "queue");
    bad += run(exe, "old");
    return bad != 0;
}
