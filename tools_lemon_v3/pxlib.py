"""Lemonade v3 pixel-art library: ONE master palette, ONE outline rule, ONE shading rule.
Everything is drawn on a logical grid (1 art px = 2x2 screen px on the 360x360 puck) as palette *indices*; nothing is anti-aliased.
Frames are uint8 index arrays (0 = transparent). Outline + shading are applied by functions here, never by hand."""
import numpy as np
from PIL import Image

# ---------- the master palette (grouped in ramps: hi / base / shade; light comes from the top-left) ----------
_P = [
 ('clear', '#000000'),
 ('ink', '#2a2336'), ('ink2', '#5b4a73'), ('white', '#fffdf4'),
 ('lemH', '#fff49a'), ('lem', '#ffd83c'), ('lemS', '#f0a21a'),
 ('orgH', '#ffb85c'), ('org', '#f08a24'), ('orgS', '#c25a1c'),
 ('redH', '#ff8a78'), ('red', '#e4504a'), ('redS', '#a63049'),
 ('pnkH', '#ffc2d0'), ('pnk', '#f58aa8'), ('pnkS', '#c25a85'),
 ('purH', '#c9a4ee'), ('pur', '#8e62c8'), ('purS', '#5c3d94'),
 ('bluH', '#8cc4ff'), ('blu', '#4a8ad8'), ('bluS', '#2c4f9c'), ('navy', '#1f2c66'),
 ('skyH', '#dff6ff'), ('sky', '#a6e0f6'), ('skyS', '#74c2ea'),
 ('teaH', '#7fe0cf'), ('tea', '#2fb0a2'), ('teaS', '#1c7480'),
 ('grnH', '#b8ec78'), ('grn', '#5cbc4c'), ('grnS', '#2f8250'), ('dgr', '#1f5e44'),
 ('wodH', '#e8b478'), ('wod', '#b8793f'), ('wodS', '#7c4c2c'),
 ('brkH', '#e08068'), ('brk', '#b8584a'), ('brkS', '#843c3e'),
 ('gryH', '#e4e6f0'), ('gry', '#a4aac0'), ('gryS', '#656c88'), ('dgy', '#3d4260'),
 ('sndH', '#fff0c0'), ('snd', '#f2d48c'), ('sndS', '#cfa862'),
 ('sk1H', '#ffe4c8'), ('sk1', '#f8c9a0'), ('sk1S', '#d9966c'),
 ('sk2', '#e0a070'), ('sk2S', '#b87048'),
 ('sk3', '#a86a44'), ('sk3S', '#7a4630'),
 ('sk4', '#6e3f2c'), ('sk4S', '#4a2a20'),
 ('hbrn', '#6b4328'), ('hbrnS', '#432a1c'), ('hbld', '#f0c860'), ('hbldS', '#c79a3a'), ('hblk', '#2e2430'),
]
NAMES = [n for n, _ in _P]; IDX = {n: i for i, n in enumerate(NAMES)}
RGB = np.array([[int(h[i:i + 2], 16) for i in (1, 3, 5)] for _, h in _P], np.uint8)
def C(name): return IDX[name]
INK, INK2 = IDX['ink'], IDX['ink2']
RAMP = {}   # ramp name -> (hi, base, shade) indices
for base in ('lem', 'org', 'red', 'pnk', 'pur', 'blu', 'sky', 'tea', 'grn', 'wod', 'brk', 'gry', 'snd'):
    RAMP[base] = (IDX[base + 'H'], IDX[base], IDX[base + 'S'])
