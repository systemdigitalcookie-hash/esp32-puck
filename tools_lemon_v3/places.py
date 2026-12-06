"""Six location backdrops (180 px wide logical, sky transparent, bottom edge = the curb line) + 16x16 ground tiles.
Built from shared parts (building, window grid, tree, lamp, ...) with the same palette / outline / shading rules as the sprites."""
from pxlib import *
from icons import *
from stands import awning, sign
import numpy as np

BW, BH = 180, 62
def tree(r=9, trunk=7, c='grn'):
    def f(g):
        g.rect(r - 1, 2 * r - 2, r, 2 * r - 2 + trunk, IDX['wod']); g.rect(r, 2 * r - 2, r, 2 * r - 2 + trunk, IDX['wodS'])
        shape(g, c, lambda t, cc: (t.ell(r - .5, r - .5, r, r - 1, cc), t.ell(r - 5, r + 1, r * .6, r * .55, cc), t.ell(r + 4, r + 1, r * .6, r * .55, cc)))
        g.px(r - 4, r - 4, IDX['grnH']); g.px(r - 3, r - 4, IDX['grnH'])
    return obj(2 * r + 4, 2 * r + trunk, f)
def palm():
    def f(g):
        for y in range(8, 36): g.px(10 + int(round(math.sin(y / 9.0) * 1.2)), y, IDX['wod'] if y % 3 else IDX['wodS']); g.px(11 + int(round(math.sin(y / 9.0) * 1.2)), y, IDX['wodS'])
        for a, (dx, dy) in enumerate([(-9, 2), (-6, -2), (-2, -4), (3, -3), (7, 0), (9, 5), (-8, 7), (7, 8)]):
            x0, y0 = 10, 8
            n = max(abs(dx), abs(dy)) + 1
            for k in range(n * 2):
                t = k / (n * 2 - 1); x = x0 + dx * t * 1.1; y = y0 + dy * t + (t * t * 4)
                g.px(int(x), int(y), IDX['grn']); g.px(int(x), int(y) + 1, IDX['grnS'] if k % 2 else IDX['grn'])
        g.ell(10, 9, 1.5, 1.5, IDX['wodS'])
    return obj(22, 38, f)
import math
def lamp(h=26, c='dgy'):
    def f(g):
        g.vline(2, 4, h - 1, IDX['dgy']); g.rect(0, h - 2, 4, h - 1, IDX['gryS']); g.rect(0, 0, 4, 3, IDX['gryH']); g.rect(1, 1, 3, 2, IDX['lemH'])
    return obj(5, h, f)
def windows(g, x0, y0, cols, rows, cw, ch, gx, gy, lit=0.0, seed=0):
    r = np.random.RandomState(seed)
    for j in range(rows):
        for i in range(cols):
            x, y = x0 + i * (cw + gx), y0 + j * (ch + gy)
            g.rect(x, y, x + cw - 1, y + ch - 1, IDX['skyS']); g.rect(x, y, x + cw - 1, y, IDX['skyH'])
            if r.rand() < lit: g.rect(x, y, x + cw - 1, y + ch - 1, IDX['lemH'])
def building(w, h, ramp, cols, rows, cw=4, ch=5, gx=3, gy=3, roof=None, door=False, lit=0.0, seed=1):
    def f(g):
        shape(g, ramp, lambda t, c: t.rect(0, 0, w - 1, h - 1, c))
        windows(g, 3, 4, cols, rows, cw, ch, gx, gy, lit, seed)
        if roof: g.rect(0, 0, w - 1, 1, IDX[roof])
        if door:
            dx = w // 2 - 3; g.rect(dx, h - 9, dx + 5, h - 1, IDX['wod']); g.rect(dx, h - 9, dx + 5, h - 9, IDX['wodH']); g.rect(dx + 5, h - 8, dx + 5, h - 1, IDX['wodS']); g.px(dx + 4, h - 4, IDX['lem'])
    return obj(w, h, f)
def bench():
    def f(g):
        g.rect(0, 0, 11, 1, IDX['wod']); g.rect(0, 3, 11, 4, IDX['wod']); g.rect(0, 5, 0, 8, IDX['dgy']); g.rect(11, 5, 11, 8, IDX['dgy']); g.rect(0, 1, 11, 1, IDX['wodH'])
    return obj(12, 9, f)
