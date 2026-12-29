#pragma once
#include <stdbool.h>
#include <stdint.h>

// Giving items for good (BOTW Seamless Coop, gap G6, runtime/coop/seamless_trade_give.inc). Experimental, off unless
// SAVAGEWIND_COOP_SEAMLESS_TRADE=1. The menu (render thread) reads a copy of the list and hands a request over; the pouch,
// the ledger and the network stay on the game thread.
#ifdef __cplusplus
extern "C" {
#endif

#define COOP_TRADE_ROWS 200

typedef struct {
    char item[40];         // actor name
    int32_t type, count;   // pouch family; how many we have (1 for a weapon)
    int32_t value;         // durability x 100 (weapons)
    uint32_t mod, modval;  // bonus
} CoopTradeItem;

bool coop_trade_enabled(void);                      // the option is on and a session runs
int coop_trade_list(CoopTradeItem *out, int max);   // what we can give now
bool coop_trade_can_give(int pid);                  // player pid can be given something now
bool coop_trade_request(int pid, const CoopTradeItem *it, int count);
int coop_trade_waiting(void);                       // gifts gone from our pouch that nobody has yet
void coop_trade_cancel_all(void);                   // ask for those back
bool coop_trade_blocked(void);                      // the loaded save has no receipt: nothing can be given or received
bool coop_trade_accept(void);                       // take that save as it is (false: nothing was blocked)
const char *coop_trade_status(void);                // the last result, or why nothing can be given ("" when all is well)

#ifdef __cplusplus
}
#endif
