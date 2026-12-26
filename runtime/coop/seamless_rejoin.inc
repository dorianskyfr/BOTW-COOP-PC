// Part of runtime/coop_net.c (network thread, `lock` held unless said). BOTW Seamless Coop: a guest whose place the host gave away
// comes back without closing the game.
//
// The host frees the place of a guest silent for 30 s when somebody else needs it, or one so far behind that what waits
// for it cannot be kept (evq_full_player). Its session is over for good: delayed packets must not bring it back. But the
// guest did not know: it went on with that session and was ignored until its game was closed (tests/test_seamless_rejoin.c).
// Now the host answers such a guest: this session is over, and I had your events up to this one. The guest then takes a
// new session and keeps its events the host had not taken: nothing twice, nothing lost. The host and the other players
// see a new session and send their journal again.
// The answer is a challenge packet with pad[0] = 1; a game that does not know it ignores it, as it ignores any pad.
#define REJOIN_OVER 1
static struct { uint64_t session; uint32_t in_last; } over[16];  // (host) the last places given away
static int over_next;

// (network thread, lock not held) That guest's game knows the answer below: only such a one loses its place for what waits.
static bool same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b);
static void rejoin_hello_rx(const struct sockaddr_in *from) {
    pthread_mutex_lock(&lock);
    for (int g = 1; host_mode && g < COOP_MAX_PLAYERS; g++)
        if (conn[g].used && same_addr(from, &conn[g].addr)) conn[g].rejoins = true;
    pthread_mutex_unlock(&lock);
}
static void rejoin_note(int g) {  // before the link of guest g is reset
    over[over_next].session = conn[g].session, over[over_next].in_last = wl[g].in_last;
    over_next = (over_next + 1) % 16;
}
// host: a packet of a session that is over. Smaller than what it answers, and at most ten a second in all.
static void rejoin_tell(const struct sockaddr_in *from, uint64_t session, uint64_t now) {
    static uint64_t next_ns;
    if (now < next_ns) return;
    for (int i = 0; i < 16; i++) {
        if (!session || over[i].session != session) continue;
        next_ns = now + 100000000ull;
        CoopChallenge c = {.magic = COOP_CHALLENGE_MAGIC, .version = COOP_VERSION, .pad = {REJOIN_OVER},
                           .session = session, .cookie = over[i].in_last};
        coop_sendto(sock, &c, sizeof c, from);
        return;
    }
}
static bool random_bytes(void *out, size_t n);
// Drawn at random (it was the time since the PC started and the process number: easy to guess for somebody who sends
// packets in another player's name).
static uint64_t session_new(void) {
    static uint64_t last;
#ifdef _WIN32
    uint64_t s = plat_now_ns() ^ ((uint64_t)GetCurrentProcessId() << 32);
#else
    uint64_t s = plat_now_ns() ^ ((uint64_t)getpid() << 32);
#endif
    uint64_t r;
    if (random_bytes(&r, sizeof r)) s ^= r;
    if (!s || s == last) s++;
    return last = s;
}
// guest: the host said so (its address and our session checked).
static void rejoin_take(uint64_t had) {
    WorldLink *w = &wl[0];
    uint32_t oldest = w->out_count ? w->out[0].id : w->out_next_id;
    if (had >= w->out_next_id || had + 1 < oldest) return;  // (not something this host could say)
    evq_drop(&w->out_mem, &w->out, &w->out_count, (int)(had + 1 - oldest));
    EvStore mem = w->out_mem;
    CoopEvent *out = w->out;
    int n = w->out_count;
    memset(&w->out_mem, 0, sizeof w->out_mem), w->out = NULL, w->out_count = 0;
    link_reset(0);
    w->out_mem = mem, w->out = out, w->out_count = n;
    for (int i = 0; i < n; i++) w->out[i].id = (uint32_t)i + 1, w->out_mem.sent[w->out_mem.head + i] = (EvSent){0};
    w->out_next_id = (uint32_t)n + 1;
    local_session = session_new();
    guest_challenge = 0;
    LOG("[coop] the host had given our place away: we join again (%d events of ours still to send)\n", n);
}
