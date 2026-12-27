"""udp_lag.py [listen 47001] [host port 47000] [delay ms 80] [jitter ms 0] [loss % 0]
A slow, lossy line between the local instances (run_multi.ps1 -PeerPort 47001), 127.0.0.1 only. Standard input changes it
while it runs: "80 20 5" (delay jitter loss), "cut" (nothing passes), "stop". A simulated line, not a real internet one."""
import heapq, random, select, socket, sys, threading, time
A = [float(v) for v in sys.argv[1:]] + [47001, 47000, 80, 0, 0][len(sys.argv) - 1:]
HOST = ("127.0.0.1", int(A[1]))
line = {"delay": A[2], "jitter": A[3], "loss": A[4], "stop": False}


def orders():
    for s in sys.stdin:
        w = s.split()
        if w == ["stop"]:
            line["stop"] = True
        elif w == ["cut"]:
            line["loss"] = 100
        elif len(w) == 3:
            line.update(zip(("delay", "jitter", "loss"), map(float, w)))
        print("line", line, flush=True)


def quiet(s):
    s.setblocking(False)
    return s


front = quiet(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
front.bind(("127.0.0.1", int(A[0])))
back, who, wait, n, count = {}, {}, [], 0, [0, 0]
threading.Thread(target=orders, daemon=True).start()
print("line", line, flush=True)
while not line["stop"]:
    now = time.perf_counter()
    while wait and wait[0][0] <= now:
        _, _, s, to, data = heapq.heappop(wait)
        s.sendto(data, to)
    left = min(0.05, max(0.0, wait[0][0] - now)) if wait else 0.05
    for s in select.select([front, *who], [], [], left)[0]:
        for _ in range(256):
            try:
                data, frm = s.recvfrom(65535)
            except ConnectionResetError:  # (Windows: the game at the other end is closed)
                continue
            except OSError:
                break
            if s is front:
                if frm not in back:
                    back[frm] = quiet(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
                    back[frm].bind(("127.0.0.1", 0))
                    who[back[frm]] = frm
                out, to = back[frm], HOST
            else:
                out, to = front, who[s]
            count[0] += 1
            if random.random() * 100 < line["loss"]:
                count[1] += 1
                continue
            n += 1
            at = time.perf_counter() + (line["delay"] + random.uniform(-1, 1) * line["jitter"]) / 1000
            heapq.heappush(wait, (at, n, out, to, data))
print("packets", count[0], "lost", count[1], flush=True)
