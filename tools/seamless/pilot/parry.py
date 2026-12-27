"""parry.py PORT RUN_DIR/pN SECONDS HEAL_BELOW [NEAR,DELAY ...]: Thunderblight, perfect guards. Its dash always ends the
same way: a last hop to about 1.5 m, the blow 0.12 to 0.19 s later. Reads the two positions in the game's memory (read
only, every few ms: the log is too slow), presses A (shield bash) DELAY s after it came within NEAR m, then strikes while
it is stunned. Tries the NEAR,DELAY pairs in turn and keeps to one that worked. Pad only: never writes life or flags."""
import math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import thunderblight as tb
from thunderblight import me, quick, send, port, secs, LOG
import mem
from mem import rd
mem.attach(port)
def boss():
    s = os.path.getsize(LOG); send(port, "coop actors SiteBoss"); time.sleep(.4)
    with open(LOG, encoding="utf8", errors="ignore") as f:
        f.seek(s); m = re.search(r"actor Enemy_SiteBoss_Sword(?:_Castle)?\s.*\((\w+)\)", f.read())
    return int(m.group(1), 16) if m else None
A, I = boss(), int(me()["player_info"], 16)
def dist():
    m, p = rd(A + 0x398, "<12f"), rd(I + 0x88, "<3f")
    return math.dist((m[3], m[7], m[11]), p) if m and p else 99
pairs = [tuple(map(float, a.split(","))) for a in sys.argv[5:]] or [(2.0, .04), (2.0, 0), (2.0, .07), (2.9, .14)]
STUN = ("Down", "Stagger", "Faint", "Piyo", "Shock", "BigDamage", "Damage", "SmallDamage", "Miss")
COMBO, LEAD, last, step = bool(os.environ.get("BLIGHT_COMBO")), [float(v) for v in os.environ.get("BLIGHT_COMBO", ".12").split(",")], 0, 0
t0 = time.time(); turn = 0; life0 = None; ate = 0
def say(*a): print("%.1f" % (time.time() - t0), *a, flush=True)
if not A: sys.exit("boss not loaded")
send(port, "hold zl")
while time.time() - t0 < secs:
    q = quick()
    if not q: time.sleep(.05); continue
    life, act, p = q
    if life0 is not None and life < life0: say("LIFE %d -> %d (%s)" % (life0, life, act))
    life0 = life
    if life <= 0: say("BOSS LIFE 0"); break
    if act.startswith(STUN):
        for _ in range(10):
            m = me(); d = math.hypot(p[0] - m["x"], p[2] - m["z"])
            tb.aim(p, .5); send(port, "stick l 0 1 %d" % max(3, min(14, int((d - 1.1) * 8)))); send(port, "press y 3"); time.sleep(.16)
            n = quick()
            if not n or not n[1].startswith(STUN): break
            p = n[2]; say("  strikes, %s, life %d" % (n[1], n[0]))
        continue
    if act.startswith(("Wait", "Throw")):
        if act.startswith("Wait") and time.time() - ate > 6:
            h = tb.hearts(); ate = time.time()
            if h and h < tb.low: tb.eat(min(4, (15 - h) // 3)); send(port, "hold zl"); continue
        tb.aim(p, 1)
    if not act.startswith(("Wait", "Run")) or os.environ.get("BLIGHT_STRIKE"): continue   # (BLIGHT_STRIKE: the friend guards, this one strikes)
    end = time.time() + .45   # (from here to the blow, only the memory is read)
    while time.time() < end and dist() > 5: time.sleep(.003)
    if dist() > 5: continue
    near, delay = pairs[turn % len(pairs)]; end = time.time() + .7
    if COMBO:   # (phase 2 in the castle, measured on 2026-12-26: three dashes in a row, each blow at a fixed time after it came within 5 m)
        came = time.time(); time.sleep(.2); gap = came - last; last = came
        step = 0 if dist() < 2.7 or gap > 7 else step + 1
        if step > 2: continue
        near, delay = step, LEAD[step % len(LEAD)]
        while time.time() < came + (.72, .52, .95)[step] - delay: time.sleep(.002)
    else:
        while time.time() < end and dist() > near: time.sleep(.002)
        if dist() > near: continue
        if delay: time.sleep(delay)
    send(port, "press a 3"); time.sleep(.3); seen = []
    for _ in range(5):
        n = quick()
        if n and (not seen or n[1] != seen[-1]): seen.append(n[1])
        if n and n[1].startswith(STUN): break
    good = any(s.startswith(STUN) for s in seen)
    say("parry near %.1f delay %.2f -> %s%s" % (near, delay, " ".join(seen), "  STUNNED" if good else ""))
    if not good: turn += 1
send(port, "release all"); say("end life %s" % life0)
