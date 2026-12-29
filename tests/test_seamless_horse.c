// Which horse is ours (runtime/coop/seamless_horse.h).
#include "coop/seamless_horse.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    ShMine none = {0}, m = {.actor = 5, .id = 9, .name = "GameRomHorse01", .saddle = "GameRomHorseSaddle_01"};
    OK(sh_ours(&m, 5, 9, "GameRomHorse01", "", 50, 1, -1));                                  // the same object
    OK(!sh_ours(&m, 5, 10, "GameRomHorse02", "GameRomHorseSaddle_01", 50, 99, -1));          // its place, another horse
    OK(sh_ours(&m, 6, 11, "GameRomHorse01", "GameRomHorseSaddle_01", 50, 99, -1));           // made again
    OK(!sh_ours(&m, 6, 11, "GameRomHorse01", "GameRomHorseSaddle_01", 50, 8, -1));           // a traveller beside it
    OK(!sh_ours(&m, 6, 11, "GameRomHorse01", "GameRomHorseSaddle_02", 50, 99, -1));
    OK(!sh_ours(&none, 6, 11, "GameRomHorse00S", "GameRomHorseSaddle_00S", 5, 99, -1));      // never ridden, never called
    OK(!sh_ours(&none, 0, 0, "GameRomHorse01", "", 5, 99, 2));                               // wild
    OK(sh_ours(&none, 6, 11, "GameRomHorse03", "GameRomHorseSaddle_01", 8, 99, 12));         // it came to the whistle
    OK(!sh_ours(&none, 6, 11, "GameRomHorse03", "GameRomHorseSaddle_01", 40, 99, 12));
    OK(!sh_ours(&none, 6, 11, "GameRomHorse03", "GameRomHorseSaddle_01", 8, 99, 31));
    OK(!sh_ours(&none, 6, 11, "GameRomHorse03", "GameRomHorseSaddle_01", 8, 5, 12));
    OK(sh_wrong(9, 6, 1) && !sh_wrong(9, 6, .2f) && !sh_wrong(7, 6, 5));
    printf("horse: ok\n");
    return 0;
}
