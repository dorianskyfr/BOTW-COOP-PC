// The rendezvous logic, without any socket: one datagram in, the datagrams to send out. See docs/RENDEZVOUS.md.
//
// It knows short-lived sessions (a public code -> the host's address) and the pairs it introduced. It never sees a save,
// a password or the secret half of a session code; what it relays is already encrypted between the two launchers.
use std::collections::HashMap;
use std::hash::{BuildHasher, Hasher, RandomState};
use std::net::{IpAddr, Ipv4Addr, SocketAddrV4};

pub const MAGIC: &[u8; 4] = b"SWRV";
pub const VERSION: u8 = 1;
pub const HELLO: u8 = 1;
pub const COOKIE: u8 = 2;
pub const CREATE: u8 = 3;
pub const CREATED: u8 = 4;
pub const JOIN: u8 = 5;
pub const PEER: u8 = 6;
pub const ERROR: u8 = 7;
pub const RELAY: u8 = 8;
pub const CLOSE: u8 = 9;

pub const ERR_UNKNOWN: u8 = 1;
pub const ERR_BUSY: u8 = 2;
pub const ERR_LIMITED: u8 = 3;

pub const LOOKUP: usize = 6;
const ALPHABET: &[u8; 32] = b"ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
const MAX_CANDIDATES: usize = 4;
const HEADER: usize = 6;
pub const MAX_DATAGRAM: usize = 1500;
const COOKIE_MS: u64 = 120_000;

pub struct Config {
    pub relay: bool,
    pub max_sessions: usize,
    pub max_peers: usize,       // guests introduced per session
    pub pair_bytes: u64,        // relay, bytes per second and per pair
    pub total_bytes: u64,       // relay, bytes per second for everybody
    pub session_ms: u64,        // a session nobody refreshes is forgotten after this
}

impl Default for Config {
    fn default() -> Self {
        Config { relay: true, max_sessions: 200, max_peers: 16, pair_bytes: 400_000, total_bytes: 4_000_000, session_ms: 60_000 }
    }
}

struct Session { token: [u8; 16], host: SocketAddrV4, local: Vec<SocketAddrV4>, seen: u64 }
struct Pair { lookup: [u8; LOOKUP], guest: SocketAddrV4, seen: u64, budget: Bucket }

/// A token bucket: `rate` per second, one second of burst.
struct Bucket { left: f64, at: u64 }
impl Bucket {
    fn new(rate: f64, now: u64) -> Self { Bucket { left: rate, at: now } }
    fn take(&mut self, rate: f64, n: f64, now: u64) -> bool {
        self.left = (self.left + now.saturating_sub(self.at) as f64 * rate / 1000.0).min(rate);
        self.at = now;
        if self.left < n { return false; }
        self.left -= n;
        true
    }
}

struct Source { ask: Bucket, misses: u32, seen: u64, blocked: u64 }

#[derive(Default, Clone)]
pub struct Stats { pub created: u64, pub introduced: u64, pub relayed_packets: u64, pub relayed_bytes: u64, pub refused: u64 }

pub type Out = Vec<(SocketAddrV4, Vec<u8>)>;

pub struct Server {
    pub config: Config,
    pub stats: Stats,
    sessions: HashMap<[u8; LOOKUP], Session>,
    pairs: HashMap<[u8; 8], Pair>,
    sources: HashMap<Ipv4Addr, Source>,
    total: Bucket,
    secret: RandomState,        // (SipHash with keys from the system: cookies nobody else can make)
    draw: u64,
}

fn packet(kind: u8) -> Vec<u8> {
    let mut v = MAGIC.to_vec();
    v.extend([VERSION, kind]);
    v
}

fn put(v: &mut Vec<u8>, a: &SocketAddrV4) {
    v.extend(a.ip().octets());
    v.extend(a.port().to_be_bytes());
}

fn addresses(b: &[u8]) -> Option<Vec<SocketAddrV4>> {
    let n = *b.first()? as usize;
    if n > MAX_CANDIDATES || b.len() < 1 + n * 6 { return None; }
    Some(b[1..1 + n * 6].chunks(6).map(|c| SocketAddrV4::new(Ipv4Addr::new(c[0], c[1], c[2], c[3]), u16::from_be_bytes([c[4], c[5]])))
        // Only home and VPN addresses: otherwise a session could make its players' launchers knock at a stranger's door.
        .filter(|a| a.port() >= 1024 && (a.ip().is_private() || shared(a.ip()))).collect())
}

