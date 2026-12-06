"""Day-scene composer: sky, backdrop, ground, stand, vendor, customers, weather overlays. Everything on the 180x180 logical grid (1 art px = 2x2 screen px)."""
import sys, math
sys.path.insert(0, '.')
import numpy as np
from PIL import Image
from pxlib import *
import people, icons, stands, places

CURB_Y = 100          # logical y where the backdrop's sidewalk starts
FEET_Y = 114          # stand feet
PERS = people.build_all()
FIT = {}
for _nm, (_fr, _g, _sp, _lr) in PERS.items():
    ks = list(_fr.keys()); new, mp, ch = fit_palette([_fr[k] for k in ks], 15, protect=(INK, INK2, IDX['white'], IDX['lem']))
    FIT[_nm] = (len(set(int(v) for f in _fr.values() for v in f.a.flatten() if v)), len(set(int(v) for f in new for v in f.a.flatten() if v)), ch, {IDX_NAMES[a] if False else a: b for a, b in mp.items()})
    for k, f in zip(ks, new): _fr[k] = f
VENDOR = {}
for nm, args in (('v1', ('lem', 'lem', 'sk1', 'hbrn')), ('v2', ('tea', 'tea', 'sk3', 'hblk'))):
    gr, spec, lr, _ = people.vendor(*args)
    VENDOR[nm] = {k: people.render(people.pose(gr, k, lr), spec) for k in ('stand', 'happy', 'sip')}

def feet_of(g):
    ys = np.where(g.a.any(axis=1))[0]; return int(ys[-1])
def cx_of(g): return people.OX + 8

# ---------------- sky ----------------
SKY = {   # period -> list of band colour names top..horizon
 'am':   ['sky', 'skyH', 'sndH', 'lemH'],
 'noon': ['skyS', 'sky', 'skyH', 'white'],
 'pm':   ['purH', 'pnkH', 'orgH', 'lemH'],
}
SKY_GREY = {'am': ['gry', 'gryH', 'gryH', 'white'], 'noon': ['gry', 'gryH', 'gryH', 'white'], 'pm': ['gryS', 'gry', 'gryH', 'pnkH']}
def sky(w, h, period, weather):
    g = G(w, h); cols = (SKY_GREY if weather in ('rain',) else SKY)[period]; n = len(cols); bh = h / n
    for y in range(h):
        k = min(int(y / bh), n - 1); frac = (y - k * bh) / bh
        c = IDX[cols[k]]
        if k + 1 < n and frac > 0.62:
            # 2-row ordered dither into the next band
            for x in range(w):
                if (x + y) % 2 == 0 and (frac > 0.8 or x % 2 == 0): g.px(x, y, IDX[cols[k + 1]])
                else: g.px(x, y, c)
        else:
            g.rect(0, y, w - 1, y, c)
    return g

def ground(g, i, y0=CURB_Y):
    t = places.ground(i)
    for y in range(y0, g.h):
        for x in range(g.w): g.a[y, x] = t.a[(y - y0) % 16, x % 16]
    # darker band at the very bottom so the HUD sits on a calm area
    for y in range(g.h - 14, g.h):
        for x in range(g.w):
            if (x + y) % 2 == 0 and y > g.h - 8: g.a[y, x] = IDX[['gryS', 'grnS', 'gry', 'sndS', 'snd', 'gryS'][i]]

