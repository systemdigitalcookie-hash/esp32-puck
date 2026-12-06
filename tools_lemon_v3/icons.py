"""Icons, FX, weather props.  All drawn with the shared helpers; every asset is outlined by the one outline rule."""
from pxlib import *
import numpy as np

def coin(w=10):
    def f(g):
        shape(g, 'lem', lambda t, c: t.ell(4.5, 4.5, 4, 4, c))
        g.rect(4, 2, 5, 7, IDX['lemS']); g.rect(3, 3, 3, 3, IDX['lemH'])
    return obj(10, 10, f)
def coin_spin(f):   # 0 full, 1 narrow, 2 edge, 3 narrow
    wd = (4, 2, 0, 2)[f]
    def d(g):
        shape(g, 'lem', lambda t, c: t.ell(4.5, 4.5, wd + .5, 4, c))
        if wd >= 2: g.rect(4, 2, 5, 7, IDX['lemS'])
        elif wd == 0: g.rect(4, 1, 5, 8, IDX['lemS'])
    return obj(10, 10, d)
def lemon():
    def f(g):
        shape(g, 'lem', lambda t, c: (t.ell(6, 6, 5.5, 4, c), t.px(0, 6, c), t.px(11, 6, c), t.px(1, 5, c), t.px(10, 7, c)))
        g.px(1, 4, IDX['lemH']); g.rect(10, 3, 11, 4, IDX['grn']); g.px(9, 4, IDX['grnS'])
    return obj(13, 12, f)
def sugar():
    def f(g):
        g.rect(2, 3, 9, 9, IDX['white']); g.rect(2, 3, 9, 4, IDX['gryH']); g.rect(8, 5, 9, 9, IDX['gry']); g.rect(2, 9, 9, 9, IDX['gry'])
        g.px(4, 6, IDX['gry']); g.px(6, 7, IDX['gry'])
    return obj(12, 12, f)
def ice():
    def f(g):
        shape(g, 'sky', lambda t, c: t.rect(2, 3, 9, 10, c))
        g.rect(3, 4, 4, 6, IDX['skyH']); g.px(8, 9, IDX['skyS']); g.px(7, 8, IDX['skyS'])
    return obj(12, 13, f)
def cup(fill=1.0, straw=True):
    def f(g):
        g.poly([(2, 3), (9, 3), (8, 12), (3, 12)], IDX['white'])
        g.rect(8, 4, 8, 11, IDX['gryH']); g.rect(2, 3, 9, 3, IDX['gryH'])
        top = 4 + int(round((1 - fill) * 7))
        for y in range(top, 12):
            for x in range(3, 9):
                if g.get(x, y): g.px(x, y, IDX['lem'] if x < 7 else IDX['lemS'])
        if fill >= 0.99: g.rect(3, 4, 3, 6, IDX['lemH'])
        if straw: g.vline(7, 0, 4, IDX['red']); g.px(6, 0, IDX['red'])
    return obj(12, 14, f)
def sun(size=28, glow=True):
    def f(g):
        c = size // 2
        for a in range(8):
            import math
            dx, dy = round(math.cos(a * math.pi / 4)), round(math.sin(a * math.pi / 4))
            r0, r1 = c * 0.62, c * 0.95
            for k in range(int(r0), int(r1)): g.px(int(c + dx * k), int(c + dy * k), IDX['org'])
            g.px(int(c + dx * (c * .95)), int(c + dy * (c * .95)), IDX['org'])
        shape(g, 'lem', lambda t, cc: t.ell(c - .5, c - .5, c * .55, c * .55, cc))
    return obj(size, size, f, ol=False)
def cloud(w=28, h=12, tone='gryH'):
    def f(g):
        shape(g, ('white' and (IDX['white'], IDX['gryH'], IDX['gry'])), lambda t, c: (t.ell(w * .3, h * .62, w * .22, h * .3, c), t.ell(w * .55, h * .45, w * .26, h * .42, c), t.ell(w * .75, h * .65, w * .2, h * .27, c), t.rect(int(w * .2), int(h * .65), int(w * .85), int(h * .9), c)))
    return obj(w, h, f)
