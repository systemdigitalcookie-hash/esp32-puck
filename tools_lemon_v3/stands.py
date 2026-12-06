"""Stands (4 tiers). Every tier is built from the SAME part functions (planks, awning, post, wheel, props) so they read as one family.
Each tier = back layer (posts, awning, sign) + front layer (counter, props); the vendor sprite is drawn between them."""
from pxlib import *
from icons import *

def rbox(w, h, ramp, tones=3, bevel=True):
    def f(g): shape(g, ramp, lambda t, c: t.rect(0, 0, w - 1, h - 1, c), tones)
    return obj(w, h, f)
def planks(w, h, ramp='wod', every=5):
    b = rbox(w, h, ramp)
    for x in range(every, w - 1, every): b.vline(x + 1, 2, h, IDX[ramp + 'S'])      # +1: outline pad
    return b
def awning(w, h, c1, c2, scallop=3, stripe=4):
    g = G(w, h + scallop)
    for x in range(w):
        col = c1 if (x // stripe) % 2 == 0 else c2
        for y in range(h): g.px(x, y, RAMP[col][1])
        # scalloped hem: each stripe ends in a round tab
        k = x % stripe; tab = scallop if 0 < k < stripe - 1 else scallop - 1
        for y in range(h, h + tab): g.px(x, y, RAMP[col][1])
    m = g.a != 0
    for y in range(g.h):                      # shade: top row light, hem row dark (the one shading rule, per stripe)
        for x in range(g.w):
            if not m[y, x]: continue
            base = g.a[y, x]; nm = next(k for k, v in RAMP.items() if v[1] == base)
            if y == 0: g.a[y, x] = RAMP[nm][0]
            elif y + 1 >= g.h or not m[y + 1, x]: g.a[y, x] = RAMP[nm][2]
    return outline(g, 1)
def post(h, ramp='wod'):
    return rbox(3, h, ramp)
def wheel():
    def f(g):
        g.ell(3.5, 3.5, 3.3, 3.3, IDX['dgy']); g.rect(3, 3, 4, 4, IDX['gry']); g.px(3, 3, IDX['gryH'])
    return obj(8, 8, f)
def sign(text, w, bg='wod', fg=None):
    b = rbox(w, 9, bg); t = text35(text, fg if fg is not None else IDX['white'], shadow=IDX[bg + 'S'])
    b.blit(t, (b.w - t.w) // 2, 2); return b
def glassrow(n):
    return [glass(l) for l in ([4, 2, 4, 3, 4][:n])]
def basket():
    def f(g):
        g.rect(1, 3, 12, 8, IDX['wod']); g.rect(1, 3, 12, 3, IDX['wodH']); g.rect(1, 8, 12, 8, IDX['wodS'])
        for x in (3, 6, 9): g.ell(x + .5, 2, 1.8, 1.6, IDX['lem']); g.px(x, 1, IDX['lemH'])
    return obj(14, 10, f)
def cups_stack():
    def f(g):
        for y in range(0, 7, 2): g.hline(1, 6, y, IDX['white']); g.hline(2, 5, y + 1, IDX['gryH'])
        g.rect(2, 7, 5, 9, IDX['white']); g.px(5, 8, IDX['gry']); g.px(5, 9, IDX['gry'])
    return obj(8, 11, f)
def lights(w, ys=0):
    g = G(w, 4); cols = [IDX['lemH'], IDX['pnkH'], IDX['skyH'], IDX['grnH']]
    for x in range(0, w): g.px(x, 0 + (1 if (x // 3) % 2 else 0) , IDX['ink2'])
    for i, x in enumerate(range(1, w - 1, 6)): g.px(x, 2, cols[i % 4]); g.px(x, 3, cols[i % 4])
    return g

def build(tier):
    """returns (back, front, W, H, counter_top_y) all on the same W x H canvas with the ground at the bottom row"""
    if tier == 0:
        W, H = 44, 46; back = G(W, H); front = G(W, H); gy = H
        can = awning(40, 6, 'red', 'white', 3, 4); pole = rbox(2, 26, 'gry'); back.blit(pole, 21, H - 40); back.blit(can, 2, H - 46)
        body = rbox(32, 14, 'white'); 
        for x in range(2, 32, 6): body.rect(x + 1, 2, x + 2, 14, IDX['lem'])
        front.blit(body, 6, H - 22); front.blit(wheel(), 8, H - 9); front.blit(wheel(), 30, H - 9)
        front.blit(rbox(1, 1, 'wod') if False else G(1, 1), 0, 0); front.rect(0, H - 24, 3, H - 23, IDX['wod']); front.rect(1, H - 23, 6, H - 22, IDX['wodS'])
        front.blit(pitcher_s(), 9, H - 35); front.blit(glass(4), 26, H - 34); front.blit(glass(3), 31, H - 34)
        return back, front, W, H, H - 22
    if tier == 1:
        W, H = 56, 50; back = G(W, H); front = G(W, H)
        for x in (3, 50): back.blit(post(34), x, H - 34)
        back.blit(rbox(48, 22, 'snd', 2), 4, H - 36)                         # back wall behind the vendor
        back.blit(awning(54, 7, 'lem', 'white', 3, 4), 1, H - 44)
        back.blit(sign('LEMONADE', 40, 'wod', IDX['lemH']), 8, H - 50 + 1)
        front.blit(planks(52, 15), 2, H - 15)
        front.blit(rbox(54, 3, 'wod'), 1, H - 19)
        front.blit(pitcher_s(), 5, H - 31); front.blit(glass(4), 25, H - 31); front.blit(glass(2), 31, H - 31); front.blit(basket(), 38, H - 29)
        return back, front, W, H, H - 19
    if tier == 2:
        W, H = 66, 56; back = G(W, H); front = G(W, H)
        back.blit(rbox(58, 36, 'tea', 3), 4, H - 40)                           # kiosk wall
        back.blit(rbox(30, 14, 'dgr', 1), 8, H - 36)                           # chalkboard menu
        t = text35('MENU', IDX['white']); back.blit(t, 14, H - 33); back.blit(text35('1 $', IDX['lemH']), 11, H - 26); back.blit(text35('2 $', IDX['lemH']), 24, H - 26)
        back.blit(awning(64, 7, 'tea', 'white', 3, 4), 1, H - 46)
        back.blit(rbox(60, 7, 'lem'), 3, H - 53 + 2); back.blit(text35('LEMONADE', IDX['red']), 14, H - 51 + 1)
        back.blit(lights(60), 3, H - 41)
        front.blit(rbox(60, 18, 'white'), 3, H - 18)
        for x in range(4, 62, 6): front.rect(x + 2, H - 15, x + 4, H - 4, IDX['lem'])
        front.blit(rbox(64, 3, 'gry'), 1, H - 22)
        front.blit(pitcher_s(), 5, H - 34); front.blit(cups_stack(), 50, H - 33); front.blit(glass(4), 18, H - 35); front.blit(glass(4), 24, H - 35); front.blit(basket(), 36, H - 33)
        return back, front, W, H, H - 22
    W, H = 78, 64; back = G(W, H); front = G(W, H)
    back.blit(rbox(70, 40, 'lem', 3), 4, H - 44)
    back.blit(rbox(40, 16, 'wod', 2), 19, H - 38)                             # window / neon panel
    back.blit(awning(74, 7, 'red', 'white', 3, 4), 2, H - 52)
    big = lemon(); bigL = G(big.w * 2, big.h * 2)
    for j in range(big.h):
        for i in range(big.w): bigL.rect(i * 2, j * 2, i * 2 + 1, j * 2 + 1, int(big.a[j, i])) if big.a[j, i] else None
    back.blit(bigL, W // 2 - bigL.w // 2, H - 64 + 1)
    back.blit(flag('red'), 2, H - 64 + 8); back.blit(flag('blu'), 65, H - 64 + 8)
    front.blit(rbox(74, 20, 'tea'), 2, H - 20)
    for x in range(4, 72, 8): front.rect(x + 2, H - 16, x + 6, H - 5, IDX['teaS'])
    front.blit(rbox(76, 3, 'gry'), 1, H - 24)
    front.blit(rbox(8, 6, 'grn'), 6, H - 30); front.blit(rbox(8, 6, 'grn'), 64, H - 30)
    for x in (8, 11): front.px(x, H - 31, IDX['pnk'])
    for x in (66, 69): front.px(x, H - 31, IDX['lem'])
    front.blit(pitcher_s(), 17, H - 37); front.blit(glass(4), 46, H - 37); front.blit(glass(4), 52, H - 37); front.blit(cups_stack(), 58, H - 35)
    return back, front, W, H, H - 24
STAND_NAMES = ['Cart', 'Stand', 'Kiosk', 'Booth']
if __name__ == '__main__':
    ims = []
    for t in range(4):
        b, f, W, H, top = build(t); c = b.copy(); c.blit(f, 0, 0); ims.append(c)
    sheet(ims, 4, 5, gap=4).save('../previews/_stands_dbg2.png')
