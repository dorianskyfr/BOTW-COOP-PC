// BOTW Seamless Coop rendezvous server: introduces two launchers to each other and, when no direct path exists, relays
// their encrypted packets. One thread, no file written, no dependency. Settings: environment variables (docs/RENDEZVOUS.md).
mod server;
use server::{v4, Config, Server, MAX_DATAGRAM};
use std::io::{Read, Write};
use std::net::{TcpListener, UdpSocket};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

fn setting<T: std::str::FromStr>(name: &str, default: T) -> T {
    match std::env::var(name) {
        Ok(v) if !v.trim().is_empty() => v.trim().parse().unwrap_or_else(|_| {
            eprintln!("{name}: unreadable value");
            std::process::exit(2)
        }),
        _ => default,
    }
}

/// Asks the health page of the running server (Docker HEALTHCHECK): exit code 0 when it answers.
fn check(address: &str) -> i32 {
    let mut answer = String::new();
    let ok = std::net::TcpStream::connect(address).and_then(|mut s| {
        s.set_read_timeout(Some(Duration::from_secs(3)))?;
        s.write_all(b"GET / HTTP/1.0\r\n\r\n")?;
        s.read_to_string(&mut answer)
    });
    if ok.is_ok() && answer.contains("\"ok\":true") { 0 } else { 1 }
}

fn main() {
    let health: String = setting("RENDEZVOUS_HEALTH", "127.0.0.1:47801".to_string());
    if std::env::args().any(|a| a == "--check") { std::process::exit(check(&health)); }
    let d = Config::default();
    let config = Config {
        relay: setting("RENDEZVOUS_RELAY", 1u8) != 0,
        max_sessions: setting("RENDEZVOUS_MAX_SESSIONS", d.max_sessions),
        max_peers: setting("RENDEZVOUS_MAX_PEERS", d.max_peers),
        pair_bytes: setting::<u64>("RENDEZVOUS_PAIR_KBPS", d.pair_bytes / 1000) * 1000,
        total_bytes: setting::<u64>("RENDEZVOUS_TOTAL_KBPS", d.total_bytes / 1000) * 1000,
        session_ms: d.session_ms,
    };
    let bind: String = setting("RENDEZVOUS_BIND", "0.0.0.0:47800".to_string());
    let socket = UdpSocket::bind(&bind).unwrap_or_else(|e| { eprintln!("{bind}: {e}"); std::process::exit(1) });
    socket.set_read_timeout(Some(Duration::from_secs(1))).unwrap();
    println!("rendezvous {} on {bind}, relay {}", env!("CARGO_PKG_VERSION"), if config.relay { "on" } else { "off" });

    let start = Instant::now();
    let page = Arc::new(Mutex::new(String::from("{\"ok\":true}")));
    if health != "off" {
        let listener = TcpListener::bind(&health).unwrap_or_else(|e| { eprintln!("{health}: {e}"); std::process::exit(1) });
        let page = page.clone();
        std::thread::spawn(move || for s in listener.incoming().flatten() {
            let mut s = s;
            let _ = s.set_read_timeout(Some(Duration::from_secs(2)));
            let _ = s.set_write_timeout(Some(Duration::from_secs(2)));
            let _ = s.read(&mut [0u8; 1024]);
            let body = page.lock().unwrap().clone();
            let _ = write!(s, "HTTP/1.0 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{body}", body.len());
        });
    }

    let mut server = Server::new(config);
    let mut buf = [0u8; MAX_DATAGRAM + 1];
    let (mut cleaned, mut logged) = (0u64, 0u64);
    loop {
        let got = socket.recv_from(&mut buf);
        let now = start.elapsed().as_millis() as u64;
        // (An error here is a guest's closed port reported by the system, or the one-second wait: nothing to do.)
        if let Ok((n, from)) = got {
            if let Some(from) = v4(from) {
                for (to, b) in server.handle(from, &buf[..n], now) { let _ = socket.send_to(&b, to); }
            }
        }
        if now - cleaned < 1000 { continue; }
        cleaned = now;
        server.clean(now);
        let s = server.stats.clone();
        *page.lock().unwrap() = format!(
            "{{\"ok\":true,\"version\":\"{}\",\"uptime_s\":{},\"relay\":{},\"sessions\":{},\"pairs\":{},\"created\":{},\"introduced\":{},\"relayed_packets\":{},\"relayed_bytes\":{},\"refused\":{}}}",
            env!("CARGO_PKG_VERSION"), now / 1000, server.config.relay, server.sessions(), server.pairs(), s.created, s.introduced, s.relayed_packets, s.relayed_bytes, s.refused);
        // One line an hour, numbers only: no address is ever logged.
        if now - logged >= 3_600_000 {
            logged = now;
            println!("sessions {} pairs {} introduced {} relayed {} MB refused {}", server.sessions(), server.pairs(), s.introduced, s.relayed_bytes / 1_000_000, s.refused);
        }
    }
}
