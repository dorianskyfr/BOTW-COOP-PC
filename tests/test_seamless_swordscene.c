// The Master Sword's and its Trial's scenes are each player's own (runtime/coop_swordscene.h).
#include "coop_swordscene.h"
#include <stdio.h>
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("line %d: %s\n", __LINE__, #x)))
int main(void) {
    static const char *const own[] = {"Demo202_0", "Demo202_1", "Demo202_2", "Demo202_3", "Demo203_0", "Demo204_0", "Demo205_1",
                                      "Demo206_0", "Demo207_0", "Demo208_0", "Demo210_0", "Demo211_0", "Demo300_0", "Demo104_1"};
    static const char *const shared[] = {"Demo200_0", "Demo201_0", "Demo209_0", "Demo299_0", "Demo212_0", "Demo220_0",
                                         "Demo104_0", "Demo109_1", "Demo301_0", "Demo020_4", "Demo2", "Demo204", "SDemo_202_0", "Npc_King_Common", ""};
    for (size_t i = 0; i < sizeof own / sizeof *own; i++)
        if (!sword_own_scene(own[i])) bad++, printf("%s is shared\n", own[i]);
    for (size_t i = 0; i < sizeof shared / sizeof *shared; i++)
        if (sword_own_scene(shared[i])) bad++, printf("%s is own\n", shared[i]);
    CHECK(!bad);
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
