// A simulated extra player for a game running on this PC: the real network code (runtime/coop_net.c), no game. It joins
// and sends the world / item events it reads on its input, so that shares of three or more players can be mixed on
// purpose. What it shows is how the GAME handles them; it is not a third person's test.
//   sim_player HOST:PORT NAME        then, one per line:
//     pos X Y Z                      where the player stands (the main field)
//     flag HASHID NAME               a flag turned on there (HASHID 0: story)
//     item COUNT NAME                what came with it
//     drop NAME                      an item laid down there, shared
//     race                           from now on: whatever another player picks up, this one did at the same moment
//     entry N CATCHUP NAME           a step of its journal (CATCHUP 1) that says N rewards follow, or one just done (0)
//     given COUNT NAME               one of those rewards
//     wait MS | quit
// SIM_MODE=0 or 1: it says it plays in Normal or in Expert. SIM_NO_HELLO: it never says who it is.
// A dish given to it is never answered (a player lost before the answer).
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
typedef struct { uint8_t kind, n_items, catchup, pad; char flag[80]; uint8_t who[16]; } Entry;  // (seamless_progress.inc)
typedef struct { uint8_t ver, mode, pad[2]; char uid[33], play[33], name[32]; } Hello;        // (seamless_identity.inc)

static CoopState st;
static bool race;
static char next_line[256];
static int next_ready;  // (atomic) 1: a line waits, 2: the input ended
static void *reader(void *x) {  // (the player goes on while no line comes)
    char l[256];
    while (fgets(l, sizeof l, stdin)) {
        while (__atomic_load_n(&next_ready, __ATOMIC_ACQUIRE)) nanosleep(&(struct timespec){0, 5000000}, NULL);
        memcpy(next_line, l, sizeof l);
        __atomic_store_n(&next_ready, 1, __ATOMIC_RELEASE);
    }
    while (__atomic_load_n(&next_ready, __ATOMIC_ACQUIRE)) nanosleep(&(struct timespec){0, 5000000}, NULL);
    __atomic_store_n(&next_ready, 2, __ATOMIC_RELEASE);
    return x;
}
static void run_for(int ms) {
    uint64_t end = plat_now_ns() + (uint64_t)ms * 1000000ull;
    do {
        uint16_t type;
        uint8_t data[COOP_EVENT_DATA];
        int len, origin;
        coop_net_set_local(&st);
        while (coop_net_next_event_from(&type, data, &len, &origin)) {
            if (type == COOP_EV_DISH) printf("a dish came from player %d: no answer\n", origin), fflush(stdout);
            if (type != COOP_EV_DROP_GONE || len != (int)sizeof(CoopDropGone)) continue;
            printf("player %d: item gone%s\n", origin, race ? ": taken here too" : ""), fflush(stdout);
            if (race && ((const CoopDropGone *)data)->reason == COOP_DROP_PICKED) coop_net_send_event(type, data, len);
        }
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
    st.flags = COOP_FLAG_IN_WORLD, st.area = (uint32_t)crc32(0, (const Bytef *)"MainField", 9);
    for (int i = 0; i < 100 && (coop_net_my_id() < 0 || !coop_net_players(3.0)); i++) run_for(100);
    printf("%s: slot %d, players %x\n", argv[2], coop_net_my_id(), coop_net_players(3.0)), fflush(stdout);
    Hello h = {.ver = 1, .mode = getenv("SIM_MODE") ? (uint8_t)atoi(getenv("SIM_MODE")) : 0xff};
    uint64_t id[2] = {plat_now_ns(), (uint64_t)crc32(0, (const Bytef *)argv[2], (uInt)strlen(argv[2]))};
    snprintf(h.uid, sizeof h.uid, "%016llx%016llx", (unsigned long long)id[0], (unsigned long long)id[1]);
    snprintf(h.name, sizeof h.name, "%s", argv[2]);
    if (!getenv("SIM_NO_HELLO")) coop_net_send_event(202, &h, sizeof h);
    char l[256];
    pthread_t rd;
    if (pthread_create(&rd, NULL, reader, NULL)) return 4;
    for (;;) {
        int r;
        while (!(r = __atomic_load_n(&next_ready, __ATOMIC_ACQUIRE))) run_for(10);
        if (r == 2) break;
        memcpy(l, next_line, sizeof l);
        __atomic_store_n(&next_ready, 0, __ATOMIC_RELEASE);
        Flag f = {.area = (uint32_t)crc32(0, (const Bytef *)"MainField", 9)};
        Item it = {0};
        Entry j = {0};
        int ms;
        bool sent = true;
        if (!strncmp(l, "quit", 4)) break;
        CoopDrop d = {.area = f.area, .life = -1};
        static uint32_t made;
        if (sscanf(l, "wait %d", &ms) == 1) run_for(ms);
        else if (sscanf(l, "pos %f %f %f", &st.pos[0], &st.pos[1], &st.pos[2]) == 3) run_for(200);
        else if (sscanf(l, "flag %u %95s", &f.hashid, f.flag) == 2) {
            memcpy(f.pos, st.pos, sizeof f.pos);
            sent = coop_net_send_event(1, &f, sizeof f);
        } else if (sscanf(l, "item %d %63s", &it.count, it.name) == 2) sent = coop_net_send_event(2, &it, sizeof it);
        else if (sscanf(l, "entry %d %d %79s", &ms, &r, j.flag) == 3) {
            j.kind = 1, j.n_items = (uint8_t)ms, j.catchup = (uint8_t)r;
            sent = coop_net_send_event(200, &j, sizeof j);
        } else if (sscanf(l, "given %d %63s", &it.count, it.name) == 2) sent = coop_net_send_event(201, &it, sizeof it);
        else if (!strncmp(l, "race", 4)) race = true;
        else if (sscanf(l, "drop %47s", d.name) == 1) {
            d.id = COOP_DROP_ID | coop_net_id_tag() | ++made;
            memcpy(d.pos, st.pos, sizeof d.pos);
            sent = coop_drop_ok(&d) && coop_net_send_event(COOP_EV_DROP, &d, sizeof d);
        } else sent = false;
        printf("%s: %s%.200s", argv[2], sent ? "" : "NOT sent: ", l), fflush(stdout);
        run_for(20);
    }
    run_for(1000);
    coop_net_stop();
    return 0;
}
