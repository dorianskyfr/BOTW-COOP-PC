"""near_bow.py PORT LOG SECONDS NAME X Y Z RADIUS: shoots the enemies called NAME that stand within RADIUS of X Y Z,
nearest first, with the bow and arrow equipped, until none is left. Pad only: never writes life, flags or rewards."""
import json, math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctl import send
port, log, secs, name = int(sys.argv[1]), sys.argv[2], float(sys.argv[3]), sys.argv[4]
c, rad = tuple(map(float, sys.argv[5:8])), float(sys.argv[8])
ENE = re.compile(r"\[coop\] enemy " + name + r"\s+hash\s+(\d+)\s+life (-?\d+)/")
POS = re.compile(r"actor \w+ at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)")
def around():
    size = os.path.getsize(log)
    send(port, "coop enemies"); time.sleep(0.4)
    with open(log, encoding="utf-8", errors="ignore") as f: f.seek(size); ls = f.read().splitlines()
    out = {}
    for i, l in enumerate(ls[:-1]):
        m, p = ENE.search(l), POS.search(ls[i + 1])
        if m and p and int(m[2]) > 0 and "not loaded" not in l:
            q = tuple(map(float, p.groups()))
            if math.dist(q, c) < rad: out[m[1]] = (int(m[2]), q)
    return out
t0 = time.time(); none = 0
while time.time() - t0 < secs:
    e = around(); d = json.loads(send(port, "pos"))["data"]
    if not e:
        none += 1
        if none > 3: print("none left at %.0fs" % (time.time() - t0)); break
        time.sleep(.5); continue
    none = 0
    k, (life, q) = min(e.items(), key=lambda v: math.dist(v[1][1], (d["x"], d["y"], d["z"])))
    dx, dz = q[0] - d["x"], q[2] - d["z"]; h = math.hypot(dx, dz)
    aim = "look %.1f %.1f" % (math.degrees(math.atan2(dx, dz)), math.degrees(math.atan2(q[1] + 1.1 + h * h * .0006 - d["y"] - 1.6, h)))
    send(port, aim); time.sleep(.3); send(port, "hold zr"); time.sleep(.6); send(port, aim); time.sleep(.5)
    send(port, "release zr"); time.sleep(1.2)
    print("%.0fs %s at %.1f m life %d -> %s" % (time.time() - t0, k, h, life, around().get(k, ("gone",))[0]), flush=True)
send(port, "release all")
