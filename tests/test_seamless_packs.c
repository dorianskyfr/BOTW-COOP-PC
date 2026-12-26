// The memory of the actor packs (runtime/coop/seamless_packs.h): asks the disk once, notices a pack that comes later, never
// mixes two names up, goes on when full, and several threads may ask. No game.
#include <stdio.h>
#include "coop/seamless_packs.h"
static int fails, asked;
#define CHECK(x) do { if (!(x)) fails++, printf("line %d: %s\n", __LINE__, #x); } while (0)
static bool later;
static bool disk(const char *a) {
    __atomic_add_fetch(&asked, 1, __ATOMIC_RELAXED);
    return !strncmp(a, "Have", 4) || (later && !strcmp(a, "Late"));
}
static SpCache c = {.lock = PTHREAD_MUTEX_INITIALIZER};
static void *many(void *x) {
    for (int r = 0; r < 200; r++)
        for (int i = 0; i < 100; i++) {
            char n[32];
            snprintf(n, sizeof n, "%s_%d", i & 1 ? "Have" : "Miss", i);
            if (sp_have(&c, n, 1, disk) != (i & 1)) __atomic_add_fetch(&fails, 1, __ATOMIC_RELAXED);
        }
    return x;
}
int main(void) {
    for (int i = 0; i < 1000; i++) CHECK(sp_have(&c, "Have_A", (uint64_t)i * SP_AGAIN_NS, disk));
    CHECK(asked == 1);
    CHECK(!sp_have(&c, "Late", 0, disk) && !sp_have(&c, "Late", SP_AGAIN_NS - 1, disk) && asked == 2);
    later = true;
    CHECK(sp_have(&c, "Late", SP_AGAIN_NS, disk) && asked == 3);
    CHECK(!sp_have(&c, "Hav", 0, disk) && sp_have(&c, "Have", 0, disk) && !sp_have(&c, "", 0, disk));
    char l[100];
    memset(l, 'x', sizeof l), l[99] = 0;
    CHECK(!sp_have(&c, l, 0, disk) && !sp_have(&c, l, 1, disk));
    pthread_t t[6];
    for (int i = 0; i < 6; i++) pthread_create(&t[i], NULL, many, NULL);
    for (int i = 0; i < 6; i++) pthread_join(t[i], NULL);
    CHECK(c.n == 5 + 100);
    for (int i = 0; i < 3000; i++) {
        char n[32];
        snprintf(n, sizeof n, "%s%d", i % 3 ? "Have" : "No", i);
        CHECK(sp_have(&c, n, 0, disk) == !!(i % 3) && sp_have(&c, n, 0, disk) == !!(i % 3));
    }
    CHECK(c.n == SP_SLOTS / 2);
    puts(fails ? "seamless packs: FAILED" : "seamless packs: ok");
    return fails != 0;
}
