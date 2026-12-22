"""neck_wheels.py PORT RUN_DIR [MAXSECS]: Naboris' neck (assisted, documented). Walks around the hub at (0, 56.5) one way
until the right roller's bulb is upright (x 9.25, y 112.05), then the other way for the left one, as a player pushes it."""
import math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send
port, run = int(sys.argv[1]), sys.argv[2]; end = time.time() + (float(sys.argv[3]) if len(sys.argv) > 3 else 240)
log = open(os.path.join(run, "savagewind.log"), encoding="utf8", errors="replace"); log.seek(0, 2)
CX, CZ, R = 0.0, 56.5, 2.4
sx = 1.0                                       # the stick's right in world x (calibrated below)
def pos():
    d = send(port, "pos"); d = d.get("data", d) if isinstance(d, dict) else __import__("json").loads(d)["data"]
    return d["x"], d["y"], d["z"]
bulbs = {}
def look():
    send(port, "coop actors SwitchElectricity_A_01"); time.sleep(0.12)
    for l in log:
        m = re.search(r"SwitchElectricity_A_01\s+hash (\d+)\s+at\s+([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)", l)
        if m and m[1] in ("2740430346", "3125581643"): bulbs["right" if m[1][0] == "2" else "left"] = tuple(map(float, m.groups()[1:]))
def push(wx, wz, frames):
    n = math.hypot(wx, wz) or 1; send(port, "stick l %.3f %.3f %d" % (sx * wx / n, wz / n, frames))
send(port, "look 0 15"); time.sleep(1)
x0, _, z0 = pos(); send(port, "stick l 1 0 10"); time.sleep(0.6); x1, _, z1 = pos()
if abs(x1 - x0) > 0.1: sx = 1.0 if x1 > x0 else -1.0
print("calibration: right is %+.2f in x (%s)" % (x1 - x0, sx)); look(); print("bulbs", bulbs, flush=True)
def angle(b): return math.degrees(math.atan2(b[2] - 56.5, b[1] - 108.0))   # 0: upright
def push_for(way, secs):                      # walk on without a stop: the wheel starts after about a second of it
    t = time.time()
    while time.time() - t < secs:
        x, y, z = pos(); a = math.atan2(z - CZ, x - CX) + way * math.radians(40)
        push(CX + R * math.cos(a) - x, CZ + R * math.sin(a) - z, 9); time.sleep(0.10)
def settle():
    last = None
    for _ in range(24):
        time.sleep(0.5); look(); now = {k: round(angle(v), 1) for k, v in bulbs.items()}
        if now == last: return now
        last = now
    return last
def drive(side, way):                         # the wheel moves by notches of 45 degrees: short walks near the end
    secs = 1.5
    while time.time() < end:
        a = settle(); print(side, a, "walked %.1f s" % secs, flush=True)
        if side in a and abs(a[side]) < 8: return True
        push_for(way, secs)
        b = settle()
        if side in b and abs(b[side] - a.get(side, 999)) < 5: secs = min(secs + 0.4, 6)
        elif abs(((b[side] - a[side] + 540) % 360) - 180) > 60: secs = max(1.0, secs - 0.3)
    return False
ok = drive("right", 1) and drive("left", -1)
time.sleep(3); print("end", ok, settle(), pos())
