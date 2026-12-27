// Shrine quests whose puzzle is several pieces, each with its own saved flag (BOTW Seamless Coop, world.inc,
// seamless_pieces.inc). Rules only: no game access, tested by tests/test_seamless_pieces.c.
//
// The orbs of the three giants, the four jewels, the seven heroines' orbs, the
// glider's three rocks, the Rito children, the Zora monuments. Read in the game's maps and event flows, 2026-12-27.
#ifndef COOP_PIECES_H
#define COOP_PIECES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct { const char *done; const char *piece[10]; } PieceSet;  // done: what the game sets once all are; NULL: asked by a character
static const PieceSet piece_sets[] = {
    {"giant_dungeon", {"giant_ball1", "giant_ball2", "giant_ball3"}},
    {"FourJewel_Dungeon", {"FourJewel_SetA", "FourJewel_SetB", "FourJewel_SetC", "FourJewel_SetD"}},
    {"KnightDoll_Dungeon", {"KnightDoll_SetA", "KnightDoll_SetB", "KnightDoll_SetC", "KnightDoll_SetD",
                            "KnightDoll_SetE", "KnightDoll_SetF", "KnightDoll_SetG"}},
    {"Relief_Landing_Act", {"Para_Rock_1", "Para_Rock_2", "Para_Rock_3"}},
    {"Rito_BrosRock_Rito_BrosRock_Step1", {"Rito_BrosRock_S1", "Rito_BrosRock_S2", "Rito_BrosRock_S3", "Rito_BrosRock_S4"}},
    {NULL, {"ZoraRelief_Check_01", "ZoraRelief_Check_02", "ZoraRelief_Check_03", "ZoraRelief_Check_04",
            "ZoraRelief_Check_05", "ZoraRelief_Check_06", "ZoraRelief_Check_07", "ZoraRelief_Check_08",
            "ZoraRelief_Check_09", "ZoraRelief_Check_10"}},
};
#define PIECE_SETS ((int)(sizeof piece_sets / sizeof *piece_sets))
#define PIECE_MAX 10
#define PIECE_WAIT_NS 60000000000ull  // (longer than any of the closing scenes)

static inline bool piece_name(const char *f) {
    for (int s = 0; s < PIECE_SETS; s++)
        for (int i = 0; i < PIECE_MAX && piece_sets[s].piece[i]; i++)
            if (!strcmp(f, piece_sets[s].piece[i])) return true;
    return false;
}

// The game looks whether all the pieces are there when one is placed in it, and only then. Two players who place the
// last two at the same moment each see one missing: nobody's game ever closes the puzzle. So: all here, the end not
// here, for PIECE_WAIT_NS of quiet play (no scene): it is set. get: 1 on, 0 off, <0 not readable. *since: 0 at first.
static inline bool piece_overdue(const PieceSet *s, int (*get)(const char *), bool quiet, uint64_t now, uint64_t *since) {
    bool due = s->done && get(s->done) == 0;
    for (int i = 0; due && i < PIECE_MAX && s->piece[i]; i++) due = get(s->piece[i]) == 1;
    if (!due || !quiet) return *since = 0, false;
    if (!*since) *since = now;
    return now - *since >= PIECE_WAIT_NS;
}
#endif
