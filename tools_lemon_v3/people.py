"""Persona sprites: ONE master body (chibi, facing left, 16x26) -> every persona is a region-colour map + stamped props / posture edits.
Frames (stand, walkA, walkB, sip, happy, grumpy) are programmatic pixel edits of the persona's own stand grid.
Region chars: H hair, S head skin, g limb skin, E eyes, M mouth, T top, A sleeve, B bottom, O shoes, C headwear, K skirt (static),
X/Y/Z props, W white detail, l lemonade, i ink detail."""
import numpy as np
from pxlib import *

MASTER = [
"................",  # 0
"....HHHHHHHH....",  # 1
"...HHHHHHHHHH...",  # 2
"...HHHHHHHHHH...",  # 3
"...HHSSSSSSHH...",  # 4
"...HSSSSSSSSH...",  # 5
"...HSESSSESSH...",  # 6
"...HSESSSESSH...",  # 7
"....SSMMSSSS....",  # 8
".....SSSSSS.....",  # 9
"....TTTTTTTT....",  # 10
"..AATTTTTTTTAA..",  # 11
"..AATTTTTTTTAA..",  # 12
"..AATTTTTTTTAA..",  # 13
"..AATTTTTTTTAA..",  # 14
"..ggTTTTTTTTgg..",  # 15
"..gg.TTTTTT.gg..",  # 16
"....BBBBBBBB....",  # 17
"....BBBBBBBB....",  # 18
"....BBB..BBB....",  # 19
"....BBB..BBB....",  # 20
"....BBB..BBB....",  # 21
"....BBB..BBB....",  # 22
"....BBB..BBB....",  # 23
"...OOOO..OOOO...",  # 24
"...OOOO..OOOO...",  # 25
]
CW, CH = 32, 34
OX, OY = 10, 5

class Grid:
    def __init__(s):
        s.g = np.full((CH, CW), '.', '<U1')
        for j, r in enumerate(MASTER):
            for i, ch in enumerate(r): s.g[OY + j, OX + i] = ch
    def copy(s): n = Grid.__new__(Grid); n.g = s.g.copy(); return n
    def put(s, x, y, ch):
        X, Y = OX + x, OY + y
        if 0 <= X < CW and 0 <= Y < CH: s.g[Y, X] = ch
    def get(s, x, y):
        X, Y = OX + x, OY + y
        return s.g[Y, X] if 0 <= X < CW and 0 <= Y < CH else '.'
    def rect(s, x0, y0, x1, y1, ch):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1): s.put(x, y, ch)
    def stamp(s, x, y, rows):          # '.' keeps, '_' erases
        for j, r in enumerate(rows):
            for i, ch in enumerate(r):
                if ch != '.': s.put(x + i, y + j, '.' if ch == '_' else ch)
    def recolor(s, a, b, y0=-99, y1=99):
        for y in range(CH):
            if y0 <= y - OY <= y1: s.g[y][s.g[y] == a] = b
    def cut_rows(s, rows):             # delete master rows, pull everything below up (shorter legs / torso)
        keep = [y for y in range(CH) if (y - OY) not in rows]
        s.g = np.vstack([s.g[keep], np.full((CH - len(keep), CW), '.', '<U1')])
    def hunch(s):                      # head+shoulders shift 1 row down and 1 col forward (granny)
        # delete torso row 13 and re-insert a blank row on top: everything above moves down
        s.cut_rows([13]); s.g = np.vstack([np.full((1, CW), '.', '<U1'), s.g[:-1]]); s.g[OY + 13 - 13 + 0:0] = s.g[OY + 13 - 13 + 0:0]
        # NB: cut_rows pulled the legs up by one, the blank row pushed the top down -> the legs now start 1 row early; restore by padding
        # (handled by caller anchoring the feet)

def face(gr, kind):
    for y in range(4, 10):
        for x in range(3, 13):
            if gr.get(x, y) in 'EM': gr.put(x, y, 'S')
    E = lambda x, y: gr.put(x, y, 'E'); M = lambda x, y: gr.put(x, y, 'M')
    if kind == 'neutral':
        for x in (5, 9): E(x, 6); E(x, 7)
        M(6, 8); M(7, 8)
    elif kind == 'happy':
        for x in (5, 9): E(x - 1, 7); E(x, 6); E(x + 1, 7)
        M(5, 8); M(8, 8); M(6, 9); M(7, 9)
    elif kind == 'grumpy':
        for x in (5, 9): E(x, 6); E(x, 7)
        E(4, 5); E(5, 5); E(9, 5); E(10, 5); M(5, 9); M(6, 9); M(7, 9); M(8, 9)
    elif kind == 'sip':
        for x in (5, 9): E(x - 1, 7); E(x, 7); E(x + 1, 7)
        M(7, 9)
    return gr

