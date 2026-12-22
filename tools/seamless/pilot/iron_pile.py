"""iron_pile.py PORT RUN_DIR/pN SECONDS: Thunderblight's second phase the way the game means it, with the pad only
(Magnesis must be the selected rune). Once the metal pillars have fallen, takes one and holds it against the boss until its
own lightning strikes the pillar. Nothing is moved, hurt or flagged by a command."""
import math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import thunderblight as tb
from thunderblight import me, quick, send, port, secs, LOG, OPEN
from PIL import Image
import numpy as np
PILE = re.compile(r"actor SiteBossSwordIronPile\s+hash\s+\d+\s+at\s+(\S+)\s+(\S+)\s+(\S+)\s+\S+ m\s+\((\w+)\)")
def piles():
    size = os.path.getsize(LOG); send(port, "coop actors IronPile"); time.sleep(.06)
    with open(LOG, encoding="utf-8", errors="ignore") as f: f.seek(size); t = f.read()
    return {m[4]: tuple(map(float, m.groups()[:3])) for m in PILE.finditer(t)}
def picture():
    f = os.path.join(tb.run, "build", "pile.png"); old = os.path.getmtime(f) if os.path.exists(f) else 0
    send(port, "shot build/pile.png")
    for _ in range(20):
        time.sleep(.05)
        try:
            if os.path.getmtime(f) != old: return np.asarray(Image.open(f).convert("RGB").resize((1280, 720))).astype(int)
        except Exception: pass
def aimed():
    """(True, 0, 0) with a pillar under the crosshair (yellow), else (False, dx, dy) to the nearest pink one, or Nones."""
    a = picture()
    if a is None: return False, None, None
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    if ((r > 170) & (g > 150) & (b < 110))[330:391, 610:671].mean() > .06: return True, 0, 0
    m = ((r > 170) & (g < 110) & (b > 100) & (b - g > 60)).astype(float)
    k = 15; c = np.pad(m, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    full = c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k] > .8 * k * k
    full[:120, :] = False; full[560:] = False
    ys, xs = np.nonzero(full)
    if not len(ys): return False, None, None
    n = np.argmin(np.hypot(xs - 640, ys - 360))
    return False, xs[n] + k / 2 - 640, ys[n] + k / 2 - 360
def wrap(a): return (a + 180) % 360 - 180
def polar(p, m): return math.degrees(math.atan2(p[0] - m["x"], p[2] - m["z"])), math.degrees(math.atan2(p[1] - m["y"] - 1.6, math.hypot(p[0] - m["x"], p[2] - m["z"]))), math.hypot(p[0] - m["x"], p[2] - m["z"])
def stick(x, y, n): send(port, "stick r %.2f %.2f %d" % (x, y, n))
def turn(dx, dy):
    """Pixels to degrees (focal 772 for 1280 wide), degrees to frames: 1.14 a frame with the stick right over, .345 at .55."""
    w = [math.degrees(math.atan(v / 772)) for v in (dx, dy)]; n = max(1, min(40, round(max(map(abs, w)) / 1.14)))
    if max(map(abs, w)) < 5: n = max(2, round(max(map(abs, w)) / .3))
    f = [math.copysign(min(1, math.sqrt(abs(v) / n / 1.14)), v) if abs(v) > .4 else 0 for v in w]
    stick(f[0], f[1], n); time.sleep(n / 60 + .1)
t0 = time.time()
def say(*a): print("%.1f" % (time.time() - t0), *a, flush=True)
while time.time() - t0 < secs:
    q = quick()
    if not q: time.sleep(.1); continue
    if q[1] in ("Wait", "Chemical_Attack_End") or q[1].startswith("Run"):
        h = tb.hearts()
        if h is not None and h < tb.low: say("hearts", h, "eats"); tb.eat(min(4, (15 - h) // 3)); continue
    if q[1] != "Chemical_Attack": time.sleep(.05); continue
    started = time.time(); m = me(); send(port, "look %.1f 0" % (polar(q[2], m)[0])); time.sleep(1.6); send(port, "press l 4"); time.sleep(.5)
    ok = False
    while time.time() - started < 11:
        ok, dx, dy = aimed()
        if ok: break
        say("aim", dx, dy)
        if dx is None: stick(1, 0, 40); time.sleep(.8); continue   # (45 degrees further)
        turn(dx, -dy)
    if not ok: say("no pillar aimed"); send(port, "press b 4"); time.sleep(.5); continue
    p = piles(); send(port, "press a 4"); time.sleep(.5); stick(0, .8, 15); time.sleep(.6); c = piles()
    moved = {k: math.dist(v, p[k]) for k, v in c.items() if k in p and math.dist(v, p[k]) > .4}
    say("taken", moved)
    if not moved: send(port, "press b 4"); time.sleep(.5); continue
    k = min(moved, key=lambda k: polar(c[k], me())[2]); end = time.time() + 25; last = None; told = 0
    while time.time() < end:
        c, q, m = piles().get(k), quick(), me()
        if not c: say("pillar gone"); break
        if not q: continue
        if q[1] != last or time.time() - told > 1:
            say("  boss", q[0], q[1], tuple(round(v) for v in q[2]), "pillar", tuple(round(v, 1) for v in c), "off", round(math.dist(c, q[2]), 1)); last = q[1]; told = time.time()
        if q[1].startswith(OPEN): say("STUNNED", q); break
        (a, b, e), (a2, b2, e2) = polar(c, m), polar((q[2][0], q[2][1] + 1, q[2][2]), m)
        eye = (m["x"], m["y"] + 1.6, m["z"]); da, db, de = wrap(a2 - a), b2 - b, math.dist(q[2], eye) - math.dist(c, eye)
        stick(-max(-1, min(1, da / 25)) if abs(da) > 2 else 0, max(-1, min(1, db / 15)) if abs(db) > 2 else 0, 8)
        if abs(de) > .7: send(port, "press %s 8" % ("up" if de > 0 else "down"))
        time.sleep(.05)
    send(port, "press b 4"); time.sleep(.5)
    if q and q[1].startswith(OPEN): break
say("life", (quick() or [None])[0])