RAMP['sk1'] = (IDX['sk1H'], IDX['sk1'], IDX['sk1S']); RAMP['sk2'] = (IDX['sk2'], IDX['sk2'], IDX['sk2S'])
RAMP['sk3'] = (IDX['sk3'], IDX['sk3'], IDX['sk3S']); RAMP['sk4'] = (IDX['sk4'], IDX['sk4'], IDX['sk4S'])
RAMP['hbrn'] = (IDX['hbrn'], IDX['hbrn'], IDX['hbrnS']); RAMP['hbld'] = (IDX['hbld'], IDX['hbld'], IDX['hbldS']); RAMP['hblk'] = (IDX['hblk'], IDX['hblk'], IDX['dgy'])
RAMP['white'] = (IDX['white'], IDX['white'], IDX['gryH']); RAMP['navy'] = (IDX['bluS'], IDX['navy'], IDX['navy']); RAMP['dgr'] = (IDX['grnS'], IDX['dgr'], IDX['dgr'])
RAMP['dgy'] = (IDX['gryS'], IDX['dgy'], IDX['dgy']); RAMP['ink'] = (INK2, INK, INK)
RAMP['gryH'] = (IDX['white'], IDX['gryH'], IDX['gry'])
RAMP['mouth'] = (IDX['redS'], IDX['redS'], IDX['redS']); RAMP['wodS']=(IDX['wodS'],IDX['wodS'],IDX['wodS'])
def rgb_of(a, bg=None):
    """index array -> RGBA image (alpha 0 where index 0, or composited over bg=(r,g,b))"""
    im = np.zeros(a.shape + (4,), np.uint8); im[..., :3] = RGB[a]; im[..., 3] = np.where(a == 0, 0, 255)
    img = Image.fromarray(im, 'RGBA')
    if bg is not None: b = Image.new('RGBA', img.size, tuple(bg) + (255,)); b.alpha_composite(img); return b
    return img

class G:
    """index canvas"""
    def __init__(s, w, h, a=None): s.w, s.h = w, h; s.a = np.zeros((h, w), np.uint8) if a is None else a.copy()
    def copy(s): return G(s.w, s.h, s.a)
    def px(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h and c is not None: s.a[y, x] = c
    def get(s, x, y): return int(s.a[y, x]) if 0 <= x < s.w and 0 <= y < s.h else 0
    def rect(s, x0, y0, x1, y1, c):
        x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, s.w - 1), min(y1, s.h - 1)
        if x1 >= x0 and y1 >= y0: s.a[y0:y1 + 1, x0:x1 + 1] = c
    def hline(s, x0, x1, y, c): s.rect(x0, y, x1, y, c)
    def vline(s, x, y0, y1, c): s.rect(x, y0, x, y1, c)
    def line(s, x0, y0, x1, y1, c):
        dx, dy = abs(x1 - x0), -abs(y1 - y0); sx = 1 if x0 < x1 else -1; sy = 1 if y0 < y1 else -1; e = dx + dy
        while True:
            s.px(x0, y0, c)
            if x0 == x1 and y0 == y1: break
            e2 = 2 * e
            if e2 >= dy: e += dy; x0 += sx
            if e2 <= dx: e += dx; y0 += sy
    def ell(s, cx, cy, rx, ry, c):   # filled, centre may be .5
        for y in range(int(cy - ry - 1), int(cy + ry + 2)):
            for x in range(int(cx - rx - 1), int(cx + rx + 2)):
                if ((x + .5 - cx - .5) / (rx + .3)) ** 2 + ((y + .5 - cy - .5) / (ry + .3)) ** 2 <= 1: s.px(x, y, c)
    def poly(s, pts, c):
        ys = [p[1] for p in pts]
        for y in range(min(ys), max(ys) + 1):
            xs = []
            for i in range(len(pts)):
                (xa, ya), (xb, yb) = pts[i], pts[(i + 1) % len(pts)]
                if ya == yb: continue
                if min(ya, yb) <= y < max(ya, yb): xs.append(xa + (y - ya) * (xb - xa) / (yb - ya))
            xs.sort()
            for i in range(0, len(xs) - 1, 2): s.hline(int(round(xs[i])), int(round(xs[i + 1])) - 1, y, c)
    def stamp(s, rows, x0, y0, key, over=True):
        """string grid; '.' = untouched, ' ' = untouched; key maps char -> index (or name)"""
        for j, r in enumerate(rows):
            for i, ch in enumerate(r):
                if ch in '. ': continue
                v = key[ch]; s.px(x0 + i, y0 + j, IDX[v] if isinstance(v, str) else v)
    def blit(s, o, x, y, behind=False):
        for j in range(o.h):
            for i in range(o.w):
                v = o.a[j, i]
                if v and 0 <= x + i < s.w and 0 <= y + j < s.h and (not behind or s.a[y + j, x + i] == 0): s.a[y + j, x + i] = v
    def mask(s): return s.a != 0
    def trim(s):
        ys, xs = np.nonzero(s.a)
        if not len(ys): return G(1, 1), 0, 0
        x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
        return G(x1 - x0 + 1, y1 - y0 + 1, s.a[y0:y1 + 1, x0:x1 + 1]), int(x0), int(y0)

