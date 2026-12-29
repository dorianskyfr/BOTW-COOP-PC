// Two games' dragons at the same place of their path (runtime/coop/seamless_dragon.h).
#include "coop/seamless_dragon.h"
#include <stdio.h>
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    OK(sd_leads(60, 1, 5, 0));    // the host comes late: the guest's dragon stays where it is
    OK(!sd_leads(5, 0, 60, 1));
    OK(sd_leads(10, 0, 11, 1));   // together: the lower number, on both sides
    OK(!sd_leads(11, 1, 10, 0));
    OK(sd_align(500, 1, 900, 99));
    OK(sd_align(500, 1, 50, 99));       // it has just appeared
    OK(!sd_align(20, 1, 900, 99));      // near enough
    OK(!sd_align(500, 1, 900, 1));      // just done
    OK(!sd_align(500, 60, 50, 99));     // our Link is at it: never moved under his eyes
    OK(sd_align(500, 60, 900, 99));
    OK(!sd_align(NAN, 1, 900, 99));
    OK(sd_place_ok(3.5f, 6) && !sd_place_ok(6.0f, 6) && !sd_place_ok(-1, 6) && !sd_place_ok(NAN, 6) && !sd_place_ok(1, 100000));
    puts("ok");
    return 0;
}
