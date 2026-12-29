// BOTW Seamless Coop: the log's ordinary lines are written by a thread of their own (seamless_log.c).
#ifndef SEAMLESS_LOG_H
#define SEAMLESS_LOG_H
#include <stdbool.h>
#include <stddef.h>
void seamless_log_start(void);         // from here on LOG does not wait for the disk (SAVAGEWIND_LOG_THREAD=0: as before)
bool seamless_log_drain(unsigned ms);  // what is queued reaches the file (end of the game, crash report); false: not in time
extern void (*seamless_log_tap)(const char *line, size_t n);  // each line, before it is queued (any thread)
extern size_t (*seamless_log_write)(const char *p, size_t n);  // (tests/test_seamless_log.c)
#endif
