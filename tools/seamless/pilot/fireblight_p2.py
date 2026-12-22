"""fireblight_p2.py PORT LOG SECONDS x y z [bomb|bow|both] [delay]
Phase-2 Fireblight pilot (assisted, documented): the game's own way to break the fire shield. While the boss breathes
in (Attack_Tornado, BigFireBallWait), a "bomb" player takes out a remote bomb (rune already selected), throws it at the boss and sets it
off `delay` seconds later. When the boss is stunned, every player shoots it. Never writes life, flags or rewards."""
import math, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
port, log, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
post = sys.argv[4:7]
role = sys.argv[7] if len(sys.argv) > 7 else "bomb"
delay = float(sys.argv[8]) if len(sys.argv) > 8 else 2.0
os.environ.setdefault("BLIGHT_BOSS", "Enemy_SiteBoss_Lsword")
os.environ.setdefault("BLIGHT_ARROW", "IceArrow")
argv, sys.argv = sys.argv, ["blight_bow.py", str(port), log, "0", "4"] + post
import blight_bow as b
sys.argv = argv
send = b.send
STUN = ("Stagger", "SmallDamage", "BigDamage", "Down", "Faint", "Piyo", "Damage")

def aim(p, lift):
    d = b.me()
    dx, dz, dy = p[0] - d["x"], p[2] - d["z"], p[1] + lift - d["y"] - 1.6
    send(port, "look %.1f %.1f" % (math.degrees(math.atan2(dx, dz)), math.degrees(math.atan2(dy, math.hypot(dx, dz)))))

LIFTS = (1.5, 3.0, 4.5)

def quick():
    """The boss as the game last printed it, asked again at once: about 0.1 s old instead of 0.35."""
    send(port, "coop enemies"); time.sleep(0.08)
    lines = b.tail(80)
    for i in range(len(lines) - 2, -1, -1):
        m = b.ENE.search(lines[i])
        if m and "not loaded" not in lines[i]:
            q = b.POS.search(lines[i + 1])
            return (int(m[1]), m[3], tuple(map(float, q.groups()))) if q else None
    return None

def shoot(lift):
    """Draws, aims twice (the camera needs about 0.3 s to turn), lets go when the boss is nearly still."""
    global pics
    q = quick()
    if not q: return None
    aim(q[2], lift); send(port, "hold zr"); time.sleep(0.6)
    for _ in range(6):
        q1 = quick()
        if not q1: break
        aim(q1[2], lift); time.sleep(0.3)
        q2 = quick()
        if not q2: break
        q = q2
        if math.dist(q1[2], q2[2]) < 0.6 or "Warp" in q2[1]: break
    pics += 1
    if pics <= 12: send(port, "shot build/aim%d.png" % pics)
    send(port, "release zr"); time.sleep(0.5)
    return q

pics = 0

def near(p):
    """17 m from the boss, on the centre's side, when it is out of range (assist, printed)."""
    d = b.me(); dist = math.hypot(p[0] - d["x"], p[2] - d["z"])
    if 10 < dist < 26: return
    h = max(1.0, math.hypot(p[0], p[2])); send(port, "teleport forget")
    send(port, "tp %.1f 23 %.1f" % (p[0] * (1 - 17 / h) + side, p[2] * (1 - 17 / h) - side)); time.sleep(0.8)
    print("ASSIST tp from %.0f m" % dist, flush=True)

t0, last, n, bombed, shots, stunned = time.time(), None, 0, False, 0, 0.0
side = 2 if port % 2 else -2   # two players do not stand on the same spot
while time.time() - t0 < secs:
    life, mx, act, p = b.boss()
    if life is None or p is None:
        time.sleep(0.5); continue
    if (act, life) != last:
        print("%.1f life %d AS %s at %.0f %.0f %.0f" % (time.time() - t0, life, act, *p), flush=True); last = (act, life)
    if life <= 0:
        print("BOSS LIFE 0", flush=True); break
    if "Tornado" in act or act == "BigFireBallWait":
        if role != "bow" and not bombed:
            bombed = True; n += 1
            h = math.hypot(p[0], p[2]); k = max(0.0, 1 - 28 / max(h, 28.0))   # both bombs that worked came from 28 m
            send(port, "teleport forget"); send(port, "tp %.1f 23.5 %.1f" % (p[0] * k + side, p[2] * k - side)); time.sleep(0.9)
            print("ASSIST tp to throw", flush=True)
            aim(p, 6); time.sleep(0.2)
            send(port, "press l 4"); time.sleep(0.9)
            send(port, "shot build/bomb%d-a.png" % n)
            aim(p, 10); send(port, "press r 4"); time.sleep(delay / 2)
            send(port, "shot build/bomb%d-b.png" % n); time.sleep(delay / 2)
            send(port, "press l 4"); time.sleep(0.4)
            send(port, "shot build/bomb%d-c.png" % n)
            print("%.1f bomb %d set off after %.1f s" % (time.time() - t0, n, delay), flush=True)
        else:
            time.sleep(0.2)
        continue
    bombed = False
    if "Down" in act: stunned = time.time()
    if any(s in act for s in STUN) and "Demo" not in act:
        if p[1] < 28: near(p)
        q = shoot(LIFTS[shots % 3]); shots += 1
        print("%.1f shot %d while %s, life %s" % (time.time() - t0, shots, act, (quick() or [None])[0]), flush=True)
    elif "Warp_Disappear" in act:
        b.on_plat(); time.sleep(0.3)
    elif "Demo" not in act and role != "bomb" and p[1] < 30 and time.time() - stunned < 110:   # no shield for a while after a stun
        near(p); q = shoot(LIFTS[shots % len(LIFTS)]); shots += 1; r = quick()
        if q and r: print("%.1f shot %d %s lift %s at %.0f m %s: %d -> %d" % (time.time() - t0, shots, act,
            LIFTS[(shots - 1) % len(LIFTS)], math.hypot(q[2][0] - float(post[0]), q[2][2] - float(post[2])), "HIT" if r[0] < life else "", life, r[0]), flush=True)
print("end life", b.boss()[0], "shots", shots, flush=True)