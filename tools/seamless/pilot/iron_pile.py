"""iron_pile.py PORT RUN_DIR/pN SECONDS: Thunderblight's second phase the way the game means it, with the pad only
(Magnesis must be the selected rune). Once the metal pillars have fallen, takes one and holds it against the boss until its
own lightning strikes the pillar. Nothing is moved, hurt or flagged by a command."""
import math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import thunderblight as tb, mem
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
    """(True, 0, 0) with a pillar under the crosshair (yellow), else (False, dx, dy) to the nearest pink one, or Nones; None with the rune off."""
    a = picture()
    if a is None: return False, None, None
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    if ((r > 60) & (r > 1.6 * g) & (r > 1.6 * b))[200:560].mean() < .15: return None   # (the world is not red: the rune is off)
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
t0 = time.time(); idle = {}; q = None
mem.attach(port); ME = int(me()["player_info"], 16)
size = os.path.getsize(LOG); send(port, "coop actors SiteBoss"); time.sleep(.4)
with open(LOG, encoding="utf-8", errors="ignore") as f:
    f.seek(size); BOSS = int(re.search(r"actor Enemy_SiteBoss_Sword(?:_Castle)?\s.*\((\w+)\)", f.read())[1], 16)
def say(*a): print("%.1f" % (time.time() - t0), *a, flush=True)
while time.time() - t0 < secs:
    q = quick()
    if not q: time.sleep(.1); continue
    if q[1] in ("Wait", "Chemical_Attack_End") or q[1].startswith("Run"):
        h = tb.hearts()
        if h is not None and h < tb.low: say("hearts", h, "eats"); tb.eat(min(4, (15 - h) // 3)); continue
    if q[1] != "Chemical_Attack": idle = piles(); time.sleep(.05); continue
    # (the pillars fall in the first 1.7 s, the nearest first, then the lightning takes them in the same order: run from the
    #  first ones towards the far end of the drum, the last to land in reach is ours)
    m = me(); send(port, "look %.1f 5" % (math.degrees(math.atan2(tb.CX - m["x"], tb.CZ - m["z"])) if tb.CASTLE else 0 if m["z"] < -14 else 180)); send(port, "stick l 0 1 100"); send(port, "hold b")
    started = time.time(); ok = False; prev = {k: mem.pos(int(k, 16)) for k in idle}; pick = None; landed = []
    while time.time() - started < 1.95:
        time.sleep(.04)
        for k in idle:
            v = mem.pos(int(k, 16))
            if v and k not in landed and math.dist(v, idle[k]) > 1 and math.dist(v, prev[k]) < .02: landed.append(k)
            prev[k] = v or prev[k]
    send(port, 'release all'); m = me()
    for k in landed:
        if 4 < polar(prev[k], m)[2] < 20: pick = k, prev[k]
    if not pick: say("no pillar in reach, %d landed" % len(landed)); time.sleep(.5); continue
    v = pick[1]; m = me(); yaw_, pi, d = polar((v[0], v[1] + 1.2, v[2]), m)
    send(port, "look %.1f %.1f" % (yaw_, pi)); time.sleep(.1); send(port, "press l 4"); time.sleep(.4)
    while time.time() - started < 6:
        r = aimed()
        if r is None: send(port, "press l 4"); time.sleep(.4); continue   # (a blow switched the rune off)
        ok, dx, dy = r
        if ok: break
        if dx is not None: turn(dx, -dy); continue
        turn(0, 90 if int(time.time() * 2) % 2 else -90)
    say("pillar %.1f m away" % d, "aimed" if ok else "missed", "after %.1f s" % (time.time() - started))
    if not ok: send(port, "press b 4"); time.sleep(.4); continue
    send(port, "press a 4"); A = None; end = time.time() + .9
    while time.time() < end and not A: time.sleep(.03); A = mem.held()
    say("taken" if A else "not taken")
    if not A: send(port, "press b 4"); time.sleep(.4); continue
    before = mem.pos(A); end = time.time() + 22; told = asked = 0; still = time.time()
    while time.time() < end:
        c, z, i = mem.pos(A), mem.pos(BOSS), mem.rd(ME + 0x88, "<3f")
        if not c or not z or not i or mem.held() != A: say("  pillar let go or gone", c and tuple(round(v, 1) for v in c)); break
        m = {"x": i[0], "y": i[1], "z": i[2]}
        if math.dist(c, before) > .25: before, still = c, time.time()
        off = math.dist(c, z)
        if time.time() - still > 1.6 and off > 7: say("  it does not move any more, off %.1f" % off); break
        if time.time() - told > 1.5:
            say("  pillar", tuple(round(v, 1) for v in c), "boss", tuple(round(v) for v in z), "off", round(off, 1)); told = time.time()
        if off < 8 and time.time() - asked > .4:
            q = quick(); asked = time.time()
            if q and q[1].startswith(OPEN): say("STUNNED", q); break
        (a, b, e), (a2, b2, e2) = polar(c, m), polar((z[0], z[1] + 1, z[2]), m)
        eye = (m["x"], m["y"] + 1.6, m["z"]); da, db, de = wrap(a2 - a), b2 - b, math.dist(z, eye) - math.dist(c, eye)
        x = 0 if abs(da) < 2 else -math.copysign(min(1, max(.35, math.sqrt(min(abs(da), 40) / 40))), da)
        y = 0 if abs(db) < 2 else math.copysign(min(1, max(.35, math.sqrt(min(abs(db), 40) / 40))), db)
        stick(x, y, 7)
        if abs(de) > .7: send(port, "press %s 7" % ("up" if de > 0 else "down"))
        time.sleep(.09)
    send(port, "press b 4"); end = time.time() + 1.5
    while time.time() < end:
        q = quick()
        if q and q[1].startswith(OPEN): break
        time.sleep(.05)
    say("boss", q)
    if q and q[1].startswith(OPEN): break
say("life", (quick() or [None])[0])
