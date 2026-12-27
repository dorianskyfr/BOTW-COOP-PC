// The companions of the Divine Beasts' assaults are never moved to the partner's (runtime/coop_companions.h).
#include "coop_companions.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))

int main(void) {
    CHECK(npc_companion("Npc_Zora030") && npc_companion("Npc_oasis033") && npc_companion("Npc_ValleyVillage031"));
    // the villagers of the same places stay shared
    CHECK(!npc_companion("Npc_Zora003") && !npc_companion("Npc_Zora0301") && !npc_companion("Npc_oasis003"));
    CHECK(!npc_companion("Npc_ValleyVillage010") && !npc_companion(""));
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad != 0;
}
