// Seamless PIECES: a shrine quest's puzzle whose pieces are placed by several players (table and rule: coop_pieces.h).
//
// Its end was shared, its pieces were not: one brother's orb placed by each of three players was one of three in every
// game, and no shrine for anybody. The pieces go like a quest's step (world.inc: named, at any distance, in the
// journal); the game's own check at the next piece then finds them all, and its own scene plays. Two last pieces placed
// at the same moment are the one case no game checks again: pieces_frame.
// SAVAGEWIND_COOP_PIECES=0: off.
static void pieces_frame(Cpu *c, uint64_t now) {
    static uint64_t look_ns, since[PIECE_SETS];
    if (now < look_ns) return;
    look_ns = now + 1000000000ull;
    bool on = coop_net_on() && seamless_prog_on() && piece_flag("giant_ball1") && sj_restore_checked();
    bool quiet = on && local_in_world() && !reload_guard() && !local_paused() && !event_running();
    for (int s = 0; s < PIECE_SETS; s++) {
        if (!piece_overdue(&piece_sets[s], gdt_get_bool, quiet, now, &since[s])) continue;
        since[s] = 0;
        bool ok = gdt_set_bool(c, piece_sets[s].done, true);
        LOG("[seamless] pieces: all of %s placed, by several players, and no game closed it: set%s\n", piece_sets[s].done,
            ok ? "" : " (NOT)");
    }
}