def cloud_dark(w=28, h=12):
    def f(g):
        shape(g, (IDX['gry'], IDX['gryS'], IDX['dgy']), lambda t, c: (t.ell(w * .3, h * .62, w * .22, h * .3, c), t.ell(w * .55, h * .45, w * .26, h * .42, c), t.ell(w * .75, h * .65, w * .2, h * .27, c), t.rect(int(w * .2), int(h * .65), int(w * .85), int(h * .9), c)))
    return obj(w, h, f)
def drop():
    g = G(2, 4); g.a[:] = IDX['bluH']; g.a[2:, :] = IDX['skyH']; return g
def thermo():
    def f(g):
        g.rect(3, 0, 5, 8, IDX['white']); g.ell(4, 10, 3, 3, IDX['red']); g.rect(4, 3, 4, 9, IDX['red']); g.px(3, 1, IDX['gryH'])
    return obj(9, 14, f)
def star(c='lem'):
    def f(g):
        shape(g, c, lambda t, cc: t.poly([(5, 0), (6, 3), (10, 4), (7, 6), (8, 10), (5, 8), (2, 10), (3, 6), (0, 4), (4, 3)], cc))
    return obj(11, 11, f)
def heart():
    def f(g):
        shape(g, 'red', lambda t, c: (t.ell(2.5, 2.5, 2.3, 2.3, c), t.ell(6.5, 2.5, 2.3, 2.3, c), t.poly([(0, 3), (9, 3), (5, 9)], c)))
    return obj(10, 10, f)
def face(kind):
    def f(g):
        shape(g, 'lem' if kind != 'grumpy' else 'org', lambda t, c: t.ell(5, 5, 5, 5, c))
        g.px(3, 4, IDX['ink']); g.px(3, 3, IDX['ink']); g.px(7, 4, IDX['ink']); g.px(7, 3, IDX['ink'])
        if kind == 'happy': g.hline(3, 7, 7, IDX['ink']); g.px(2, 6, IDX['ink']); g.px(8, 6, IDX['ink'])
        else: g.hline(3, 7, 7, IDX['ink']); g.px(2, 8, IDX['ink']); g.px(8, 8, IDX['ink']); g.px(3, 2, IDX['ink']); g.px(7, 2, IDX['ink'])
    return obj(11, 11, f)
def clipboard():
    def f(g):
        g.rect(1, 1, 9, 12, IDX['wod']); g.rect(2, 3, 8, 11, IDX['white']); g.rect(3, 0, 7, 2, IDX['gry'])
        for y in (5, 7, 9): g.hline(3, 7, y, IDX['gry'])
        g.px(3, 5, IDX['grn']); g.px(4, 6, IDX['grn'])
    return obj(11, 14, f)
def flag(c='red'):
    def f(g):
        g.vline(1, 0, 11, IDX['wod']); shape(g, c, lambda t, cc: t.poly([(2, 0), (9, 2), (2, 5)], cc))
    return obj(11, 13, f)
def confetti():
    g = G(13, 12); r = np.random.RandomState(4)
    cols = [IDX[n] for n in ('red', 'lem', 'blu', 'grn', 'pnk', 'org')]
    for i in range(14): g.px(r.randint(0, 13), r.randint(0, 12), cols[i % 6]); g.px(r.randint(0, 12), r.randint(0, 11), cols[i % 6])
    return g
def bag():
    def f(g):
        g.rect(1, 3, 9, 10, IDX['grn']); g.rect(1, 3, 9, 3, IDX['grnH']); g.rect(8, 4, 9, 10, IDX['grnS']); g.rect(3, 0, 3, 2, IDX['ink2']); g.rect(7, 0, 7, 2, IDX['ink2']); g.hline(3, 7, 0, IDX['ink2'])
        g.rect(4, 6, 6, 8, IDX['lem'])
    return obj(11, 12, f)
def lock():
    def f(g):
        g.rect(1, 4, 8, 9, IDX['gry']); g.rect(1, 4, 8, 4, IDX['gryH']); g.rect(2, 1, 2, 4, IDX['gryS']); g.rect(7, 1, 7, 4, IDX['gryS']); g.hline(2, 7, 0, IDX['gryS']); g.px(4, 6, IDX['ink']); g.px(5, 6, IDX['ink']); g.px(4, 7, IDX['ink']); g.px(5, 7, IDX['ink'])
    return obj(10, 11, f)