# ---------------- weather props ----------------
def rain_streaks(g, seed=3, n=46, col='skyS'):
    r = np.random.RandomState(seed)
    for _ in range(n):
        x, y = r.randint(0, g.w), r.randint(0, g.h)
        for k in range(4): g.px(x - k // 2, y + k, IDX[col] if k < 3 else IDX['skyH'])
def heat_shimmer(g, y, seed=2):
    r = np.random.RandomState(seed)
    for _ in range(9):
        x = r.randint(4, g.w - 20); yy = y + r.randint(-4, 4)
        for k in range(10): g.px(x + k, yy + (1 if (k // 3) % 2 else 0), IDX['white'] if k % 2 == 0 else IDX['lemH'])

TINT = {'am': ((255, 236, 200), 26), 'noon': ((255, 255, 255), 0), 'pm': ((255, 150, 90), 46)}
def tint_img(img, period, weather):
    a = np.asarray(img.convert('RGB')).astype(np.float32)
    col, al = TINT[period]
    if al: a = a * (1 - al / 255) + np.array(col, np.float32) * (al / 255)
    if weather == 'rain': a = a * np.array([0.88, 0.91, 0.98], np.float32)
    elif weather == 'cloud': a = a * np.array([0.93, 0.95, 0.99], np.float32)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGB')

# ---------------- customers + bubbles ----------------
def glyph(rows, cols):
    g = G(len(rows[0]), len(rows))
    for j, r in enumerate(rows):
        for i, ch in enumerate(r):
            if ch in cols: g.px(i, j, IDX[cols[ch]])
    return g
GLY = {
 'heart': glyph([".R.R.", "RRRRR", "RRRRR", ".RRR.", "..R.."], {'R': 'red'}),
 'coin':  glyph([".YYY.", "YYOYY", "YOYYY", "YYOYY", ".YYY."], {'Y': 'lem', 'O': 'lemS'}),
 'x':     glyph(["R...R", ".R.R.", "..R..", ".R.R.", "R...R"], {'R': 'red'}),
 'clock': glyph([".GGG.", "G.G.G", "G.GGG", "G...G", ".GGG."], {'G': 'gryS'}),
 'price': glyph([".YYY.", "YROYY", "YOROY", "YYORY", ".YYY."], {'Y': 'lem', 'O': 'lemS', 'R': 'red'}),
}
def bubble(kind):
    b = icons.bubble(kind).copy(); gl = GLY[kind]; b.blit(gl, 5, 3); return b

def draw_person(g, name, pose_, x, feet, bob=0):
    fr = PERS[name][0][pose_]; fy = feet_of(fr)
    g.blit(fr, x - cx_of(fr), feet - fy + bob)

def draw_vendor(g, which, pose_, x, feet):
    fr = VENDOR[which][pose_]; fy = feet_of(fr); g.blit(fr, x - cx_of(fr), feet - fy)

def pour(g, x, y, fr):
    pass

# ---------------- stand ----------------
def draw_stand(g, tier, cx, feet, vendor='v1', vpose='stand'):
    back, front, W, H, top = stands.build(tier)
    x0 = cx - W // 2; y0 = feet - H
    g.blit(back, x0, y0)
    # the vendor stands behind the counter: bottom of the sprite hidden by the front layer
    vf = VENDOR[vendor][vpose]; vy = feet_of(vf)
    g.blit(vf, cx - cx_of(vf) + 2 + (18 if tier == 3 else 0), y0 + top - 1 - vy + 9)
    g.blit(front, x0, y0)
    return (x0, y0, W, H, top)

def compose(place, tier=1, weather='sun', period='noon', customers=(), seed=0, extras=None, events=None, vendor='v1', vpose='stand'):
    """returns the 180x180 logical scene as RGB PIL (before tint) -- customers: list of (persona, pose, x, feet, bubble|None)"""
    i = place
    g = G(180, 180)
    g.blit(sky(180, CURB_Y + 2, period, weather), 0, 0)
    if weather == 'sun' or weather == 'hot':
        s = icons.sun(24 if weather == 'sun' else 30)
        g.blit(s, 124 if weather == 'sun' else 118, 24 if weather == 'sun' else 20)
    if weather in ('cloud', 'rain'):
        mk = icons.cloud if weather == 'cloud' else icons.cloud_dark
        for (cx_, cy_) in ((24, 30), (122, 24), (140, 40)): g.blit(mk(), cx_, cy_)
    if weather == 'sun':
        g.blit(icons.cloud(), 26, 34)
    bd = places.place(i); g.blit(bd, 0, CURB_Y - bd.h + 4)
    ground(g, i)
    cx = 90
    st = draw_stand(g, tier, cx, FEET_Y, vendor, vpose)
    if events: events(g, st)
    for (nm, ps, x, feet, bub) in sorted(customers, key=lambda c: c[3]):
        draw_person(g, nm, ps, x, feet)
        if bub:
            fr = PERS[nm][0][ps]; ys = np.where(fr.a.any(axis=1))[0]; top = feet - feet_of(fr) + int(ys[0])
            b = bubble(bub); g.blit(b, x - 4, top - b.h + 1)
    if weather == 'hot': heat_shimmer(g, FEET_Y + 6)
    if weather == 'rain':
        for (px_, py_) in ((20, 150), (118, 160), (60, 146), (150, 152)): g.blit(icons.puddle(), px_, py_)
        rain_streaks(g, seed + 3)
    if extras: extras(g)
    img = rgb_of(g.a).convert('RGB')
    return tint_img(img, period, weather), g
