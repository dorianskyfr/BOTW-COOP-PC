// The weather by climate (runtime/coop/seamless_sky.h).
#include "coop/seamless_sky.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static SkyPlayer at(uint8_t weather, uint8_t climate, float x) {
    return (SkyPlayer){.here = true, .weather = weather, .climate = climate, .pos = {x, 0, 0}};
}
int main(void) {
    bool near;
    SkyPlayer p[SKY_PLAYERS] = {0};
    p[0] = at(3, 7, 0), p[1] = at(1, 7, 3000), p[2] = at(5, 9, 5000), p[3] = at(2, 9, 9000);
    OK(sky_leader(p, 0, -1, &near) == -1);             // the first one: their own game's
    OK(sky_leader(p, 1, -1, &near) == 0 && !near);     // same climate, far: the same sky
    OK(sky_leader(p, 2, -1, &near) == -1);             // another climate: not the host's
    OK(sky_leader(p, 3, -1, &near) == 2);              // two guests without the host in their climate
    p[2].pos[0] = 100;
    OK(sky_leader(p, 2, -1, &near) == 0 && near);      // side by side across a border
    p[2].flags = SKY_BORROWED;
    OK(sky_leader(p, 3, -1, &near) == -1);             // ... which is not the sky of the whole climate
    p[2].pos[0] = 170;
    OK(sky_leader(p, 2, -1, &near) == -1);
    OK(sky_leader(p, 2, 0, &near) == 0);               // let go a little later
    p[2].pos[0] = 185;
    OK(sky_leader(p, 2, 0, &near) == -1);
    p[0].here = false;                                 // the host in a shrine
    OK(sky_leader(p, 1, 0, &near) == -1);
    p[0].here = true, p[0].weather = 0;
    OK(sky_leader(p, 1, -1, &near) == -1);
    p[1].here = false;
    OK(sky_leader(p, 1, -1, &near) == -1);
    // never two players who follow each other: only lower numbers
    for (int i = 0; i < SKY_PLAYERS; i++) p[i] = at((uint8_t)(1 + i), 4, 10.0f * (float)i);
    for (int i = 1; i < SKY_PLAYERS; i++) OK(sky_leader(p, i, -1, &near) == 0);
    SkyWire w = {9, 200, 0, SKY_VER};
    OK(sky_wire_ok(&w, sizeof w, 9) && !sky_wire_ok(&w, sizeof w - 1, 9));
    w.weather = 10;
    OK(!sky_wire_ok(&w, sizeof w, 9));
    w.weather = 1, w.flags = 2;
    OK(!sky_wire_ok(&w, sizeof w, 9));
    w.flags = 1, w.ver = 2;
    OK(!sky_wire_ok(&w, sizeof w, 9));
    printf("sky: ok\n");
    return 0;
}