/// 100.64.0.0/10: Tailscale's addresses, and carrier NAT.
fn shared(ip: &Ipv4Addr) -> bool { ip.octets()[0] == 100 && ip.octets()[1] & 0xc0 == 64 }

impl Server {
    pub fn new(config: Config) -> Self {
        let total = Bucket::new(config.total_bytes as f64, 0);
        Server { config, stats: Stats::default(), sessions: HashMap::new(), pairs: HashMap::new(), sources: HashMap::new(), total, secret: RandomState::new(), draw: 0 }
    }

    pub fn sessions(&self) -> usize { self.sessions.len() }
    pub fn pairs(&self) -> usize { self.pairs.len() }

    fn cookie(&self, a: &SocketAddrV4, epoch: u64) -> [u8; 8] {
        let mut h = self.secret.build_hasher();
        h.write_u64(epoch);
        h.write(&a.ip().octets());
        h.write_u16(a.port());
        h.finish().to_be_bytes()
    }

    fn cookie_ok(&self, a: &SocketAddrV4, c: &[u8], now: u64) -> bool {
        let e = now / COOKIE_MS;
        c == self.cookie(a, e) || (e > 0 && c == self.cookie(a, e - 1))
    }

    fn new_lookup(&mut self) -> [u8; LOOKUP] {
        loop {
            self.draw += 1;
            let mut h = RandomState::new().build_hasher();
            h.write_u64(self.draw);
            let r = h.finish() ^ self.secret.hash_one(self.draw);
            let mut l = [0u8; LOOKUP];
            for (i, c) in l.iter_mut().enumerate() { *c = ALPHABET[(r >> (i * 5)) as usize & 31]; }
            if !self.sessions.contains_key(&l) { return l; }
        }
    }

    /// One datagram received at `now` (milliseconds of a clock that never goes back).
    pub fn handle(&mut self, from: SocketAddrV4, b: &[u8], now: u64) -> Out {
        if b.len() < HEADER || &b[..4] != MAGIC || b[4] != VERSION { return vec![]; }
        let body = &b[HEADER..];
        if b[5] == RELAY { return self.relay(from, b, now); }
        if self.sources.len() > 50_000 { self.sources.retain(|_, s| now - s.seen < 10_000); }
        let s = self.sources.entry(*from.ip()).or_insert_with(|| Source { ask: Bucket::new(40.0, now), misses: 0, seen: now, blocked: 0 });
        s.seen = now;
        if !s.ask.take(40.0, 1.0, now) { self.stats.refused += 1; return vec![]; }
        match b[5] {
            // Never an answer larger than the question: no use for a reflection attack.
            HELLO if b.len() >= 64 => {
                let mut v = packet(COOKIE);
                v.extend(self.cookie(&from, now / COOKIE_MS));
                put(&mut v, &from);
                vec![(from, v)]
            }
            CREATE => self.create(from, body, now),
            JOIN if b.len() >= 96 => self.join(from, body, now),
            CLOSE if body.len() >= LOOKUP + 16 => {
                let l: [u8; LOOKUP] = body[..LOOKUP].try_into().unwrap();
                if self.sessions.get(&l).is_some_and(|s| s.token == body[LOOKUP..LOOKUP + 16]) {
                    self.sessions.remove(&l);
                    self.pairs.retain(|_, p| p.lookup != l);
                }
                vec![]
            }
            _ => vec![],
        }
    }

    fn stale_cookie(&self, from: SocketAddrV4, now: u64) -> Out {
        let mut v = packet(COOKIE);
        v.extend(self.cookie(&from, now / COOKIE_MS));
        put(&mut v, &from);
        vec![(from, v)]
    }

