// A shared ping's stamp after the map's Edit / Delete dialog, and a partner's horse on the network.
#include "../runtime/coop_ping_stamp.h"
#include "../runtime/coop_horse_mark.h"
#include <stdio.h>
static int bad;
#define CHECK(x) do { if (!(x)) printf("FAIL %d: %s\n", __LINE__, #x), bad = 1; } while (0)
int main(void) {
    PingStampSeen s[4] = {{true, 27, 10, 100, 20}, {true, 35, 10, -7790.5f, 20}, {true, 35, 10, -7791.5f, 20}, {false, 35, 50, -7790.5f, 60}};
    int at = -1;
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_SAME && at == 1);
    // only its picture changed: the ping stays, for everyone
    s[1].no = 30, at = -1;
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_CHANGED && at == 1);
    // deleted: neither the player's own stamp of the same spot nor another player's ping stands for it
    s[1].live = false, at = -1;
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_GONE && at == -1);
    // the game rebuilt its list: the same stamp, another object
    s[3] = (PingStampSeen){true, 35, 10, -7790.5f, 20};
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_SAME && at == 3);
    // "Replace" on the map (seen in game): our own object, another picture, the ground's height in place of our tag
    s[3] = (PingStampSeen){true, 29, 10, 120.68f, 20, .own = true}, at = -1;
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_CHANGED && at == 3);
    // the object went to a stamp elsewhere: not ours any more
    s[3].x = 40, at = -1;
    CHECK(ping_stamp_fate(s, 4, 35, 10, -7790.5f, 20, &at) == PING_STAMP_GONE && at == -1);

    CoopHorseTag t = {.out = 1, .pos = {1, 2, 3}, .name = "\xc3\x89pona"};
    CHECK(coop_horse_tag_ok(&t));
    t.name[0] = 0; CHECK(!coop_horse_tag_ok(&t));
    t = (CoopHorseTag){0}; CHECK(coop_horse_tag_ok(&t));          // (none out)
    t = (CoopHorseTag){.out = 1, .name = "a\nb"}; CHECK(!coop_horse_tag_ok(&t));
    t = (CoopHorseTag){.out = 1, .name = "a\xc3"}; CHECK(!coop_horse_tag_ok(&t));   // (cut in a letter)
    memset(t.name, 'x', sizeof t.name); CHECK(!coop_horse_tag_ok(&t));             // (no end)
    t = (CoopHorseTag){.out = 1, .name = "a", .pos = {0.0f / 1.0f, 1e9f, 0}}; CHECK(!coop_horse_tag_ok(&t));
    puts(bad ? "ping stamp: FAILED" : "ping stamp: ok");
    return bad;
}
