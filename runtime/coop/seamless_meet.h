// BOTW Seamless Coop: two kinds of small things one player lived that count for everyone. Plain C, no game:
// tests/test_seamless_meet.c.
//
// MEETSHARE. Some people of the main story open with other words when they were never met: their conversation asks other
// questions then. That the quest went on was shared, that they were met was not. Real game of 2027-01-01: the guest had met
// Purah alone, the host had only got that step; at the next conversation, lived together, the host's Purah introduced herself
// (questions talk70, talk71...), the guest's did not (talk31). The host's answers waited for the guest's, which never came.
// (Read in the game's event flows: none of these flags gives or withholds an object.)
//
// PICSHARE. The Hyrule Compendium: an entry one player has is in everyone's. Nobody's photo travels: where no picture was
// taken the game shows its own, as for an entry bought in Hateno (its size stays -1 in the save, seen in a real one).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "seamless_picnames.h"

typedef struct { const char *flag, *flow; } SmMeet;  // (flow: the conversation of the main story that asks for it)
static const SmMeet sm_meets[] = {
    {"AncientLabo_AncientDoctor001_First", "CarryingBlueFireEXMini"},
    {"AncientLabo_AncientAssistant001_First", "CarryingBlueFireEXMini"},
    {"AncientLabo_AncientDoctor001_NoCheckIt", "CarryingBlueFireEXMini"},
    {"Artist_FirstFirstTalk", "NPC_artist_009"},
    {"Artist_FirstTalk", "NPC_artist_009"},
    {"Artist_FirstFirstTalk", "FairyFountain"},
    {"Artist_FirstTalk", "FairyFountain"},
    {"Fire_Relic_Ready_NPC006_First", "Fire_Relic"},
    {"Musician_Relief_First", "BalladOfHero"},
    {"Npc_Musician_First", "BalladOfHero"},
    {"NPC_Goron030_First", "Npc_Goron030"},
    {"Npc_oasis025_first", "Npc_oasis025"},
    {"Rito_NPC004_First", "Wind_Relic"},
    {"Rito_NPC010_First_Parashawl", "Wind_Relic"},
    {"Wind_Relic_NPC010_Parashowl_First", "Wind_Relic"},
};
#define SM_MEETS ((int)(sizeof sm_meets / sizeof *sm_meets))
static inline bool sm_meet(const char *f) {
    for (int i = 0; i < SM_MEETS; i++) if (!strcmp(f, sm_meets[i].flag)) return true;
    return false;
}
// What was met already, as far as this conversation is concerned: part of the situation it was last lived in. (Purah only
// introduces herself once her assistant was spoken to: the same step of the story, another conversation.)
static inline uint32_t sm_mark(uint32_t mark, const char *flow, int (*flag)(const char *name, void *ctx), void *ctx) {
    for (int i = 0; i < SM_MEETS; i++)
        if (!strncmp(flow, sm_meets[i].flow, strlen(sm_meets[i].flow)))
            mark = (mark ^ (uint32_t)(flag(sm_meets[i].flag, ctx) + 2 + 4 * i)) * 16777619u;
    return mark;
}

#define SPB_FLAG "IsRegisteredPictureBook_"
#define SPB_NEW "IsNewPictureBook_"
// An entry's place in the list, or -1. (The names are sorted.)
static inline int spb_find(const char *flag) {
    size_t n = sizeof SPB_FLAG - 1;
    if (strncmp(flag, SPB_FLAG, n)) return -1;
    for (int lo = 0, hi = SPB_COUNT - 1; lo <= hi;) {
        int mid = (lo + hi) / 2, c = strcmp(flag + n, spb_names[mid]);
        if (!c) return mid;
        if (c < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return -1;
}
static inline void spb_flag(int i, const char *kind, char *out, size_t cap) { snprintf(out, cap, "%s%s", kind, spb_names[i]); }