    /// cookie 8, wished code 6 (zeros: any), token 16, candidates. Sent again every few seconds, it keeps the session.
    fn create(&mut self, from: SocketAddrV4, b: &[u8], now: u64) -> Out {
        if b.len() < 8 + LOOKUP + 16 + 1 { return vec![]; }
        if !self.cookie_ok(&from, &b[..8], now) { return self.stale_cookie(from, now); }
        let wish: [u8; LOOKUP] = b[8..8 + LOOKUP].try_into().unwrap();
        let token: [u8; 16] = b[8 + LOOKUP..8 + LOOKUP + 16].try_into().unwrap();
        let Some(local) = addresses(&b[8 + LOOKUP + 16..]) else { return vec![] };
        let valid = wish.iter().all(|c| ALPHABET.contains(c));
        let mine = valid && self.sessions.get(&wish).is_some_and(|s| s.token == token);
        let lookup = if mine { wish } else {
            if self.sessions.len() >= self.config.max_sessions || self.sessions.values().filter(|s| s.host.ip() == from.ip()).count() >= 8 {
                self.stats.refused += 1;
                return vec![(from, error(&[0; 8], ERR_BUSY))];
            }
            self.stats.created += 1;
            // After a restart of this server the host asks for the code its friends already have.
            if valid && !self.sessions.contains_key(&wish) { wish } else { self.new_lookup() }
        };
        self.sessions.insert(lookup, Session { token, host: from, local, seen: now });
        let mut v = packet(CREATED);
        v.extend(lookup);
        v.push(self.config.relay as u8);
        put(&mut v, &from);
        vec![(from, v)]
    }

    /// cookie 8, code 6, connection 8, candidates. Both sides get each other's addresses.
    fn join(&mut self, from: SocketAddrV4, b: &[u8], now: u64) -> Out {
        if !self.cookie_ok(&from, &b[..8], now) { return self.stale_cookie(from, now); }
        let lookup: [u8; LOOKUP] = b[8..8 + LOOKUP].try_into().unwrap();
        let conn: [u8; 8] = b[8 + LOOKUP..16 + LOOKUP].try_into().unwrap();
        let Some(local) = addresses(&b[16 + LOOKUP..]) else { return vec![] };
        let source = self.sources.get_mut(from.ip()).unwrap();
        if now < source.blocked { self.stats.refused += 1; return vec![(from, error(&conn, ERR_LIMITED))]; }
        let Some(s) = self.sessions.get(&lookup) else {
            source.misses += 1;                  // guessing codes gets slower and slower
            if source.misses >= 10 { source.misses = 0; source.blocked = now + 60_000; }
            return vec![(from, error(&conn, ERR_UNKNOWN))];
        };
        source.misses = 0;
        if self.pairs.get(&conn).is_some_and(|p| p.lookup != lookup) { return vec![]; }
        let known = self.pairs.contains_key(&conn);
        if !known && self.pairs.values().filter(|p| p.lookup == lookup).count() >= self.config.max_peers {
            return vec![(from, error(&conn, ERR_BUSY))];
        }
        if !known { self.stats.introduced += 1; }
        let rate = self.config.pair_bytes as f64;
        let p = self.pairs.entry(conn).or_insert_with(|| Pair { lookup, guest: from, seen: now, budget: Bucket::new(rate, now) });
        p.guest = from;
        p.seen = now;
        let introduce = |public: &SocketAddrV4, local: &[SocketAddrV4]| {
            let mut v = packet(PEER);
            v.extend(conn);
            v.push(self.config.relay as u8);
            v.push(1 + local.len() as u8);
            put(&mut v, public);
            for a in local { put(&mut v, a); }
            v
        };
        vec![(from, introduce(&s.host, &s.local)), (s.host, introduce(&from, &local))]
    }

    /// connection 8, then bytes we can't read. Only between the two addresses of a pair introduced here.
    fn relay(&mut self, from: SocketAddrV4, b: &[u8], now: u64) -> Out {
        if !self.config.relay || b.len() < HEADER + 8 || b.len() > MAX_DATAGRAM { return vec![]; }
        let conn: [u8; 8] = b[HEADER..HEADER + 8].try_into().unwrap();
        let Some(p) = self.pairs.get_mut(&conn) else { return vec![] };
        let Some(s) = self.sessions.get(&p.lookup) else { return vec![] };
        let to = if from == p.guest { s.host } else if from == s.host { p.guest } else { return vec![] };
        let n = b.len() as f64;
        if !p.budget.take(self.config.pair_bytes as f64, n, now) || !self.total.take(self.config.total_bytes as f64, n, now) {
            self.stats.refused += 1;
            return vec![];
        }
        p.seen = now;
        self.stats.relayed_packets += 1;
        self.stats.relayed_bytes += b.len() as u64;
        vec![(to, b.to_vec())]
    }

    pub fn clean(&mut self, now: u64) {
        let ttl = self.config.session_ms;
        self.sessions.retain(|_, s| now - s.seen < ttl);
        let sessions = &self.sessions;
        self.pairs.retain(|_, p| now - p.seen < ttl && sessions.contains_key(&p.lookup));
        self.sources.retain(|_, s| now - s.seen < 120_000 || now < s.blocked);
    }
}