def autoshade(g, region_mask, ramp, hi_edge=True):
    """THE shading rule: inside a region, a cell whose west or north neighbour is outside the region gets the highlight; else a cell whose east or
    south neighbour is outside gets the shade; the rest is the base colour."""
    hi, base, sh = RAMP[ramp] if isinstance(ramp, str) else ramp
    m = region_mask; h, w = m.shape
    def inn(x, y): return 0 <= x < w and 0 <= y < h and m[y, x]
    for y in range(h):
        for x in range(w):
            if not m[y, x]: continue
            if hi_edge and (not inn(x - 1, y) or not inn(x, y - 1)): g.a[y, x] = hi
            elif not inn(x + 1, y) or not inn(x, y + 1): g.a[y, x] = sh
            else: g.a[y, x] = base

def outline(g, pad=1):
    """THE outline rule: a 1 px outline around the silhouette; cells on the east / south side of the shape are `ink`, west / north cells are `ink2`
    (lit from the top-left). Returns a new, larger G (pad px margin)."""
    o = G(g.w + 2 * pad, g.h + 2 * pad); o.a[pad:pad + g.h, pad:pad + g.w] = g.a
    m = o.a != 0; out = o.a.copy(); h, w = m.shape
    for y in range(h):
        for x in range(w):
            if m[y, x]: continue
            west, north = x > 0 and m[y, x - 1], y > 0 and m[y - 1, x]
            east, south = x < w - 1 and m[y, x + 1], y < h - 1 and m[y + 1, x]
            if west or north: out[y, x] = INK          # we are east / south of the shape
            elif east or south: out[y, x] = INK2
    o.a = out; return o

def fill_holes(g, c=None):
    """enclosed transparent cells (not reachable from the canvas edge) become opaque (skill rule: no see-through highlights)"""
    from collections import deque
    h, w = g.a.shape; seen = np.zeros((h, w), bool); q = deque()
    for x in range(w):
        for y in (0, h - 1):
            if g.a[y, x] == 0 and not seen[y, x]: seen[y, x] = True; q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if g.a[y, x] == 0 and not seen[y, x]: seen[y, x] = True; q.append((x, y))
    while q:
        x, y = q.popleft()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < w and 0 <= ny < h and g.a[ny, nx] == 0 and not seen[ny, nx]: seen[ny, nx] = True; q.append((nx, ny))
    holes = (g.a == 0) & ~seen
    if c is None: c = IDX['white']
    g.a[holes] = c; return int(holes.sum())

def recolor(g, m):
    o = g.copy()
    for s_, d_ in m.items(): o.a[g.a == (IDX[s_] if isinstance(s_, str) else s_)] = IDX[d_] if isinstance(d_, str) else d_
    return o

def shift(g, dx=0, dy=0):
    o = G(g.w, g.h); ys, xs = np.nonzero(g.a)
    ok = (ys + dy >= 0) & (ys + dy < g.h) & (xs + dx >= 0) & (xs + dx < g.w); o.a[ys[ok] + dy, xs[ok] + dx] = g.a[ys[ok], xs[ok]]; return o

def flip(g): return G(g.w, g.h, g.a[:, ::-1])

def scale_nn(img, k): return img.resize((img.width * k, img.height * k), Image.NEAREST)

def colors_used(g): return sorted(set(int(v) for v in np.unique(g.a) if v))

