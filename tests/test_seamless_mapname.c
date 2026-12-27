// The flag of a placed enemy the game made stronger (runtime/coop_mapname.h).
#include "../runtime/coop_mapname.h"
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
int main(void) {
    char f[96];
    // a stronger one: the map's name
    CHECK(map_name_differs("Enemy_Bokoblin_Middle", 7, "Enemy_Bokoblin_Junior", 7));
    CHECK(map_flag_make(f, sizeof f, "Enemy_Bokoblin_Junior", 3382489104u));
    CHECK(!strcmp(f, "MainField_Enemy_Bokoblin_Junior_3382489104"));
    // the same name, another object, no object, not an enemy: unchanged
    CHECK(!map_name_differs("Enemy_Bokoblin_Junior", 7, "Enemy_Bokoblin_Junior", 7));
    CHECK(!map_name_differs("Enemy_Bokoblin_Middle", 7, "Enemy_Bokoblin_Junior", 8));
    CHECK(!map_name_differs("Enemy_Bokoblin_Middle", 0, "Enemy_Bokoblin_Junior", 0));
    CHECK(!map_name_differs("Weapon_Sword_004", 7, "Weapon_Sword_001", 7));
    CHECK(!map_name_differs("Enemy_Bokoblin_Middle", 7, "LinkTagAnd", 7));
    // a partner's flag finds our copy whatever its strength; never a barrel for an enemy; off: names only
    CHECK(map_name_may_match("Enemy_Bokoblin_Junior", "Enemy_Bokoblin_Senior", true));
    CHECK(!map_name_may_match("Enemy_Bokoblin_Junior", "Enemy_Bokoblin_Senior", false));
    CHECK(map_name_may_match("Barrel", "Barrel", false));
    CHECK(!map_name_may_match("Barrel", "Enemy_Bokoblin_Senior", true));
    CHECK(!map_name_may_match("Barrel", "Kibako", true));
    // no cut names
    char s[16];
    CHECK(!map_flag_make(s, sizeof s, "Enemy_Bokoblin_Junior", 1));
    puts("ok");
    return 0;
}
