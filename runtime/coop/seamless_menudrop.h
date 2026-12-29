// BOTW Seamless Coop (HELDMENU): an item seen off our Link while the menu is open, is it dropped? Plain C, no game:
// tests/test_seamless_menudrop.c.
//
// Real game of two players, 2026-12-28: with the menu open, Link's pose put his long spear 0.63 to 0.73 m from the bones
// followed. It was taken for a dropped one: the partner saw a second spear on the ground and could pick it up (it did, once
// in five), ours was then deleted while the pouch still had it. One really dropped from the menu lies 1.5 m away or more;
// one nearer is shared as soon as the pouch lets go of it, when the menu closes.
#ifndef SEAMLESS_MENUDROP_H
#define SEAMLESS_MENUDROP_H
#include <stdbool.h>
#define SS_HELD_AWAY_M 1.2f
// was_held: the very actor our Link held or wore a moment ago. on_link_m: how near a bone counts as "still on him".
static bool ss_menu_dropped(bool was_held, bool heldmenu, float bone_m, float on_link_m) {
    return bone_m >= (was_held && heldmenu ? SS_HELD_AWAY_M : on_link_m);
}
#endif
