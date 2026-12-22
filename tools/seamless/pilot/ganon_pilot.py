"""ganon_pilot.py PORT LOG SECONDS [parry_delay]
Calamity Ganon pilot (assisted, documented). Phase 1: shoots him from 14 to 30 m. Phase 2 (his barrier is up): holds
the shield toward him and presses A `parry_delay` seconds after the beam's animation starts, then shoots while he is
down. Never writes life, flags or rewards."""
import math, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
port, log, secs = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
parry_delay = float(sys.argv[4]) if len(sys.argv) > 4 else 0.0
os.environ["BLIGHT_BOSS"] = os.environ.get("GANON_ACTOR", "Enemy_Ganon")
os.environ.setdefault("BLIGHT_ARROW", "NormalArrow")
argv, sys.argv = sys.argv, ["blight_bow.py", str(port), log, "0"]
import blight_bow as b
sys.argv = argv
send = b.send
CENTRE = (-254.0, 191.5, -1061.0)          # the sanctum's floor

def quick():
    send(port, "coop enemies"); time.sleep(0.07)
    lines = b.tail(80)
    for i in range(len(lines) - 2, -1, -1):
        m = b.ENE.search(lines[i])
        if m and "not loaded" not in lines[i]:
            q = b.POS.search(lines[i + 1])
            return (int(m[1]), m[3], tuple(map(float, q.groups()))) if q else None
    return None

def aim(p, lift):
    d = b.me()
    dx, dz, dy = p[0] - d["x"], p[2] - d["z"], p[1] + lift - d["y"] - 1.6
    send(port, "look %.1f %.1f" % (math.degrees(math.atan2(dx, dz)), math.degrees(math.atan2(dy, math.hypot(dx, dz)))))
    return math.hypot(dx, dz)

def far_enough(p):
    d = b.me(); dist = math.hypot(p[0] - d["x"], p[2] - d["z"])
    if 12 <= dist <= 32 and d["y"] > 188: return
    # the other side of the room, 14 m from the centre, two players on two sides
    ang = math.atan2(CENTRE[2] - p[2], CENTRE[0] - p[0]) + (0.5 if port % 2 else -0.5)
    if math.hypot(p[0] - CENTRE[0], p[2] - CENTRE[2]) < 3: ang = 1.2 if port % 2 else 2.4
    send(port, "release all"); send(port, "teleport forget")
    send(port, "tp %.1f 192.5 %.1f" % (CENTRE[0] + 14 * math.cos(ang), CENTRE[2] + 14 * math.sin(ang))); time.sleep(0.8)
    print("ASSIST tp (was %.0f m away)" % dist, flush=True)

def shoot(lift):
    q = quick()
    if not q: return None
    aim(q[2], lift); send(port, "hold zr"); time.sleep(0.55)
    q = quick() or q; aim(q[2], lift); time.sleep(0.25)
    q = quick() or q; aim(q[2], lift); time.sleep(0.15)
    send(port, "release zr"); time.sleep(0.4)
    return q

def fast():
    """The boss's current animation, about 0.04 s old."""
    send(port, "coop enemies"); time.sleep(0.02)
    for l in reversed(b.tail(60)):
        m = b.ENE.search(l)
        if m: return int(m[1]), m[3]
    return None, ""

def parry(p):
    """Bow away (Y draws the sword: with the bow in hand ZL does not raise the shield), shield up, A as the beam leaves."""
    send(port, "release zr"); send(port, "press y 3"); time.sleep(0.7)
    aim(p, 3.0); send(port, "hold zl"); t, act, life = time.time(), "", None
    while time.time() - t < 6:
        life, act = fast()
        if "Eye_Start" not in act: break
    if "Eye_End" not in act:
        send(port, "release zl"); return "no beam (%s)" % act
    if parry_delay > 0.02: time.sleep(parry_delay)
    send(port, "press a 3"); seen = []
    for _ in range(14):
        l2, a2 = fast()
        if not seen or seen[-1] != a2: seen.append(a2)
        time.sleep(0.05)
    send(port, "release zl")
    return "life %s -> %s, %s" % (life, l2, " ".join(seen))

t0, last, shots, hits, lift_i, LIFTS = time.time(), None, 0, 0, 0, (3.0, 5.0, 1.5, 7.0)
parried, miss, fired_out, bad = 0, 0, 0, 0
while time.time() - t0 < secs:
    q = quick()
    if not q: time.sleep(0.4); continue
    life, act, p = q
    if act != last:
        print("%.2f %d AS %s at %.0f %.0f %.0f" % (time.time() - t0, life, act, *p), flush=True); last = act
    if life <= 0:
        print("BOSS LIFE 0", flush=True); break
    if "Demo" in act: time.sleep(0.3); continue
    if parry_delay and life <= 4000 and "Eye_Start" in act:
        parried += 1; far_enough(p); r = parry(p)
        print("%.2f PARRY %d: %s" % (time.time() - t0, parried, r), flush=True)
        bad = 0 if "Down" in r or "Damage" in r else bad + 1
        if bad >= 5:                           # the shield broke: the next one, through the game's menu
            print("five parries failed: equipping a shield", flush=True); bad = 0
            import equip_bow; equip_bow.equip(port, os.path.dirname(log), 2, 1)
        continue
    if parry_delay and life <= 4000 and not any(s in act for s in ("Down", "Damage", "Eye")):
        far_enough(p); time.sleep(0.05); continue      # his barrier is up: keep the arrows
    far_enough(p)
    a0 = b.arrows() if shots % 6 == 0 else None
    lift = LIFTS[lift_i % len(LIFTS)]; r0 = shoot(lift); shots += 1; r = quick()
    if r and r[0] < life:
        hits += 1; miss = 0
        print("%.1f HIT lift %.1f %s: %d -> %d" % (time.time() - t0, lift, act, life, r[0]), flush=True)
    else:
        miss += 1
        if miss % 3 == 0: lift_i += 1
    if a0 is not None and b.arrows() == a0:
        fired_out += 1; print("no arrow left the bow: equipping the second one", flush=True)
        import equip_bow; equip_bow.equip(port, os.path.dirname(log), 1, 1)
        if fired_out > 30: print("STOP: cannot draw", flush=True); break
send(port, "release all")
print("end shots %d hits %d life %s" % (shots, hits, (quick() or [None])[0]), flush=True)
