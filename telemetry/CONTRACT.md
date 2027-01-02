# Diagnostic journal and reports: the contract

Three parts, one format: the game writes the journal, the launcher sends it (only with the player's consent), the server
stores and shows it. Every part must accept unknown keys and unknown kinds, and skip a damaged line.

## 1. The journal (written by the game)

Folder: `<game data>/diag/` (the launcher knows it: `GameInstall.PlayDir` + `diag`). One file per start of the game:
`run-<UTC yyyymmdd-hhmmss>-<run>.jsonl`, UTF-8, LF, one JSON object per line, written out at least every 2 s. The game keeps
the newest 20 files, 200 MB at most. A file is still being written while the game runs.

First line:

    {"k":"head","v":1,"ts":1798560000123,"run":"<32 hex>","player":"<16 hex>","mod":"1.0.0-rc.3","proto":247,"os":"windows","level":"normal"}

- `run`: random, one per start of the game. `player`: a pseudonym, never the nickname nor the durable id itself (a hash of it).
- Then events. Every line has `ts` (UTC, ms), `up` (ms since the game started, monotonic), `n` (1, 2, 3...: a hole means lost
  lines), `k` (kind), `lv` (`debug`, `info`, `warn`, `error`). `s` (16 hex) is the multiplayer session: the same in every
  player's journal of that session, absent outside one. `p` is the player number (0 the host) the event is about, `me` ours.

Kinds (more keys may come):

| `k` | Keys |
|---|---|
| `session.join` / `session.leave` | `me`, `host` (bool), `players`, `mode` (`classic`, `survival`, `free`), `sharedbag`, `expert`; leave: `reason`, `dur` (s) |
| `player.join` / `player.leave` | `p`, `player` (their pseudonym, when known), `reason` |
| `reconnect` | `p`, `gap` (ms) |
| `net` | every 10 s, per player: `p`, `rtt`, `jit` (ms), `loss` (%; absent between two guests: the host passes on only part of what they send), `tx`, `rx` (packets), `path` (`direct`, `relay`, `lan`) |
| `zone` | our own side: `area` (8 hex), `name`, `world` (bool: in the world, not loading nor dead): at each change |
| `view` | a partner's figure on our screen: `p`, `shown` (bool), `why` (`no news`, `silent`, `loading or menu there`, `another area`, `no place`, `a scene runs here`, `not made yet`; empty when shown), `was` (the reason before), `d` (m), `here`, `there` (both areas), `for` (ms); at each change, and every 30 s while missing |
| `perf` | every 10 s: `fps`, `ms_max`, `cpu` (%), `mem` (MB), `gpu` (%), `coop_ms` and `coop_ms_max` (sampled co-op update duration, ms) |
| `authority` | `obj`, `name`, `from`, `to` (player numbers), `why` |
| `object` | `op` (`create`, `destroy`), `obj`, `name`, `why` |
| `item` | `op` (`add`, `remove`), `item`, `count`, `src` (`loot`, `chest`, `share`, `drop`, `gift`, `restore`), `tx` |
| `reward` | `op` (`give`, `wait`, `have`, `lost`, `twice`), `src`, `item`, `count`, `tx` |
| `death` / `respawn` | `p`, `cause`, `ms` |
| `rune` | `op`, `rune` (`magnesis`, `stasis`, `cryonis`, `bomb`), `obj` |
| `physfix` | `obj`, `name`, `d` (m), `why` (a correction or a rollback) |
| `save` | `op` (`written`, `requested`, `indicator`, `stalled`, `idle`), optional `kind`, `slot`, `result`, `display`, `state` and `worker` |
| `marker` | `op` (`removed`), `p`, `id`, `reason` |
| `desync` | `what`, `obj`, `name`, `d`, `detail` |
| `bug` | the player's own report: `id` (8 hex), `region`, `x`, `y`, `z`, `near` (array of `{name,obj,d}`), `text` (optional) |
| `path` | how this PC reaches the others: `path` (`direct`, `relay`, `lan`), `why` (why not directly) |
| `scene` | `flow`, `entry`: a scene of the game started |
| `fire` | `op` (`lit`, `out`), `obj`, `name`, `p` |
| `progress` | `flag`, `p`: a step of the group (`debug` level) |
| `log` | a warning or an error of the text log: `msg` |
| `lost` | `count`: events dropped because there were too many |
| `end` | `reason` (`quit`, `reboot`): the last line of a normal end. No `end` line and the game closed: a crash |

Never in it: IP addresses, room codes, passwords, tokens, nicknames, paths of the PC, chat, saves.

## 2. Sending (launcher to server)

Only when the player said yes. Base address from the settings (`https://...`), no trailing slash.

    POST {base}/v1/reports/{run}/{part}
    Content-Type: application/gzip
    X-Report-Sha256: <hex sha-256 of the gzip body>
    X-Report-Player: <16 hex, as in the head line>
    X-Report-Final: 1 when the game has closed (0: an intermediate send)
    X-Report-Reason: quit | leave | launcher | lost | crash | interval
    X-Report-Key: <optional key, when the server asks for one>

- `{part}`: `events` (the .jsonl) or `log` (the cleaned text log). The body is always the whole file up to a line end, so a later
  send of the same part replaces an earlier shorter one.
- Answers: `201` stored, `200` already there (same hash, or a longer version is stored): nothing to send again, `400` not a
  valid report (do not try again), `401` key needed or wrong, `413` too large (do not try again), `429` too many (with
  `Retry-After`), `5xx` or no answer: again later (1, 5, 15, 60 min, then every 6 h; given up after 14 days).
- Size: 16 MB compressed, 256 MB once unpacked.
- `DELETE {base}/v1/reports/{run}` with `X-Report-Delete: <64 hex>`: removes it. The value was sent as `X-Report-Delete-Hash`
  (hex sha-256 of it) with the first part; the launcher keeps it, so that a player can take back what they sent.
- `GET {base}/v1/health` : `200 {"ok":true,"retention_days":30}`.

## 3. The server

Groups runs by `s`, keeps 30 days by default, shows nothing without signing in.
