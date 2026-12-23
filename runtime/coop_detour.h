#pragma once
#include <stddef.h>
#include <stdint.h>

// (BOTW Seamless Coop, TALKSYNC) hle_override is only seen by indirect calls. A game function that the game calls
// directly is intercepted at its first bytes instead, in this process's memory, once, before the game runs.
// Returns what calls the original function, or NULL and changes nothing when its beginning is not made of the few
// instructions that can be moved.
void *coop_detour(void *function, void *hook);
// The whole instructions that cover at least `need` bytes at `code` (0: one of them can not be moved).
size_t coop_detour_span(const uint8_t *code, size_t need);
