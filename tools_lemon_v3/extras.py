"""small shared props for the screens: place icons, heads, bunting, balloons, price board, event decor"""
import sys; sys.path.insert(0, '.')
import numpy as np
from pxlib import *
import icons, people, stands, places, scene

def place_icon(i):    # art order: 0 school, 1 park, 2 office, 3 beach, 4 mall, 5 stadium  -> 18x18 badge icons
    def f(g):
        if i == 0:
            shape(g, 'brk', lambda t, c: t.rect(2, 8, 15, 15, c)); shape(g, 'brk', lambda t, c: t.rect(7, 3, 10, 8, c))
            g.rect(7, 2, 10, 2, IDX['brkS']); g.rect(8, 11, 9, 15, IDX['wod']); g.px(8, 4, IDX['white']); g.px(9, 4, IDX['white']); g.rect(4, 10, 5, 11, IDX['sky']); g.rect(12, 10, 13, 11, IDX['sky'])
            g.vline(1, 2, 8, IDX['gry']); g.rect(2, 2, 3, 3, IDX['red'])
        elif i == 1:
            shape(g, 'grn', lambda t, c: t.ell(8.5, 6, 6.5, 5.5, c)); g.rect(8, 10, 9, 16, IDX['wod']); g.rect(9, 10, 9, 16, IDX['wodS']); g.px(5, 4, IDX['grnH']); g.px(6, 4, IDX['grnH'])
        elif i == 2:
            shape(g, 'gry', lambda t, c: t.rect(4, 1, 13, 16, c))
            for y in (3, 6, 9, 12):
                for x in (6, 9, 12 - 1): g.px(x, y, IDX['sky'] if (x + y) % 3 else IDX['lem'])
            g.rect(8, 14, 9, 16, IDX['dgy'])
        elif i == 3:
            shape(g, 'red', lambda t, c: t.poly([(1, 7), (8, 1), (16, 7)], c)); g.vline(8, 7, 16, IDX['wod']); g.rect(1, 6, 16, 6, IDX['redS'])
            g.rect(5, 3, 6, 6, IDX['white']); g.rect(11, 4, 12, 6, IDX['white'])
            g.rect(0, 14, 17, 16, IDX['sky']); g.rect(0, 14, 17, 14, IDX['skyH']); g.rect(0, 16, 17, 16, IDX['skyS'])
        elif i == 4:
            shape(g, 'tea', lambda t, c: t.rect(3, 6, 14, 16, c)); g.rect(6, 2, 6, 6, IDX['ink']); g.rect(11, 2, 11, 6, IDX['ink']); g.rect(6, 2, 11, 2, IDX['ink'])
            g.rect(7, 9, 10, 12, IDX['lem']); g.rect(7, 9, 10, 9, IDX['lemH'])
        else:
            shape(g, 'gry', lambda t, c: t.rect(2, 7, 15, 15, c)); g.rect(1, 5, 16, 7, IDX['red']); g.rect(1, 5, 16, 5, IDX['redH'])
            for x in (4, 7, 10, 13): g.vline(x, 9, 13, IDX['gryS'])
            g.rect(7, 12, 10, 15, IDX['ink']); g.vline(2, 0, 5, IDX['dgy']); g.rect(1, 0, 3, 1, IDX['lemH']); g.vline(15, 0, 5, IDX['dgy']); g.rect(14, 0, 16, 1, IDX['lemH'])
    return obj(18, 18, f)

def head(name, pose='happy', h=15):
    fr = people.build_all()[name][0][pose] if not hasattr(head, 'c') else head.c[name][0][pose]
    ys = np.where(fr.a.any(axis=1))[0]; y0 = int(ys[0])
    x0 = max(0, people.OX - 1); sub = G(18, h, fr.a[y0:y0 + h, x0:x0 + 18].copy()); t, _, _ = sub.trim(); return t
head.c = scene.PERS

def balloon(c='red'):
    def f(g):
        shape(g, c, lambda t, cc: t.ell(3.5, 4, 3.4, 4.2, cc)); g.px(3, 8, IDX[c + 'S']); g.px(4, 8, IDX[c + 'S'])
    b = obj(8, 10, f); b.vline(4, b.h, b.h + 14, IDX['gryS']) if False else None
    out = G(10, 28); out.blit(b, 0, 0); out.vline(4, 11, 26, IDX['ink2']); return out

