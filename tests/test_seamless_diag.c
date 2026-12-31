// The lines of the log that become events of the diagnostic journal, and what is taken out of the others (runtime/coop_diag_text.h).
#include <assert.h>
#include "../runtime/coop_diag_text.h"
static char o[900];
static const char *ev(const char *line, const char *kind) {
    const DgRow *r = NULL;
    o[0] = 0;
    if (!dg_event(line, 1, &r, o, sizeof o)) return "";
    if (strcmp(r->kind, kind)) { printf("kind %s, expected %s: %s\n", r->kind, kind, line); assert(0); }
    return o;
}
#define SAYS(line, kind, want) do { const char *g = ev(line, kind); if (strcmp(g, want)) { printf("got  %s\nwant %s\n", g, want); assert(0); } } while (0)
static const char *clean(const char *l) { snprintf(o, sizeof o, "%s", l); dg_clean(o); return o; }
int main(void) {
    SAYS("[coop] objects: Barrel_A 123456 moved here: ours (claim 1)\n", "authority", "\"obj\":\"123456\",\"name\":\"Barrel_A\",\"to\":1,\"why\":\"moved\"");
    SAYS("[coop] objects: Barrel_A 123456 is the other player's now (claim 3, player 0)\n", "authority", "\"obj\":\"123456\",\"name\":\"Barrel_A\",\"to\":0,\"why\":\"theirs\"");
    SAYS("[coop] enemy Enemy_Bokoblin_Junior 42 died here\n", "object", "\"op\":\"destroy\",\"obj\":\"42\",\"name\":\"Enemy_Bokoblin_Junior\",\"why\":\"killed here\"");
    SAYS("[coop] share from the other player: got rupees x20\n", "reward", "\"op\":\"give\",\"src\":\"share\",\"item\":\"rupees\",\"count\":20");
    SAYS("[coop] save icon: native hidden (state 12, worker 0)\n", "save", "\"op\":\"indicator\",\"state\":12,\"worker\":0,\"display\":\"hidden\"");
    SAYS("[coop] save icon: still up 12 s after the last save (asked 1): put away\n", "save", "\"op\":\"left up\",\"state\":1,\"result\":\"put away\"");
    SAYS("[seamless] loot: loose PutRupee: the one of that place we have already: not paid twice\n", "reward", "\"op\":\"have\",\"src\":\"loot\",\"item\":\"PutRupee\",\"count\":1");
    SAYS("[seamless] loot: PutRupee_Red #0 of 77 went beside us (1.3 m), not into our bag (has 0, had 0)\n", "reward", "\"op\":\"missed\",\"src\":\"loot\",\"item\":\"PutRupee_Red\",\"count\":1");
    SAYS("[seamless] legs: player 0 hurt leg 3 of Guardian 888231907: it breaks here too (life 0)\n", "object", "\"op\":\"destroy\",\"obj\":\"888231907\",\"name\":\"Guardian leg\",\"why\":\"broken by a partner\"");
    SAYS("[coop] road Npc_Road_018 c3d56521: JUMPED 6.4 m on our screen, 20.1 m from our player (own AI)\n", "physfix", "\"name\":\"Npc_Road_018\",\"obj\":\"c3d56521\",\"d\":6.4,\"why\":\"jumped on our screen\"");
    SAYS("[coop] ping: player 2's ping 24 removed (deleted from the map: sent)\n", "marker", "\"p\":2,\"id\":24,\"op\":\"removed\",\"reason\":\"deleted from the map: sent\"");
    SAYS("[coop] chest motion: TBox_Field_Wood 123 vertical 13.2 m/s (owner 2, claim 4, ice 1, float 0, runes 3)\n", "physfix",
         "\"name\":\"TBox_Field_Wood\",\"obj\":\"123\",\"vy\":13.2,\"owner\":2,\"claim\":4,\"ice\":1,\"float\":0,\"runes\":3");
    SAYS("[seamless] deathbag: Item_Cook_A_01 x1 got since the save: back\n", "item", "\"op\":\"add\",\"item\":\"Item_Cook_A_01\",\"count\":1,\"src\":\"restore\"");
    SAYS("[seamless] passage: Wall_Flag_1 destroyed by player 2\n", "progress", "\"flag\":\"Wall_Flag_1\",\"p\":2");
    SAYS("[seamless] passage: Wall_Flag_1 destroyed here: told\n", "progress", "\"flag\":\"Wall_Flag_1\",\"p\":1");
    SAYS("[seamless] passage: Wall_Flag_1 from player 0 (our journal)\n", "progress", "\"flag\":\"Wall_Flag_1\",\"p\":0");
    SAYS("[seamless] passage: Wall_Flag_1: gone here too, 12 m from us\n", "object", "\"op\":\"destroy\",\"name\":\"Wall_Flag_1\",\"why\":\"passage\"");
    SAYS("[seamless] passage: Wall_Flag_1: its flag could NOT be set here\n", "desync", "\"what\":\"passage flag not set\",\"name\":\"Wall_Flag_1\"");
    SAYS("[seamless] dragon: Enemy_Dragon_Ice placed where the partner's flies, 250 m from us\n", "physfix", "\"name\":\"Enemy_Dragon_Ice\",\"d\":250,\"why\":\"dragon placed\"");
    SAYS("[seamless] dragon: Enemy_Dragon_Fire set where player 1's flies (80 m from its place; path 0000002a, point 1.50; ours was on 0000002b)\n",
         "physfix", "\"name\":\"Enemy_Dragon_Fire\",\"p\":1,\"d\":80,\"why\":\"dragon moved\"");
    SAYS("[seamless] horse: GameRomHorse00L stays 90 m behind while we ride: another one is under us\n", "desync", "\"what\":\"horse left behind\",\"name\":\"GameRomHorse00L\",\"d\":90");
    SAYS("[seamless] slate: IsGet_Obj_StopTimer was missing beside the camera: on\n", "physfix", "\"name\":\"IsGet_Obj_StopTimer\",\"why\":\"slate flag put back\"");
    SAYS("[vk] coop objects moved here\n", "", "");
    SAYS("[coop] nothing known\n", "", "");
    assert(dg_trouble("[coop] bad event 7\n") == DG_WARN && dg_trouble("FATAL x\n") == DG_ERROR && dg_trouble("[vk] FAILED\n") == -1);
    assert(!strstr(clean("[coop] player 2 (Some Name) left\n"), "Some") && strstr(o, "player 2 (") && strstr(o, ") left"));
    assert(!strstr(clean("[coop] from 192.168.1.42:47000 now\n"), "192") && !strstr(o, "168"));
    assert(!strstr(clean("[seamless] id 0123456789abcdef0123456789abcdef ok\n"), "0123"));
    assert(!strstr(clean("[coop] read C:\\Users\\Some One\\a.sav, ok\n"), "One"));
    assert(!strstr(clean("[coop] name \"Some One\" ok\n"), "One") && strstr(o, "ok"));
    // JSON strings: closed, escaped, never cut inside a letter
    char q[16];
    assert(dg_quote(q, sizeof q, "a\"b\\", 4) == 8 && !strcmp(q, "\"a\\\"b\\\\\""));
    for (int cap = 3; cap < 16; cap++) {
        size_t n = dg_quote(q, (size_t)cap, "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", 12);
        assert(n >= 2 && n < (size_t)cap && q[0] == '"' && q[n - 1] == '"' && (n - 2) % 2 == 0);
    }
    puts("ok");
    return 0;
}
