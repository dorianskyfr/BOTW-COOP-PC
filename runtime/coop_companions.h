// Who fights beside each player in the assaults on the Divine Beasts (BOTW Seamless Coop, runtime/coop/npc.inc).
// Rules only: no game access, tested by tests/test_seamless_companions.c.
#pragma once
#include <stdbool.h>
#include <string.h>

// Each game has its own: the player rides on Sidon's back, stays inside Riju's shield, flies with Teba. They stand on the
// map (a HashId), so the shared villagers took them too: the partner's copy went where the owner's was, and a player
// thrown into the water of the East Reservoir could not climb on Sidon's back again (seen 2026-12-27, Sidon 270 m away).
static inline bool npc_companion(const char *name) {
    static const char *const own[] = {
        "Npc_Zora030",           // Sidon in the battle of Vah Ruta (Npc_ZoraB001 is the one on the dock)
        "Npc_oasis033",          // Riju before and in the battle of Vah Naboris
        "Npc_ValleyVillage031",  // Teba in the battle of Vah Medoh
    };
    for (size_t i = 0; i < sizeof own / sizeof *own; i++)
        if (!strcmp(name, own[i])) return true;
    return false;
}