LEG = set('BOg')
def _cells(gr, chars, x0, x1, y0, y1):
    return [(OX + x, OY + y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if gr.get(x, y) in chars]

def pose(base, kind, legrows=(19, 25), shoerow0=24):
    gr = base.copy(); y0, y1 = legrows
    if kind == 'stand': face(gr, 'neutral'); return gr
    face(gr, {'walkA': 'neutral', 'walkB': 'neutral', 'sip': 'sip', 'happy': 'happy', 'grumpy': 'grumpy'}[kind])
    L = _cells(base, LEG, 0, 7, y0, y1); R = _cells(base, LEG, 8, 15, y0, y1)
    AL = _cells(base, 'Ag', 2, 3, 11, 16); AR = _cells(base, 'Ag', 12, 13, 11, 16)
    def move(cells, dx, dy):
        ch = [gr.g[y, x] for x, y in cells]
        for x, y in cells: gr.g[y, x] = '.'
        for (x, y), c in zip(cells, ch): gr.g[y + dy, x + dx] = c
    if kind in ('walkA', 'walkB'):
        s = 1 if kind == 'walkA' else -1
        fwd, back = (L, R) if s == 1 else (R, L)
        move(fwd, -1, 0); move(back, +1, -1)
        for cells, dy in ((AL, -s), (AR, s)):
            ch0 = gr.g[cells[0][1], cells[0][0]] if cells else '.'
            top = {}
            for x, y in cells: top[x] = min(top.get(x, 999), y)
            move(cells, 0, dy)
            if dy > 0:
                for x, y in top.items(): gr.g[y, x] = 'A' if base.g[y, x] in 'Ag' and base.g[y, x] == 'A' else base.g[y, x]
        return gr
    if kind == 'sip':
        for x, y in AL: gr.g[y, x] = '.'
        gr.stamp(0, 8, [".WW.", ".ll.", ".ll."])
        gr.stamp(1, 11, ["AAg", "AAg"]); gr.stamp(2, 10, [".gg"]); gr.stamp(2, 9, [".ag"][:0] or ["..."])
        gr.stamp(1, 10, ["gg"])
        return gr
    if kind == 'happy':
        for x, y in AL: gr.g[y, x] = '.'
        gr.stamp(1, 6, ["gg", "gg", "AA", "AA", "AA"]); gr.stamp(2, 11, ["AA", "AA"])
        gr.stamp(1, 11, ["_"]); gr.g[OY + 11, OX + 1] = '.'
        return gr
    return gr

def render(gr, spec):
    """spec: char -> (ramp, tones). tones 3 = hi/base/shade, 2 = base/shade, 1 = flat"""
    g = G(CW, CH); spec = {'l': ('lem', 1), **spec}; spec['M'] = ('mouth', 1); spec.setdefault('W', ('white', 1))
    for ch, (ramp, tones) in spec.items():
        m = gr.g == ch
        if not m.any(): continue
        if tones == 1: g.a[m] = RAMP[ramp][1]
        else: autoshade(g, m, RAMP[ramp], hi_edge=(tones == 3))
    return outline(g, 1)

# --------------------------------------------------------------- personas
def S(skin): return {'S': (skin, 2), 'g': (skin, 2)}
BASE_SPEC = {'E': ('ink', 1), 'M': ('red', 1)}
MOUTH = 'redS'

def kid():
    gr = Grid(); gr.cut_rows([20, 21, 22]); gr.cut_rows([13])
    gr.recolor('B', 'B'); 
    # school backpack behind
    gr.stamp(12, 9, ["XXX", "XXX", "XXX", "XXX", "XXX", "XXX", ".XX"])
    # bowl cut: hair a little lower at the sides
    gr.stamp(3, 4, ["H"]); gr.stamp(12, 4, ["H"])
    # shorts: bottom only down to the pelvis; legs bare
    for y in range(17, 20):
        for x in range(2, 14):
            if gr.get(x, y) == 'B' and y >= 18 and False: gr.put(x, y, 'g')
    for y in range(17, 24):
        for x in range(4, 12):
            if gr.get(x, y) == 'B' and y >= 19: gr.put(x, y, 'g')
    spec = {**BASE_SPEC, **S('sk2'), 'H': ('hbrn', 2), 'T': ('org', 3), 'A': ('org', 3), 'B': ('blu', 2), 'O': ('white', 2), 'X': ('red', 2)}
    return gr, spec, (17, 21), 20
def student():
    gr = Grid()
    gr.stamp(5, 0, ["H.H.H"]); gr.stamp(4, 1, ["HHHHHHHH"])
    gr.stamp(5, 1, ["YYYYYY"]); gr.stamp(2, 4, ["Y"]); gr.stamp(2, 5, ["Y"]); gr.stamp(2, 6, ["Y"]); gr.stamp(2, 7, ["Y"])
    gr.stamp(13, 4, ["Y"]); gr.stamp(13, 5, ["Y"]); gr.stamp(13, 6, ["Y"]); gr.stamp(13, 7, ["Y"]); gr.stamp(3, 5, ["YY"][:1]); gr.stamp(12, 5, ["Y"]); gr.stamp(3, 6, ["Y"]); gr.stamp(12, 6, ["Y"])
    gr.stamp(11, 9, ["ZZZ", ".ZZ"])                        # hoodie hood
    gr.stamp(14, 11, ["XX", "XX", "XX", "XX", "XX", "XX", ".X"])   # backpack
    spec = {**BASE_SPEC, **S('sk1'), 'H': ('hblk', 2), 'T': ('pur', 3), 'A': ('pur', 3), 'Z': ('pur', 2), 'B': ('blu', 2), 'O': ('white', 2), 'X': ('teal' if False else 'tea', 2), 'Y': ('dgy', 1)}
    return gr, spec, (19, 25), 24
def parent():
    gr = Grid()
    gr.stamp(13, 3, ["H", "HH", "HH", ".H", ".H"])        # ponytail
    gr.stamp(-11, 14, [
        "...XXXXX...",
        "..XXXXXXX..",
        "..XXXXXXXY.",
        "..ZZZZZZZY.",
        "..ZZZZZZZ..",
        "..ZZZZZZZ..",
        "...ZZZZZ...",
        "....Y..Y...",
        "....Y..Y...",
        "...iii.iii.",
        "...iWi.iWi.",
        "...iii.iii."])
    gr.stamp(-4, 16, ["YYYYY"]); gr.stamp(-3, 15, ["Y"][:0] or ["."])
    gr.stamp(-2, 16, ["Y"]) 
    spec = {**BASE_SPEC, **S('sk3'), 'H': ('hbrn', 2), 'T': ('tea', 3), 'A': ('tea', 3), 'B': ('navy', 2), 'O': ('wod', 2), 'X': ('red', 2), 'Z': ('sky', 2), 'Y': ('dgy', 1), 'i': ('ink', 1), 'W': ('white', 1)}
    return gr, spec, (19, 25), 24
def granny():
    gr = Grid()
    gr.stamp(5, 0, ["HHHH"]); gr.stamp(3, 1, ["_H"]); gr.stamp(12, 1, ["H_"])
    for y in range(17, 24):           # long skirt (static) widening towards the hem
        w = 0 if y < 19 else 1 if y < 22 else 2
        for x in range(4 - w, 12 + w): gr.put(x, y, 'K')
    gr.stamp(0, 12, [".Y.", "YYY"][:0] or [""]);
    # cane held by the front hand
    gr.stamp(0, 13, ["YY"]); gr.stamp(0, 14, ["Y"]); gr.stamp(0, 15, ["Y"]); gr.stamp(0, 16, ["Y"])
    for y in range(17, 26): gr.put(0, y, 'Y')
    gr.stamp(12, 15, ["XXX", "XXX", "_XX"][:3])          # handbag on the back arm
    spec = {**BASE_SPEC, **S('sk1'), 'H': ('gry', 2), 'T': ('pnk', 3), 'A': ('pnk', 3), 'K': ('pur', 3), 'B': ('purS' if False else 'pur', 2), 'O': ('wod', 2), 'X': ('wod', 2), 'Y': ('wod', 1)}
    return gr, spec, (19, 25), 24
def jogger():
    gr = Grid()
    gr.stamp(3, 3, ["CCCCCCCCCC"]); gr.stamp(13, 3, ["H", "HH", "HH", ".H", ".H"])   # headband + ponytail
    gr.recolor('A', 'g', 11, 14)
    gr.recolor('B', 'g', 21, 24)                           # shorts: bare lower legs
    gr.stamp(12, 15, ["Y", "Y"]) if False else None
    spec = {**BASE_SPEC, **S('sk2'), 'H': ('hbld', 2), 'C': ('red', 2), 'T': ('grn', 3), 'B': ('dgy', 2), 'O': ('org', 2), 'Y': ('sky', 2)}
    return gr, spec, (19, 25), 24
def office():
    gr = Grid()
    gr.stamp(4, 1, ["HHHHHHH"]); gr.stamp(3, 2, ["HHHHHHHHH"]); gr.stamp(5, 4, ["H"] )
    gr.stamp(6, 10, ["WW"]); gr.stamp(6, 11, ["XW"]); gr.stamp(6, 12, ["XX"]); gr.stamp(6, 13, ["XX"]); gr.stamp(6, 14, ["X"][:1])
    gr.stamp(12, 17, ["ZZZZZ", "Z...Z", "YYYYY", "YYYYY", "YYYYY"][:0] or ["_"])
    gr.stamp(12, 17, [".ii.", "i..i", "YYYY", "YYYY", "YYYY"])      # briefcase
    spec = {**BASE_SPEC, **S('sk1'), 'H': ('hbrn', 2), 'T': ('navy', 3), 'A': ('navy', 3), 'B': ('navy', 2), 'O': ('dgy', 1), 'X': ('red', 2), 'W': ('white', 1), 'Y': ('wod', 2), 'i': ('ink', 1)}
    return gr, spec, (19, 25), 24
def tourist():
    gr = Grid()
    gr.stamp(4, 0, ["CCCCCCCC"]); gr.stamp(4, 1, ["CCCCCCCC"]); gr.stamp(3, 2, ["CCCCCCCCCC"])
    gr.stamp(0, 3, ["CCCCCCCCCCCCCCCC"])
    gr.stamp(3, 4, ["H"]); gr.stamp(12, 4, ["H"])
    gr.recolor('A', 'g', 11, 14); gr.recolor('B', 'g', 21, 24)
    gr.stamp(6, 6, ["i"]) if False else None
    for x in range(4, 11): gr.put(x, 6, 'i')                   # sunglasses band
    gr.stamp(9, 11, ["Y"]); gr.stamp(10, 13, ["Y"]); gr.stamp(8, 14, ["Y"])   # shirt print
    gr.stamp(6, 11, ["_"][:0] or [""]); gr.stamp(5, 12, ["XXX"]); gr.stamp(5, 13, ["XWX"])    # camera on a strap
    spec = {**BASE_SPEC, **S('sk2'), 'H': ('hblk', 2), 'C': ('snd', 3), 'T': ('tea', 3), 'B': ('snd', 2), 'O': ('wod', 2), 'Y': ('pnk', 1), 'X': ('dgy', 2), 'W': ('white', 1), 'i': ('ink', 1)}
    return gr, spec, (19, 25), 24
def shopper():
    gr = Grid()
    for y in range(4, 13): gr.put(3, y, 'H'); gr.put(12, y, 'H')           # long hair
    gr.stamp(2, 9, ["H"]); gr.stamp(13, 9, ["H"])
    gr.stamp(-1, 17, ["XXXXX", "XXXXX", "XXXXX", "XXXXX", "XXXXX"]); gr.stamp(0, 16, ["X"]); gr.stamp(2, 16, ["Y"][:0] or ["."])  # bag (front hand)
    gr.stamp(12, 17, ["YYYYY", "YYYYY", "YYYYY", "YYYYY", "YYYYY"]); gr.stamp(14, 16, ["Y"])                                 # bag (back hand)
    gr.recolor('A', 'g', 11, 14)
    spec = {**BASE_SPEC, **S('sk2'), 'H': ('hbrn', 2), 'T': ('pnk', 3), 'B': ('blu', 2), 'O': ('white', 2), 'X': ('lem', 2), 'Y': ('tea', 2)}
    return gr, spec, (19, 25), 24
def surfer():
    gr = Grid()
    gr.stamp(5, 0, ["H.HH.H"]); gr.stamp(4, 1, ["HHHHHHHH"])
    gr.recolor('A', 'g', 11, 14); gr.recolor('B', 'g', 21, 24); gr.recolor('O', 'g', 24, 25)
    brd = [".ZZZ.", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", "ZZXZZ", ".ZZZ."]
    gr.stamp(13, 2, brd)                                          # board stands behind the back arm
    gr.stamp(12, 11, ["AA"]); gr.stamp(12, 12, ["AA"]); gr.stamp(12, 13, ["gg"]); gr.stamp(13, 14, ["g"])
    spec = {**BASE_SPEC, **S('sk3'), 'H': ('hbld', 2), 'T': ('blu', 3), 'B': ('org', 2), 'Z': ('lem', 2), 'X': ('red', 2)}
    return gr, spec, (19, 25), 24
def fan():
    gr = Grid()
    gr.stamp(4, 0, ["CCCCCCCC"]); gr.stamp(3, 1, ["CCCCCCCCCC"]); gr.stamp(1, 2, ["CCCCCCCCCCCC"][:5] + ["CCC"][:0])    # cap with a brim to the front
    gr.stamp(3, 3, ["H"])
    for x in range(4, 12): gr.put(x, 10, 'X' if x % 2 == 0 else 'W')                                           # scarf
    gr.stamp(9, 11, ["XW"]); gr.stamp(9, 12, ["XW"])
    for y in range(11, 17): gr.put(12, y, '.'); gr.put(13, y, '.')
    gr.stamp(12, 11, ["AA"]); gr.stamp(13, 9, ["AA", "AA"]); gr.stamp(13, 7, ["gg", "gg"])                      # raised arm
    for y in range(-3, 8): gr.put(15, y, 'Y')
    gr.stamp(16, -3, ["ZZZZZ", "ZZZZZ", "ZZZZ.", "ZZZ..", "ZZ..."])
    spec = {**BASE_SPEC, **S('sk1'), 'H': ('hbrn', 2), 'C': ('red', 2), 'T': ('red', 3), 'A': ('red', 3), 'B': ('dgy', 2), 'O': ('white', 2), 'X': ('blu', 2), 'Z': ('lem', 2), 'Y': ('wod', 1), 'W': ('white', 1)}
    return gr, spec, (19, 25), 24


def vendor(cap='lem', shirt='lem', skin='sk1', hair='hbrn'):
    gr = Grid()
    gr.stamp(4, 0, ["CCCCCCCC"]); gr.stamp(3, 1, ["CCCCCCCCCC"]); gr.stamp(0, 2, ["CCCCCCCCCCCC"][:6])   # cap, brim to the front
    gr.stamp(3, 3, ["H"]); gr.stamp(12, 3, ["H"])
    gr.stamp(5, 11, ["WWWWWW"]); gr.stamp(5, 12, ["WWWWWW"]); gr.stamp(5, 13, ["WWWWWW"])         # apron
    spec = {**BASE_SPEC, **S(skin), 'H': (hair, 2), 'C': (cap, 2), 'T': (shirt, 3), 'A': (shirt, 3), 'B': ('navy', 2), 'O': ('dgy', 1), 'W': ('white', 2)}
    return gr, spec, (19, 25), 24

PERSONAS = [('kid', kid), ('student', student), ('parent', parent), ('granny', granny), ('jogger', jogger), ('office', office),
            ('tourist', tourist), ('shopper', shopper), ('surfer', surfer), ('fan', fan)]
KINDS = ('stand', 'walkA', 'walkB', 'sip', 'happy', 'grumpy')

def build_all():
    out = {}
    for name, fn in PERSONAS:
        gr, spec, legrows, _ = fn()
        frames = {}
        for k in KINDS:
            p = pose(gr, k, legrows)
            fr = render(p, spec)
            if k == 'sip':                         # recolour the cup: W stays white, l = lemonade
                pass
            frames[k] = fr
        out[name] = (frames, gr, spec, legrows)
    return out

if __name__ == '__main__':
    import sys
    res = build_all()
    ims = []
    for name, (fr, gr, spec, lr) in res.items():
        for k in KINDS: ims.append(fr[k])
    sh = sheet(ims, 6, 6, gap=2)
    sh.save('../previews/_people_dbg.png'); print(sh.size)