def bunting(g, x0, x1, y, sag=5, cols=('red', 'lem', 'blu', 'grn', 'pnk')):
    n = 0
    for x in range(x0, x1 + 1):
        t = (x - x0) / max(1, x1 - x0); yy = y + int(round(sag * 4 * t * (1 - t))); g.px(x, yy, IDX['ink2'])
        if (x - x0) % 8 == 4:
            c = cols[n % len(cols)]; n += 1
            for k in range(5):
                for dx in range(-(2 - k // 2 if k < 5 else 0), (2 - k // 2) + 1):
                    if abs(dx) <= 2 - k // 2 + (0): g.px(x + dx, yy + 1 + k, IDX[c] if k < 4 else IDX[c + 'S'])

def price_board(txt):
    n = text35(txt, IDX['white'], shadow=None)
    b = G(n.w + 4, n.h + 4); b.rect(0, 0, b.w - 1, b.h - 1, IDX['dgr']); b.rect(0, 0, b.w - 1, 0, IDX['wod']); b.rect(0, b.h - 1, b.w - 1, b.h - 1, IDX['wodS'])
    b.blit(n, 2, 2)
    o = outline(b, 1); leg = G(o.w, o.h + 3); leg.blit(o, 0, 0); leg.vline(3, o.h, o.h + 2, IDX['wodS']); leg.vline(o.w - 4, o.h, o.h + 2, IDX['wodS']); return leg

def coin_pop(g, x, y, fr, amount=None):
    g.blit(icons.coin_spin(fr % 4), x, y)
    if amount: g.blit(text35(amount, IDX['lem'], shadow=IDX['ink']), x + 12, y + 2)

# ---------- mini icons (8-10 art px) for buttons and the HUD ----------
def mini(name):
    def f(g):
        if name == 'lemon':
            shape(g, 'lem', lambda t, c: (t.ell(4.5, 4.5, 4.5, 3.4, c), t.px(0, 4, c), t.px(9, 4, c))); g.rect(8, 1, 9, 2, IDX['grn'])
        elif name == 'sugar':
            shape(g, 'white', lambda t, c: t.rect(1, 1, 7, 7, c)); g.px(3, 4, IDX['gry']); g.px(5, 5, IDX['gry'])
        elif name == 'ice':
            shape(g, 'sky', lambda t, c: t.rect(1, 1, 7, 7, c)); g.rect(2, 2, 3, 3, IDX['skyH'])
        elif name == 'cup':
            shape(g, 'white', lambda t, c: t.poly([(1, 2), (7, 2), (6, 8), (2, 8)], c)); g.rect(2, 4, 6, 7, IDX['lem']); g.px(5, 0, IDX['red']); g.vline(5, 0, 3, IDX['red'])
        elif name == 'bag':
            shape(g, 'tea', lambda t, c: t.rect(1, 3, 8, 8, c)); g.rect(3, 1, 3, 3, IDX['ink2']); g.rect(6, 1, 6, 3, IDX['ink2']); g.rect(3, 1, 6, 1, IDX['ink2']); g.rect(4, 5, 5, 6, IDX['lem'])
        elif name == 'clip':
            shape(g, 'wod', lambda t, c: t.rect(1, 1, 7, 9, c)); g.rect(2, 3, 6, 8, IDX['white']); g.hline(3, 5, 5, IDX['gry']); g.hline(3, 5, 7, IDX['gry']); g.rect(3, 0, 5, 1, IDX['gry'])
        elif name == 'star':
            shape(g, 'lem', lambda t, c: t.poly([(5, 0), (6, 3), (9, 3), (7, 5), (8, 9), (5, 7), (2, 9), (3, 5), (1, 3), (4, 3)], c))
        elif name == 'coin':
            shape(g, 'lem', lambda t, c: t.ell(4.5, 4.5, 4, 4, c)); g.rect(4, 2, 5, 7, IDX['lemS'])
        elif name == 'gear':
            shape(g, 'gry', lambda t, c: (t.ell(6.5, 6.5, 4.5, 4.5, c), t.rect(5, 0, 7, 12, c), t.rect(0, 5, 12, 7, c), t.rect(2, 2, 10, 10, c)))
            g.ell(6.5, 6.5, 2.2, 2.2, IDX['ink2'])
        elif name == 'heart':
            rows = [".RR.RR.", "RRRRRRR", "RRRRRRR", ".RRRRR.", "..RRR..", "...R..."]
            def d(t, c):
                for j, r in enumerate(rows):
                    for i, ch in enumerate(r):
                        if ch == 'R': t.px(i, j, c)
            shape(g, 'red', d)
        elif name == 'q':
            g.blit(text35('?', IDX['ink']), 3, 2)
    sz = {'lemon': (10, 8), 'sugar': (9, 9), 'ice': (9, 9), 'cup': (9, 10), 'bag': (10, 10), 'clip': (9, 11), 'star': (11, 10), 'coin': (9, 9), 'gear': (13, 13), 'heart': (9, 8), 'q': (9, 9)}[name]
    return obj(sz[0], sz[1], f)