def bush(w=14, h=7, c='grn'):
    def f(g): shape(g, c, lambda t, cc: (t.ell(w * .3, h * .55, w * .3, h * .45, cc), t.ell(w * .65, h * .5, w * .35, h * .5, cc), t.rect(2, h // 2, w - 3, h - 1, cc)))
    return obj(w, h, f)
def planter(w=12, fl='pnk'):
    def f(g):
        g.rect(0, 3, w - 1, 7, IDX['brk']); g.rect(0, 3, w - 1, 3, IDX['brkH']); g.rect(w - 1, 4, w - 1, 7, IDX['brkS'])
        for x in range(1, w - 1, 2): g.px(x, 2, IDX['grn']); g.px(x, 1, IDX[fl] if x % 4 == 1 else IDX['lem'])
    return obj(w, 8, f)
def fence(w):
    def f(g):
        for x in range(0, w, 3): g.rect(x, 1, x + 1, 8, IDX['gryH']); g.px(x, 0, IDX['gryH'])
        g.hline(0, w - 1, 3, IDX['gry']); g.hline(0, w - 1, 7, IDX['gry'])
    return obj(w, 9, f)
def flagpole(h=40, c='red'):
    def f(g):
        g.vline(1, 0, h - 1, IDX['gryH']); shape(g, c, lambda t, cc: t.rect(2, 2, 10, 7, cc)); g.px(0, 0, IDX['lem'])
    return obj(12, h, f)
def floodlight(h=44):
    def f(g):
        g.vline(3, 8, h - 1, IDX['gry']); g.vline(4, 8, h - 1, IDX['gryS']); g.rect(0, 0, 7, 7, IDX['gryS'])
        for y in (1, 4):
            for x in (1, 4): g.rect(x, y, x + 1, y + 1, IDX['lemH'])
    return obj(8, h, f)

def sea(w, h):
    g = G(w, h)
    for y in range(h):
        c = IDX['blu'] if y < h * .3 else IDX['bluH'] if y < h * .55 else IDX['sky']
        for x in range(w): g.px(x, y, c)
    for y in range(2, h, 4):
        for x in range((y * 3) % 6, w, 8): g.px(x, y, IDX['skyH']); g.px(x + 1, y, IDX['skyH'])
    return g

def curb(g, y, col='gry'):
    g.hline(0, g.w - 1, y, IDX[col + 'H'] if col + 'H' in IDX else IDX['gryH']); g.hline(0, g.w - 1, y + 1, IDX[col]); g.hline(0, g.w - 1, y + 2, IDX['gryS'])

def place(i):
    g = G(BW, BH)
    gy = BH - 4               # sidewalk top line
    if i == 0:     # SCHOOL
        for x in (6, 168): pass
        sch = building(84, 40, 'brk', 9, 2, 4, 6, 3, 5, roof='brkS', door=False, seed=3)
        g.blit(sch, 40, BH - 4 - 40)
        g.blit(building(18, 52, 'brk', 2, 3, 4, 6, 2, 3, roof='brkS', seed=4), 66, BH - 4 - 52)           # clock tower
        c = G(11, 11); shape(c, 'white', lambda t, cc: t.ell(5, 5, 5, 5, cc)); c.vline(5, 3, 5, IDX['ink']); c.hline(5, 7, 5, IDX['ink']); g.blit(outline(c, 1), 69, BH - 4 - 49)
        door = rbox_(14, 12, 'wod'); g.blit(door, 75, BH - 4 - 12)
        g.blit(flagpole(44, 'red'), 20, BH - 4 - 44); g.blit(fence(46), 128, BH - 4 - 9); g.blit(tree(8, 8), 6, BH - 4 - 24)
        g.blit(bush(14, 7), 126, BH - 4 - 18)
        g.blit(sign('SCHOOL', 30, 'blu'), 90, BH - 4 - 36)
    elif i == 1:   # PARK
        g.blit(tree(11, 9), 6, BH - 4 - 31); g.blit(tree(13, 8, 'grn'), 142, BH - 4 - 34); g.blit(tree(9, 7), 120, BH - 4 - 25)
        g.blit(tree(8, 7), 28, BH - 4 - 22); g.blit(bush(18, 8), 52, BH - 4 - 10); g.blit(bush(16, 8, 'grn'), 100, BH - 4 - 10)
        g.blit(lamp(30), 78, BH - 4 - 30); g.blit(bench(), 62, BH - 4 - 9); g.blit(bench(), 94, BH - 4 - 9)
        g.blit(sign('PARK', 22, 'wod'), 8, BH - 4 - 9)
    elif i == 2:   # OFFICE
        g.blit(building(30, 58, 'gry', 4, 8, 3, 4, 2, 3, roof='gryS', lit=.12, seed=5), 4, BH - 4 - 58)
        g.blit(building(38, 46, 'blu', 5, 6, 3, 4, 2, 3, roof='bluS', lit=.1, seed=6), 36, BH - 4 - 46)
        g.blit(building(44, 60, 'sky', 6, 8, 3, 4, 2, 3, roof='skyS', lit=.1, seed=7), 76, BH - 4 - 60)
        g.blit(building(30, 42, 'gry', 4, 5, 3, 4, 2, 3, roof='gryS', lit=.15, seed=8), 124, BH - 4 - 42)
        lob = rbox_(34, 14, 'dgy', 2); lob.rect(2, 3, 15, 13, IDX['skyS']); lob.rect(18, 3, 31, 13, IDX['skyS']); lob.vline(16, 3, 13, IDX['gryS']); lob.rect(2, 3, 15, 3, IDX['skyH']); lob.rect(18, 3, 31, 3, IDX['skyH'])
        g.blit(lob, 86, BH - 4 - 14)
        g.blit(planter(12, 'pnk'), 70, BH - 4 - 8); g.blit(planter(12, 'lem'), 124, BH - 4 - 8); g.blit(tree(6, 6), 160, BH - 4 - 18)
    elif i == 3:   # BEACH
        g.blit(sea(BW, 22), 0, BH - 4 - 22 - 12)
        g.blit(palm(), 8, BH - 4 - 38); g.blit(palm(), 150, BH - 4 - 36)
        g.blit(umbrella(), 112, BH - 4 - 22); g.blit(lifeguard(), 40, BH - 4 - 34)
        r = G(BW, 6); r.hline(0, BW - 1, 0, IDX['wod']); [r.vline(x, 0, 5, IDX['wodS']) for x in range(2, BW, 12)]; g.blit(r, 0, BH - 4 - 6) if False else None
    elif i == 4:   # MALL
        g.blit(rbox_(150, 44, 'snd', 3), 15, BH - 4 - 44)
        g.blit(awning(150, 6, 'red', 'white', 3, 5), 15, BH - 4 - 44 + 20)
        for x in (28, 56, 104, 134):
            g.blit(rbox_(14, 16, 'sky', 2), x, BH - 4 - 20) if False else None
        ent = rbox_(36, 20, 'dgy', 2); ent.rect(2, 2, 16, 19, IDX['skyS']); ent.rect(19, 2, 33, 19, IDX['skyS']); ent.vline(17, 2, 19, IDX['gryS']); ent.rect(2, 2, 16, 2, IDX['skyH']); ent.rect(19, 2, 33, 2, IDX['skyH'])
        g.blit(ent, 72, BH - 4 - 20)
        for x in (24, 46, 116, 140): g.blit(rbox_(16, 12, 'skyS' if False else 'sky', 2), x, BH - 4 - 18)
        g.blit(sign_big('MALL'), 74, BH - 4 - 38)
        g.blit(planter(12, 'pnk'), 58, BH - 4 - 8); g.blit(planter(12, 'lem'), 112, BH - 4 - 8)
        g.blit(banner('red'), 22, BH - 4 - 44 + 8); g.blit(banner('blu'), 150, BH - 4 - 44 + 8)
    else:          # STADIUM
        g.blit(rbox_(130, 36, 'gry', 3), 25, BH - 4 - 36)
        for x in range(29, 150, 8): g.blit(rbox_(5, 14, 'dgy', 1) if False else G(1, 1), 0, 0); g.rect(x, BH - 4 - 30, x + 3, BH - 4 - 8, IDX['gryS'])
        g.blit(rbox_(130, 5, 'red', 3), 25, BH - 4 - 40)
        g.blit(floodlight(54), 12, BH - 4 - 54); g.blit(floodlight(54), 160, BH - 4 - 54)
        g.blit(scoreboard(), 72, BH - 4 - 36 - 12)
        gate = rbox_(30, 14, 'navy', 1); gate.rect(2, 2, 27, 13, IDX['ink']); g.blit(gate, 75, BH - 4 - 14)
        g.blit(flagpole(34, 'red'), 40, BH - 4 - 34); g.blit(flagpole(34, 'blu'), 130, BH - 4 - 34)
    curb(g, BH - 3)
    return g

def rbox_(w, h, ramp, tones=3):
    def f(g): shape(g, ramp, lambda t, c: t.rect(0, 0, w - 1, h - 1, c), tones)
    return obj(w, h, f)
def sign_big(text):
    t = text35(text, IDX['white'], shadow=IDX['gryS']); b = rbox_(t.w + 6, 11, 'red', 3); b.blit(t, 3, 3); return b
def banner(c):
    def f(g): g.vline(2, 0, 3, IDX['gryS']); shape(g, c, lambda t, cc: t.rect(0, 3, 4, 17, cc)); g.px(2, 16, IDX['white']); g.px(2, 15, IDX['white'])
    return obj(5, 18, f)
def umbrella():
    def f(g):
        g.vline(10, 4, 20, IDX['wodH'])
        for x in range(0, 21):
            h_ = int(round(math.sqrt(max(0, 100 - (x - 10) ** 2)) * .5))
            for y in range(6 - h_, 6): g.px(x, y, IDX['red'] if (x // 3) % 2 == 0 else IDX['white'])
        g.hline(0, 20, 5, IDX['redS'])
    return obj(21, 22, f)
def lifeguard():
    def f(g):
        g.rect(2, 12, 3, 28, IDX['wod']); g.rect(16, 12, 17, 28, IDX['wod']); g.line(3, 20, 16, 28, IDX['wodS']); g.line(16, 20, 3, 28, IDX['wodS'])
        g.rect(0, 11, 19, 12, IDX['white']); g.rect(2, 3, 17, 10, IDX['white']); g.rect(4, 5, 15, 8, IDX['skyS']); g.rect(4, 5, 15, 5, IDX['skyH'])
        shape(g, 'red', lambda t, c: t.poly([(0, 3), (19, 3), (16, 0), (3, 0)], c))
    return obj(20, 30, f)
def scoreboard():
    def f(g):
        g.rect(0, 0, 35, 10, IDX['dgy']); g.rect(1, 1, 34, 9, IDX['navy'])
        t = text35('2 1', IDX['lemH']); g.blit(t, 14, 3); g.px(5, 3, IDX['red']); g.px(30, 3, IDX['blu'])
    return obj(36, 11, f)

# ---------------- ground (16x16 tile + base colour + sidewalk top) ----------------
def ground(i):
    t = G(16, 16); r = np.random.RandomState(i + 7)
    base = {0: 'gry', 1: 'grn', 2: 'gryH', 3: 'snd', 4: 'sndH', 5: 'gry'}[i]
    t.a[:] = IDX[base]
    if i == 0:      # asphalt with aggregate
        for _ in range(14): t.px(r.randint(0, 16), r.randint(0, 16), IDX['gryS'])
        for _ in range(5): t.px(r.randint(0, 16), r.randint(0, 16), IDX['gryH'])
    elif i == 1:    # lawn: tufts
        for _ in range(10): x, y = r.randint(1, 15), r.randint(1, 15); t.px(x, y, IDX['grnS']); t.px(x, y - 1, IDX['grnH'])
    elif i == 2:    # paving 8x8 slabs
        t.hline(0, 15, 0, IDX['gry']); t.hline(0, 15, 8, IDX['gry']); t.vline(0, 0, 15, IDX['gry']); t.vline(8, 0, 15, IDX['gry']) if False else None
        t.vline(0, 0, 7, IDX['gry']); t.vline(8, 8, 15, IDX['gry'])
    elif i == 3:    # sand
        for _ in range(12): t.px(r.randint(0, 16), r.randint(0, 16), IDX['sndS'])
        for _ in range(8): t.px(r.randint(0, 16), r.randint(0, 16), IDX['sndH'])
    elif i == 4:    # mall tile (checker)
        for y in range(16):
            for x in range(16):
                if ((x // 8) + (y // 8)) % 2: t.px(x, y, IDX['white'])
        t.hline(0, 15, 8, IDX['snd']); t.vline(8, 0, 15, IDX['snd'])
    else:           # concrete concourse
        for _ in range(8): t.px(r.randint(0, 16), r.randint(0, 16), IDX['gryS'])
        t.hline(0, 15, 15, IDX['gryH'])
    return t
GROUND_BASE = ['gry', 'grn', 'gryH', 'snd', 'sndH', 'gry']
PLACE_NAMES = ['School', 'Park', 'Office', 'Beach', 'Mall', 'Stadium']
if __name__ == '__main__':
    ims = [place(i) for i in range(6)]
    sheet(ims, 2, 4, gap=3).save('../previews/_places_dbg1.png')
    print([colors_used(i).__len__() for i in ims])