fn error(conn: &[u8; 8], code: u8) -> Vec<u8> {
    let mut v = packet(ERROR);
    v.extend(conn);
    v.push(code);
    v
}

pub fn v4(a: std::net::SocketAddr) -> Option<SocketAddrV4> {
    match a.ip() {
        IpAddr::V4(ip) => Some(SocketAddrV4::new(ip, a.port())),
        IpAddr::V6(ip) => ip.to_ipv4_mapped().map(|ip| SocketAddrV4::new(ip, a.port())),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn at(n: u8, port: u16) -> SocketAddrV4 { SocketAddrV4::new(Ipv4Addr::new(203, 0, 113, n), port) }
    fn hello(s: &mut Server, a: SocketAddrV4, now: u64) -> [u8; 8] {
        let mut b = packet(HELLO);
        b.resize(64, 0);
        s.handle(a, &b, now)[0].1[6..14].try_into().unwrap()
    }
    fn create(s: &mut Server, a: SocketAddrV4, wish: &[u8; 6], token: u8, now: u64) -> Out {
        let c = hello(s, a, now);
        let mut b = packet(CREATE);
        b.extend(c); b.extend(wish); b.extend([token; 16]); b.push(1);
        put(&mut b, &SocketAddrV4::new(Ipv4Addr::new(192, 168, 1, 5), 47000));
        s.handle(a, &b, now)
    }
    fn join(s: &mut Server, a: SocketAddrV4, code: &[u8], conn: u8, now: u64) -> Out {
        let c = hello(s, a, now);
        let mut b = packet(JOIN);
        b.extend(c); b.extend(code); b.extend([conn; 8]); b.push(0);
        b.resize(96, 0);
        s.handle(a, &b, now)
    }
    fn relay(conn: u8, n: usize) -> Vec<u8> { let mut b = packet(RELAY); b.extend([conn; 8]); b.resize(14 + n, 7); b }

    #[test]
    fn introduces_both_sides() {
        let mut s = Server::new(Config::default());
        let (h, g) = (at(1, 5000), at(2, 6000));
        let code = create(&mut s, h, &[0; 6], 1, 0)[0].1[6..12].to_vec();
        assert!(code.iter().all(|c| ALPHABET.contains(c)));
        let out = join(&mut s, g, &code, 9, 10);
        assert_eq!(out.len(), 2);
        assert_eq!((out[0].0, out[1].0), (g, h));
        assert_eq!(out[0].1[15], 2);                              // the host's public address, then the one at home
        assert_eq!(&out[0].1[16..20], &h.ip().octets());
        assert_eq!(&out[0].1[22..26], &[192, 168, 1, 5]);
        assert_eq!(&out[1].1[16..20], &g.ip().octets());
    }

    #[test]
    fn relays_only_inside_a_pair() {
        let mut s = Server::new(Config::default());
        let (h, g, x) = (at(1, 5000), at(2, 6000), at(3, 7000));
        let code = create(&mut s, h, &[0; 6], 1, 0)[0].1[6..12].to_vec();
        assert!(s.handle(g, &relay(9, 100), 5).is_empty());        // not introduced yet
        join(&mut s, g, &code, 9, 10);
        assert_eq!(s.handle(g, &relay(9, 100), 20)[0].0, h);
        assert_eq!(s.handle(h, &relay(9, 100), 20)[0].0, g);
        assert!(s.handle(x, &relay(9, 100), 20).is_empty());       // a stranger who knows the number
        s.config.relay = false;
        assert!(s.handle(g, &relay(9, 100), 30).is_empty());
    }

    #[test]
    fn relay_has_a_speed_limit() {
        let mut s = Server::new(Config { pair_bytes: 10_000, ..Config::default() });
        let (h, g) = (at(1, 5000), at(2, 6000));
        let code = create(&mut s, h, &[0; 6], 1, 0)[0].1[6..12].to_vec();
        join(&mut s, g, &code, 9, 0);
        let passed = (0..100).filter(|_| !s.handle(g, &relay(9, 986), 0).is_empty()).count();
        assert_eq!(passed, 10);
        assert_eq!(s.handle(g, &relay(9, 986), 1000).len(), 1);
    }

    #[test]
    fn a_session_needs_its_owner() {
        let mut s = Server::new(Config::default());
        let h = at(1, 5000);
        let code: [u8; 6] = create(&mut s, h, &[0; 6], 1, 0)[0].1[6..12].try_into().unwrap();
        let other: [u8; 6] = create(&mut s, at(3, 5000), &code, 2, 5)[0].1[6..12].try_into().unwrap();
        assert_ne!(code, other);                                   // somebody else's code is not given away
        let moved = create(&mut s, at(4, 5555), &code, 1, 10);     // the host's address changed
        assert_eq!(&moved[0].1[6..12], &code);
        assert_eq!(&join(&mut s, at(2, 6000), &code, 9, 20)[0].1[16..20], &[203, 0, 113, 4]);
        let mut close = packet(CLOSE);
        close.extend(code); close.extend([2u8; 16]);
        s.handle(at(3, 5000), &close, 30);
        assert_eq!(s.sessions(), 2);
        close.truncate(12); close.extend([1u8; 16]);
        s.handle(h, &close, 30);
        assert_eq!((s.sessions(), s.pairs()), (1, 0));
    }

    #[test]
    fn the_code_survives_a_restart() {
        let mut s = Server::new(Config::default());
        let code: [u8; 6] = create(&mut s, at(1, 5000), &[0; 6], 1, 0)[0].1[6..12].try_into().unwrap();
        let mut again = Server::new(Config::default());
        assert_eq!(&create(&mut again, at(1, 5000), &code, 1, 0)[0].1[6..12], &code);
    }

    #[test]
    fn forged_addresses_get_nothing() {
        let mut s = Server::new(Config::default());
        let mut b = packet(CREATE);
        b.extend([1u8; 8]); b.extend([0u8; 6]); b.extend([1u8; 16]); b.push(0);
        let out = s.handle(at(1, 5000), &b, 0);
        assert_eq!(out[0].1[5], COOKIE);
        assert!(out[0].1.len() <= b.len());
        assert_eq!(s.sessions(), 0);
        let short = packet(HELLO);
        assert!(s.handle(at(1, 5000), &short, 0).is_empty());
    }

    #[test]
    fn guessing_codes_is_slowed_down() {
        let mut s = Server::new(Config::default());
        let code = create(&mut s, at(1, 5000), &[0; 6], 1, 0)[0].1[6..12].to_vec();
        let g = at(2, 6000);
        for i in 0..10 { assert_eq!(join(&mut s, g, b"AAAAAA", 1, i * 1000)[0].1[14], ERR_UNKNOWN); }
        assert_eq!(join(&mut s, g, &code, 1, 11_000)[0].1[14], ERR_LIMITED);
        create(&mut s, at(1, 5000), code[..].try_into().unwrap(), 1, 40_000);
        assert_eq!(join(&mut s, g, &code, 1, 70_000)[0].1[5], PEER);
    }

    #[test]
    fn limits_and_expiry() {
        let mut s = Server::new(Config { max_sessions: 2, ..Config::default() });
        for i in 0..2 { create(&mut s, at(i, 5000), &[0; 6], i, 0); }
        assert_eq!(create(&mut s, at(9, 5000), &[0; 6], 9, 0)[0].1[5], ERROR);
        s.clean(59_000);
        assert_eq!(s.sessions(), 2);
        s.clean(60_000);
        assert_eq!(s.sessions(), 0);
        let mut flood = Server::new(Config::default());
        let mut b = packet(HELLO);
        b.resize(64, 0);
        assert_eq!((0..200).filter(|_| !flood.handle(at(1, 1), &b, 0).is_empty()).count(), 40);
    }

    #[test]
    fn public_candidates_are_ignored_and_junk_is_harmless() {
        assert!(addresses(&[1, 8, 8, 8, 8, 200, 0]).unwrap().is_empty());
        assert_eq!(addresses(&[1, 100, 101, 2, 3, 200, 0]).unwrap().len(), 1);
        assert!(addresses(&[5]).is_none() && addresses(&[]).is_none() && addresses(&[2, 1, 1]).is_none());
        let mut s = Server::new(Config::default());
        let mut x = 1u32;
        for n in 0..5000usize {
            let mut b: Vec<u8> = (0..n % 200).map(|_| { x ^= x << 13; x ^= x >> 17; x ^= x << 5; x as u8 }).collect();
            if b.len() > 6 { b[..4].copy_from_slice(MAGIC); b[4] = VERSION; b[5] %= 11; }
            s.handle(at((n % 250) as u8, 9), &b, n as u64 * 100);
        }
        assert_eq!(s.sessions(), 0);
    }
}