def packed_bytes(g, trim=True):
    """LVGL LV_IMG_CF_INDEXED_4BIT payload: 16 palette entries x 4 B + w*h/2 (rows padded to a byte) after trimming transparent margins"""
    t = g.trim()[0] if trim else g
    return 64 + ((t.w + 1) // 2) * t.h

def sheet(images, cols, scale, gap=2, bg=(240, 238, 230), labels=None):
    """images: list of G (or PIL images); returns PIL"""
    ims = [i if isinstance(i, Image.Image) else rgb_of(i.a) for i in images]
    w = max(i.width for i in ims); h = max(i.height for i in ims); rows = (len(ims) + cols - 1) // cols
    out = Image.new('RGBA', ((w + gap) * cols * scale + gap * scale, (h + gap) * rows * scale + gap * scale), bg + (255,))
    for n, i in enumerate(ims):
        x = gap * scale + (n % cols) * (w + gap) * scale; y = gap * scale + (n // cols) * (h + gap) * scale
        out.alpha_composite(scale_nn(i, scale), (x + (w - i.width) * scale // 2, y + (h - i.height) * scale))
    return out

def shape(g, ramp, draw, tones=3):
    """draw(t, 1) paints a mask on a temp canvas; the region is shaded with the ONE shading rule and painted into g"""
    t = G(g.w, g.h); draw(t, 1); autoshade(g, t.a != 0, RAMP[ramp] if isinstance(ramp, str) else ramp, hi_edge=(tones == 3))

def obj(w, h, fn, pad=1, ol=True):
    g = G(w, h); fn(g); return outline(g, pad) if ol else g

# ---- 3x5 sign font (A-Z, 0-9 subset) and 5x7 number font ----
F35 = {
'A': ".X.X.XXXXX.XX.X", 'B': "XX.X.XXX.X.XXX.", 'C': ".XXX..X..X...XX", 'D': "XX.X.XX.XX.XXX.", 'E': "XXXX..XX.X..XXX", 'F': "XXXX..XX.X..X..",
'G': ".XXX..X.XX.X.XX", 'H': "X.XX.XXXXX.XX.X", 'I': "XXX.X..X..X.XXX", 'J': "..X..X..XX.X.X.", 'K': "X.XX.XXX.X.XX.X", 'L': "X..X..X..X..XXX",
'M': "X.XXXXXXXX.XX.X", 'N': "XXXX.XX.XX.XX.X", 'O': ".X.X.XX.XX.X.X.", 'P': "XX.X.XXX.X..X..", 'R': "XX.X.XXX.X.XX.X", 'S': ".XXX...X...XXX.",
'T': "XXX.X..X..X..X.", 'U': "X.XX.XX.XX.XXXX", 'V': "X.XX.XX.XX.X.X.", 'W': "X.XX.XXXXXXXXX.", 'Y': "X.XX.X.X..X..X.", ' ': "...............",
'0': "XXXX.XX.XX.XXXX", '1': ".X.XX..X..X.XXX", '2': "XX...X.X.X..XXX", '3': "XX...X.XX..XXX.", '4': "X.XX.XXXX..X..X", '5': "XXXX..XX...XXX.", '$': ".XXXX.XXX.X.XX.",
}
F57 = {
'0': ".XXX.X...XX..XXX.X.XXX..XX...X.XXX.", '1': "..X...XX....X.....X.....X.....X...XXX.", '2': ".XXX.X...X....X...X...X...X...XXXXX",
'3': "XXXX.....X....X..XXX.....X....X.XXXX.", '4': "...X...XX..X.X.X..X.XXXXX...X....X.", '5': "XXXXXX....XXXX.....X....XX...X.XXX.",
'6': ".XXX.X....X....XXXX.X...XX...X.XXX.", '7': "XXXXX....X...X...X...X...X...X...X...", '8': ".XXX.X...XX...X.XXX.X...XX...X.XXX.",
'9': ".XXX.X...XX...X.XXXX....X....X.XXX.",
}
def _g57(ch):
    rows = {
    '0': [".XXX.", "X...X", "X..XX", "X.X.X", "XX..X", "X...X", ".XXX."], '1': ["..X..", ".XX..", "..X..", "..X..", "..X..", "..X..", ".XXX."],
    '2': [".XXX.", "X...X", "....X", "...X.", "..X..", ".X...", "XXXXX"], '3': ["XXXX.", "....X", "....X", ".XXX.", "....X", "....X", "XXXX."],
    '4': ["...X.", "..XX.", ".X.X.", "X..X.", "XXXXX", "...X.", "...X."], '5': ["XXXXX", "X....", "XXXX.", "....X", "....X", "X...X", ".XXX."],
    '6': [".XXX.", "X....", "X....", "XXXX.", "X...X", "X...X", ".XXX."], '7': ["XXXXX", "....X", "...X.", "..X..", ".X...", ".X...", ".X..."],
    '8': [".XXX.", "X...X", "X...X", ".XXX.", "X...X", "X...X", ".XXX."], '9': [".XXX.", "X...X", "X...X", ".XXXX", "....X", "....X", ".XXX."],
    '$': ["..X..", ".XXXX", "X.X..", ".XXX.", "..X.X", "XXXX.", "..X.."], '.': [".....", ".....", ".....", ".....", ".....", ".XX..", ".XX.."],
    ',': [".....", ".....", ".....", ".....", ".XX..", ".XX..", ".X..."], '-': [".....", ".....", ".....", ".XXX.", ".....", ".....", "....."],
    '+': [".....", "..X..", "..X..", "XXXXX", "..X..", "..X..", "....."], ':': [".....", ".XX..", ".XX..", ".....", ".XX..", ".XX..", "....."],
    ' ': ["....."] * 7, 'x': [".....", ".....", "X...X", ".X.X.", "..X..", ".X.X.", "X...X"], '%': ["XX..X", "XX.X.", "..X..", "..X..", ".X.XX", "X..XX", "....."],
    }
    return rows[ch]
F35.update({k: ''.join(v) for k, v in {'6': ['XXX', 'X..', 'XXX', 'X.X', 'XXX'], '7': ['XXX', '..X', '..X', '.X.', '.X.'], '8': ['XXX', 'X.X', 'XXX', 'X.X', 'XXX'], '9': ['XXX', 'X.X', 'XXX', '..X', 'XXX'], 'Q': ['XXX', 'X.X', 'X.X', 'XXX', '..X'], 'X': ['X.X', 'X.X', '.X.', 'X.X', 'X.X'], 'Z': ['XXX', '..X', '.X.', 'X..', 'XXX'], '!': ['.X.', '.X.', '.X.', '...', '.X.'], '.': ['...', '...', '...', '...', '.X.'], ':': ['...', '.X.', '...', '.X.', '...'], '-': ['...', '...', 'XXX', '...', '...'], '/': ['..X', '..X', '.X.', 'X..', 'X..'], '+': ['...', '.X.', 'XXX', '.X.', '...'], '%': ['X.X', '..X', '.X.', 'X..', 'X.X'], "'": ['.X.', '.X.', '...', '...', '...'], '?': ['XXX', '..X', '.XX', '...', '.X.']}.items()})

def text35(s, c, shadow=None):
    """3x5 pixel lettering in colour index c (1 px spacing); shadow = optional index drawn 1 px down"""
    g = G(len(s) * 4, 7)
    for n, ch in enumerate(s.upper()):
        bits = F35.get(ch, F35[' '])
        for j in range(5):
            for i in range(3):
                if bits[j * 3 + i] == 'X':
                    if shadow is not None: g.px(n * 4 + i, j + 1, shadow)
                    g.px(n * 4 + i, j, c)
    return g.trim()[0] if g.a.any() else g
def num57(s, ramp='lem', bold=True):
    """chunky coin numbers: 5x7 glyphs fattened to 2 px strokes, shaded with the ONE shading rule, outlined. returns a G"""
    adv = 7
    m = G(len(s) * adv + 2, 10)
    for n, ch in enumerate(s):
        rows = _g57(ch)
        for j, r in enumerate(rows):
            for i, v in enumerate(r):
                if v == 'X':
                    m.px(n * adv + i, j, 1)
                    if bold: m.px(n * adv + i + 1, j, 1)
    g = G(m.w, m.h); autoshade(g, m.a != 0, RAMP[ramp], hi_edge=True)
    return outline(g.trim()[0], 1)

def fit_palette(frames, limit=15, protect=()):
    """Shared-palette fit for a set of frames: merge the least-used colour into its nearest-by-RGB colour until the UNION of all frames has <= limit colours
    (so every frame is <=15 and fits LV_IMG_CF_INDEXED_4BIT). Returns (new frames, merge map {old: new}, changed pixel count)."""
    import collections
    cnt = collections.Counter()
    for f in frames:
        for v, n in zip(*np.unique(f.a[f.a != 0], return_counts=True)): cnt[int(v)] += int(n)
    mp = {}
    live = dict(cnt)
    D = lambda a_, b_: float(np.sum((RGB[a_].astype(int) - RGB[b_].astype(int)) ** 2))
    while len(live) > limit:
        best = None
        for c in live:
            if c in protect: continue
            for o in live:
                if o == c: continue
                cost = live[c] ** 0.5 * D(c, o) ** 0.5     # few pixels + near colour = cheap merge
                if best is None or cost < best[0]: best = (cost, c, o)
        _, c, t = best
        live[t] += live.pop(c); mp[c] = t
        for k, v in list(mp.items()):
            if v == c: mp[k] = t
    out, changed = [], 0
    for f in frames:
        g = f.copy()
        for s_, d_ in mp.items():
            m = f.a == s_; changed += int(m.sum()); g.a[m] = d_
        out.append(g)
    return out, mp, changed
