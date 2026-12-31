// A shared ping's stamp after the map's own Edit / Delete dialog: what became of it. Plain C: tests/test_seamless_marks.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { bool live; int no; float x, y, z; bool own; } PingStampSeen;  // one stamp of the map's pool; own: the object we placed
typedef enum {
    PING_STAMP_GONE,     // no stamp stands there any more: it was deleted
    PING_STAMP_SAME,     // it still stands (perhaps as another object: the game rebuilt its list)
    PING_STAMP_CHANGED,  // its picture was changed: the spot is still marked, nobody asked for the ping to go
} PingStampFate;
// "Replace" keeps the object and its spot, but gives it the ground's height in place of our tag: own tells it then.
// seen: the whole pool; at: where the changed or rebuilt one is (untouched when it is gone).
static inline PingStampFate ping_stamp_fate(const PingStampSeen *seen, int n, int no, float x, float tag_y, float z, int *at) {
    int changed = -1;
    for (int i = 0; i < n; i++) {
        if (!seen[i].live || (seen[i].y != tag_y && !seen[i].own) || seen[i].x != x || seen[i].z != z) continue;
        if (seen[i].no == no && seen[i].y == tag_y) { *at = i; return PING_STAMP_SAME; }
        changed = i;
    }
    if (changed < 0) return PING_STAMP_GONE;
    *at = changed;
    return PING_STAMP_CHANGED;
}
