#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { COOP_PENDING_WEAPON, COOP_PENDING_BOW, COOP_PENDING_SHIELD, COOP_PENDING_TYPES };
typedef struct {
    char actor[40];
    int count, durability;
    uint32_t bonus, bonus_value;
} CoopPendingGear;

// Copies the oldest item in each equipment category and the number waiting in that category.
void coop_pending_gear(CoopPendingGear out[COOP_PENDING_TYPES]);

#ifdef __cplusplus
}
#endif
