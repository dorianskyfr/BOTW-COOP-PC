// BOTW Seamless Coop: the diagnostic journal (runtime/coop_diag.c). One JSON line per event, in <game data>/diag/, always kept on
// this PC; the launcher sends it only when the player said yes. The format: telemetry/CONTRACT.md.
// Never in it: nicknames, addresses, codes, folders of the PC. SAVAGEWIND_COOP_DIAG=0: off. SAVAGEWIND_DIAG_LEVEL=debug: all of it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { DG_DEBUG, DG_INFO, DG_WARN, DG_ERROR };
void coop_diag_start(void);                      // the game starts (after seamless_log_start)
void coop_diag_player(const char *pseudonym);    // 16 hex digits: the head line waits for it (15 s at most)
const char *coop_diag_who(const char *uid);       // the pseudonym of a durable player id: a hash, 16 hex digits
void coop_diag_session(uint64_t id, int me);     // the multiplayer session, the same number in every player's game (0: none)
void coop_diag_hide(const char *name);           // a nickname: never written, whatever line holds it
void coop_diag_tap(const char *line, size_t n);  // a line of the text log: turned into an event when it says something
bool coop_diag_flush(unsigned ms);               // what waits reaches the file (crash, end); false: not in time
void coop_diag_end(const char *reason);          // the last line of a normal end
void coop_diag_crash(const char *what);          // the game crashes: said, written, no end line
void coop_diag_detail(unsigned seconds);         // the debug lines too for that long
void coop_diag_path(char *to, size_t cap);       // "direct", "relay", "lan", "mixed" ("" : the launcher did not say)
bool coop_diag_on(void);
// members: JSON members after the common ones ("" for none), with their values made by coop_diag_q.
void coop_diag_ev(int level, const char *kind, const char *members, ...) __attribute__((format(printf, 3, 4)));
const char *coop_diag_q(const char *s);          // s as a JSON string, cut to 120 bytes (8 buffers in turn per thread)
void coop_diag_perf(int *cpu, int *mem, int *gpu);  // the newest figures of the log's [perf] lines (-1: none)
void coop_bug_report(const char *text);  // the player's own report (coop/seamless_diag.inc); text: NULL or their words
#ifdef __cplusplus
}
#endif
