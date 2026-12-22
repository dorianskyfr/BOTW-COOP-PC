"""Vah Naboris, electric orbs: takes an orb with Magnesis and puts it on a stand, with the pad only (the orb is never
moved by a command; the player is placed with tp). Magnesis must be the selected rune.
  orb.py RUN_DIR PLAYER where                     positions of the orbs in this player's game
  orb.py RUN_DIR PLAYER do ORB_HASH X Z X2 Y2 Z2   stand at X Z (floor 131), grab the orb, bring it to X2 Y2 Z2, let go"""
import math, os, re, subprocess, sys, time
import numpy as np
from PIL import Image
R, P = sys.argv[1], int(sys.argv[2])
CTL = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ctl.py')
def ctl(s):
    return subprocess.run([sys.executable, CTL, str(47780 + P), '--seq', s], capture_output=True, text=True, errors='replace').stdout
def ball(h):
    ctl('coop actors Ball / wait 0.3')
    v = None
    for l in open(os.path.join(R, 'p%d' % P, 'savagewind.log'), encoding='utf8', errors='replace').read()[-12000:].splitlines():
        m = re.search(r'actor \S+\s+hash\s+%d\s+at\s+(\S+)\s+(\S+)\s+(\S+)' % h, l)
        if m: v = tuple(map(float, m.groups()))
    return v
def me():
    m = re.search(r'"x":([-\d.e]+),"y":([-\d.e]+),"z":([-\d.e]+)', ctl('pos'))
    return tuple(map(float, m.groups()))
def aimed():
    """What Magnesis can take is drawn pink, yellow once under the crosshair: (True, 0, 0) or (False, dx, dy) in pixels
    of a 1280-wide picture from the crosshair to the pink spot (None when there is none)."""
    f = os.path.join(R, 'p%d' % P, 'build', 'orb.png')
    ctl('shot build/orb.png / wait 0.5')
    a = np.asarray(Image.open(f).convert('RGB').resize((1280, 720))).astype(int)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    if ((r > 170) & (g > 150) & (b < 110))[330:391, 610:671].mean() > .06: return True, 0, 0
    m = ((r > 180) & (g < 130) & (b > 105) & (b - g > 45)).astype(float)
    k = 13; c = np.pad(m, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    full = c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k] > .85 * k * k
    full[:110, :330] = False; full[440:] = False  # (the rune's icon, the ground at our feet)
    ys, xs = np.nonzero(full)
    if not len(ys): return False, None, None
    n = np.argmin(np.hypot(xs - 640, ys - 360)); near = np.hypot(xs - xs[n], ys - ys[n]) < 90
    return False, xs[near].mean() + k / 2 - 640, ys[near].mean() + k / 2 - 360
def clamp(v, a): return max(-a, min(a, v))
if sys.argv[3] == 'where':
    for h in (1019613650, 2390442827): print(h, ball(h))
    sys.exit()
h = int(sys.argv[4]); sx, sz, tx, ty, tz = map(float, sys.argv[5:10])
b = ball(h); print('orb', b)
yaw = math.degrees(math.atan2(b[0] - sx, b[2] - sz))
ctl('teleport forget / tp %f 132.2 %f / wait 4 / look %f 0 / wait 1 / press l 6 / wait 1.5' % (sx, sz, yaw))
for i in range(24):
    ok, dx, dy = aimed()
    if ok: break
    print('aim', dx, dy, flush=True)
    if dx is None: ctl('stick r 0 %.1f 8 / wait 0.5' % (.5 if i % 8 < 4 else -.5)); continue
    q = []
    if abs(dx) > 14: q.append('stick r %.2f 0 %d' % (math.copysign(.5, dx), max(2, min(40, int(abs(dx) / 14)))))
    if abs(dy) > 14: q.append('stick r 0 %.2f %d' % (-math.copysign(.5, dy), max(2, min(40, int(abs(dy) / 14)))))
    ctl(' / wait 0.8 / '.join(q or ['stick r 0 0.3 2']) + ' / wait 0.8')
else:
    print('not aimed'); sys.exit(1)
ctl('press a 4 / wait 1.5 / stick r 0 0.5 20 / wait 1')
print('held?', b, '->', ball(h))
last, still = None, 0
for i in range(60):
    p, b = me(), ball(h)
    want, have = math.atan2(tx - p[0], tz - p[2]), math.atan2(b[0] - p[0], b[2] - p[2])
    da = math.degrees((want - have + math.pi) % (2 * math.pi) - math.pi)
    dd = math.hypot(tx - p[0], tz - p[2]) - math.hypot(b[0] - p[0], b[2] - p[2])
    off = math.dist((tx, tz), (b[0], b[2]))
    print('%2d turn %.0f dist %.1f off %.2f orb %.1f %.1f %.1f' % ((i, da, dd, off) + b), flush=True)
    if off < 0.45: break
    s = []
    d = math.hypot(b[0] - p[0], b[2] - p[2])
    still = still + 1 if last and math.dist(last, b) < .05 else 0
    last = b
    if still > 6: print('it does not move any more'); break
    if dd < -1: s.append('press down %d / wait 0.7' % min(30, int(-dd * 8)))  # (closer first: posts and doors are in the way)
    elif abs(da) > 2: s.append('stick r %.2f 0 %d / wait 0.7' % (-math.copysign(.6 if abs(da) < 25 else 1, da), max(4, min(60, int(abs(da) * .9)))))
    elif abs(dd) > .3: s.append('press %s %d / wait 0.7' % ('up' if dd > 0 else 'down', max(3, min(30, int(abs(dd) * 8)))))
    else: s.append('stick r %.2f 0 4 / wait 0.7' % -math.copysign(.5, da))
    if b[1] < ty + .4: s.append('stick r 0 0.5 8 / wait 0.4')
    elif b[1] > ty + 2.5: s.append('stick r 0 -0.5 6 / wait 0.4')
    ctl(' / '.join(s))
ctl('press b 4 / wait 3')
print('let go ->', ball(h))

