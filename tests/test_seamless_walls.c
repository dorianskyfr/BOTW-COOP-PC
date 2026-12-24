// The broken walls of a shrine (runtime/coop_walls.h).
#include "coop_walls.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    WallSet a = {0}, b = {0};
    WallWire w;
    OK(!walls_pack(&a, 5, &w));  // (nothing broken: nothing told)
    OK(!walls_add(&a, 0));
    for (uint32_t i = 1; i <= 60; i++) OK(walls_add(&a, i));
    OK(!walls_add(&a, 7) && a.n == 60);
    OK(!walls_pack(&a, 0, &w));
    for (int k = 0; k < 3; k++) {  // (60 walls: three packets)
        OK(walls_pack(&a, 5, &w));
        OK(walls_wire_ok(&w, sizeof w, 5) && !walls_wire_ok(&w, sizeof w, 6) && !walls_wire_ok(&w, sizeof w - 1, 5));
        for (int i = 0; i < w.n; i++) walls_add(&b, w.hash[i]);
    }
    OK(b.n == 60);
    for (uint32_t i = 1; i <= 60; i++) OK(walls_has(&b, i));
    OK(walls_pack(&a, 5, &w) && w.hash[0] == 1);  // (and from the start again)
    w.n = WALLS_WIRE + 1;
    OK(!walls_wire_ok(&w, sizeof w, 5));
    w.n = 1, w.ver = 9;
    OK(!walls_wire_ok(&w, sizeof w, 5));
    for (uint32_t i = 100; i < 300; i++) walls_add(&b, i);
    OK(b.n == WALLS_MAX);
    printf("walls: ok\n");
    return 0;
}