def check():
    def f(g): shape(g, 'grn', lambda t, c: (t.line(1, 5, 3, 8, c), t.line(3, 8, 9, 1, c), t.line(1, 4, 3, 7, c), t.line(3, 7, 9, 0, c)))
    return obj(11, 11, f)
def truck():
    def f(g):
        g.rect(0, 2, 8, 9, IDX['white']); g.rect(0, 2, 8, 2, IDX['gryH']); g.rect(9, 5, 14, 9, IDX['lem']); g.rect(9, 5, 14, 5, IDX['lemH']); g.rect(11, 6, 13, 7, IDX['sky'])
        g.rect(2, 4, 6, 6, IDX['lem']); g.ell(3, 10, 1.6, 1.6, IDX['ink']); g.ell(11, 10, 1.6, 1.6, IDX['ink'])
    return obj(15, 12, f)
def pitcher(tilt=0):
    def f(g):
        g.poly([(2, 2), (11, 2), (10, 17), (3, 17)], IDX['sky']); g.rect(3, 6, 10, 17, IDX['lem']); g.rect(3, 6, 10, 6, IDX['lemH'])
        g.rect(3, 3, 4, 14, IDX['skyH']); g.rect(10, 4, 11, 16, IDX['skyS']); g.vline(12, 4, 12, IDX['gryH'])
        g.px(12, 3, IDX['gryH']); g.px(13, 5, IDX['gryH']); g.px(13, 11, IDX['gryH']); g.px(12, 13, IDX['gryH'])
    return obj(15, 19, f)
def glass(level):   # 0..4
    def f(g):
        g.poly([(1, 1), (7, 1), (6, 10), (2, 10)], IDX['skyH']); g.rect(6, 2, 6, 9, IDX['sky'])
        top = 10 - level * 2
        for y in range(top, 10):
            for x in range(2, 7):
                if g.get(x, y): g.px(x, y, IDX['lem'] if x < 6 else IDX['lemS'])
        if level: g.hline(2, 6, top, IDX['lemH'])
    return obj(9, 12, f)
def pour_stream(l):
    g = G(3, l); g.vline(1, 0, l - 1, IDX['lem']); g.vline(0, 0, l - 1, IDX['lemH']); g.vline(2, 0, l - 1, IDX['lemS']); return g
def sparkle(n=0):
    g = G(7, 7); g.px(3, 3, IDX['white'])
    if n: g.hline(1, 5, 3, IDX['lemH']); g.vline(3, 1, 5, IDX['lemH']); g.px(3, 3, IDX['white'])
    return g
def puddle(w=14):
    g = G(w, 4)
    g.hline(2, w - 3, 1, IDX['sky']); g.hline(0, w - 1, 2, IDX['sky']); g.hline(2, w - 3, 3, IDX['skyS']); g.px(4, 2, IDX['skyH']); g.px(5, 2, IDX['skyH'])
    return g
def bubble(kind):
    """speech bubble with an icon: 'coin','heart','grumpy','price','late','wait'"""
    def f(g):
        g.rect(1, 0, 12, 9, IDX['white']); g.rect(0, 1, 13, 8, IDX['white']); g.px(4, 10, IDX['white']); g.px(3, 11, IDX['white']); g.px(5, 10, IDX['white'])
        g.rect(0, 8, 13, 8, IDX['gryH']); g.rect(1, 9, 12, 9, IDX['gryH'])
    b = obj(14, 12, f)
    return b

def pitcher_s():
    def f(g):
        g.poly([(1, 1), (7, 1), (6, 11), (2, 11)], IDX['sky']); g.rect(2, 4, 6, 11, IDX['lem']); g.rect(2, 4, 6, 4, IDX['lemH'])
        g.rect(2, 2, 2, 9, IDX['skyH']); g.rect(6, 3, 6, 10, IDX['skyS']); g.px(8, 3, IDX['gryH']); g.px(9, 5, IDX['gryH']); g.px(9, 8, IDX['gryH']); g.px(8, 10, IDX['gryH'])
    return obj(11, 13, f)
