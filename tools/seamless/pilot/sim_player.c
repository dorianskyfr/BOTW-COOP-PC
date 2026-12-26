// A simulated extra player for a game running on this PC: the real network code (runtime/coop_net.c), no game. It joins
// and sends the world / item events it reads on its input, so that shares of three or more players can be mixed on
// purpose. What it shows is how the GAME handles them; it is not a third person's test.
//   sim_player HOST:PORT NAME        then, one per line:
//     pos X Y Z                      where the player stands (the main field)
//     flag HASHID NAME               a flag turned on there (HASHID 0: story)
//     item COUNT NAME                what came with it
//     wait MS | quit
#define _GNU_SOURCE
#include <stdint.h>
#include "coop_net.c"
#include "coop_steam.c"
#include <zlib.h>
uint64_t rt_log_bytes;
void rt_log_capped(void) {}
void coop_upnp_start(int port) { (void)port; }
void coop_upnp_stop(void) {}
void coop_upnp_shutdown(void) {}
void coop_upnp_status(CoopUpnpStatus *out) { memset(out, 0, sizeof *out); }
uint64_t plat_now_ns(void) {
#ifdef _WIN32
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (uint64_t)((double)t.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
}
typedef struct { float pos[3]; uint32_t hashid; char flag[96]; uint32_t area; } Flag;  // (world.inc EvWorld)
typedef struct { int32_t count; char name[64]; } Item;                                 // (world.inc EvItem)

static CoopState st;
static void run_for(int ms) {
    uint64_t end = plat_now_ns() + (uint64_t)ms * 1000000ull;
    do {
        uint16_t type;
        uint8_t data[COOP_EVENT_DATA];
        int len, origin;
        coop_net_set_local(&st);
        while (coop_net_next_event_from(&type, data, &len, &origin)) {}
        struct timespec t = {0, 10000000};
        nanosleep(&t, NULL);
    } while (plat_now_ns() < end);
}
int main(int argc, char **argv) {
    if (argc != 3) return fprintf(stderr, "sim_player HOST:PORT NAME\n"), 2;
    CoopNetConfig c = {.mode = COOP_MODE_JOIN};
    snprintf(c.peer, sizeof c.peer, "%s", argv[1]);
    snprintf(c.name, sizeof c.name, "%s", argv[2]);
    const char *code = getenv("SAVAGEWIND_COOP_CODE");  // (the room's code)
    snprintf(c.code, sizeof c.code, "%s", code ? code : "");
    if (!coop_net_start(&c)) return 3;
    st.flags = COOP_FLAG_IN_WORLD;
    for (int i = 0; i < 100 && (coop_net_my_id() < 0 || !coop_net_players(3.0)); i++) run_for(100);
    printf("%s: slot %d, players %x\n", argv[2], coop_net_my_id(), coop_net_players(3.0)), fflush(stdout);
    char l[256];
    while (fgets(l, sizeof l, stdin)) {
        Flag f = {.area = (uint32_t)crc32(0, (const Bytef *)"MainField", 9)};
        Item it = {0};
        int ms;
        bool sent = true;
        if (!strncmp(l, "quit", 4)) break;
        if (sscanf(l, "wait %d", &ms) == 1) run_for(ms);
        else if (sscanf(l, "pos %f %f %f", &st.pos[0], &st.pos[1], &st.pos[2]) == 3) run_for(200);
        else if (sscanf(l, "flag %u %95s", &f.hashid, f.flag) == 2) {
            memcpy(f.pos, st.pos, sizeof f.pos);
            sent = coop_net_send_event(1, &f, sizeof f);
        } else if (sscanf(l, "item %d %63s", &it.count, it.name) == 2) sent = coop_net_send_event(2, &it, sizeof it);
        else sent = false;
        printf("%s: %s%.200s", argv[2], sent ? "" : "NOT sent: ", l), fflush(stdout);
        run_for(20);
    }
    run_for(1000);
    coop_net_stop();
    return 0;
}
