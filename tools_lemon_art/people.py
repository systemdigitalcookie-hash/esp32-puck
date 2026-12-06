from artlib import *
import math
W, H = 30, 48   # customer sprite canvas, feet at y=47, facing LEFT
# each variety: scale, skin idx, hair (color, style), top, bottom, extra
V = {
 'kid':     dict(sc=.78, skin=1, hair=(80, 50, 30), hat=RED, top=BLUE, bot=(90, 100, 150), shoe=WHITE, x='backpack'),
 'jogger':  dict(sc=1.0, skin=2, hair=(40, 30, 28), hat=None, top=RED, bot=(50, 50, 60), shoe=YEL, x='band'),
 'office':  dict(sc=1.0, skin=0, hair=(60, 45, 35), hat=None, top=(70, 78, 98), bot=(60, 66, 84), shoe=INK, x='case'),
 'granny':  dict(sc=.95, skin=0, hair=(235, 235, 240), hat=None, top=PURP, bot=(110, 70, 140), shoe=(120, 80, 60), x='cane'),
 'tourist': dict(sc=1.0, skin=1, hair=(110, 70, 40), hat=YEL_L, top=TEAL, bot=(240, 225, 190), shoe=WOOD, x='camera'),
 'fan':     dict(sc=1.0, skin=3, hair=(30, 24, 24), hat=BLUE_D, top=WHITE, bot=BLUE_D, shoe=WHITE, x='scarf'),
}
NAMES = list(V)
def person(name, frame):
    """frame: 0 walk A, 1 walk B, 2 stand, 3 sip (cup raised)"""
    p = V[name]; s = p['sc']
    c = C(W, H)
    def X(v): return 15 + (v - 15) * s
    def Y(v): return 47 - (47 - v) * s
    phase = {0: 1, 1: -1, 2: 0, 3: 0}[frame]
    # legs (side view, two legs)
    hip = Y(31); foot = Y(46)
    legs = []
    for side in (-1, 1):
        sw = phase * side * 4.2 * s
        legs.append((X(15 + sw), hip, X(15 + sw * 1.8), foot, side))
    long_skirt = name == 'granny'
    for (x0, y0, x1, y1, side) in sorted(legs, key=lambda t: -t[4]):
        col = p['bot'] if not (name == 'tourist' and side == 1) else p['bot']
        if not long_skirt:
            c.line([(x0, y0), (x1, y1 - 2)], INK, 4.2 * s); c.line([(x0, y0), (x1, y1 - 2)], SKIN[p['skin']] if (name in ('jogger', 'tourist', 'kid') and y1 - y0 > 0) else col, 3.0 * s)
            if name in ('jogger', 'tourist', 'kid'):
                c.line([(x0, y0), ((x0 + x1) / 2, (y0 + y1) / 2 - 1)], INK, 4.2 * s); c.line([(x0, y0), ((x0 + x1) / 2, (y0 + y1) / 2 - 1)], col, 3.0 * s)
            c.ell(x1 - 4 * s, y1 - 3.4 * s, x1 + 2.2 * s, y1 + 0.6, p['shoe'], INK, 0.9)
        else:
            c.ell(x1 - 4 * s, y1 - 3 * s, x1 + 2 * s, y1 + 0.6, p['shoe'], INK, 0.9)
    # torso
    ty0, ty1 = Y(16), Y(33)
    if long_skirt: c.poly([(X(9), Y(26)), (X(21), Y(26)), (X(23), Y(44)), (X(7), Y(44))], p['bot'], INK, 1)
    c.rect(X(8.5), ty0, X(21.5), ty1, p['top'], INK, 1, 3 * s)
    if name == 'office': c.poly([(X(13), ty0), (X(17), ty0), (X(15), ty0 + 5)], WHITE, INK, .8); c.line([(X(15), ty0 + 2), (X(15), ty1 - 2)], RED, 1.4)
    if name == 'fan':
        for k in range(3): c.line([(X(9), ty0 + 4 + k * 5 * s), (X(21), ty0 + 4 + k * 5 * s)], BLUE, 1.6)
    if name == 'tourist':
        for (dx, dy) in ((11, 20), (17, 24), (13, 28), (19, 19)): c.ell(X(dx), Y(dy), X(dx) + 2.2, Y(dy) + 2.2, PINK, None, 0)
    if name == 'jogger': c.rect(X(10), ty0 + 5 * s, X(20), ty0 + 7 * s, WHITE, None, 0)
    # back arm (swings opposite) + front arm
    sh_y = ty0 + 3 * s
    def arm(side, raise_cup=False):
        sw = -phase * side * 4.5 * s
        if raise_cup and side == -1:
            pts = [(X(12), sh_y), (X(8), sh_y + 6 * s), (X(7), sh_y - 2 * s)]
        else:
            pts = [(X(15 + side * 6), sh_y), (X(15 + side * 6 + sw * .5), sh_y + 7 * s), (X(15 + side * 6 + sw), sh_y + 13 * s)]
        c.line(pts, INK, 4.0 * s); c.line(pts, p['top'] if name not in ('jogger', 'tourist', 'fan') else SKIN[p['skin']], 2.8 * s)
        c.ell(pts[-1][0] - 1.8 * s, pts[-1][1] - 1.8 * s, pts[-1][0] + 1.8 * s, pts[-1][1] + 1.8 * s, SKIN[p['skin']], INK, .8)
        return pts[-1]
    arm(1)
    if p['x'] == 'backpack': c.rect(X(17), ty0 + 1, X(25), ty0 + 11 * s, GRN, INK, 1, 2)
    if p['x'] == 'camera': c.rect(X(9), ty1 - 8 * s, X(15), ty1 - 3 * s, GREY_D, INK, .9, 1); c.ell(X(10.5), ty1 - 7 * s, X(13.5), ty1 - 4 * s, GREY_L, INK, .7)
    if p['x'] == 'scarf': c.rect(X(8), ty0 - 1, X(22), ty0 + 3.5, RED, INK, 1, 2); c.rect(X(8), ty0 + 2, X(12), ty0 + 10 * s, RED, INK, 1, 1)
    hand = arm(-1, frame == 3)
    if p['x'] == 'case': c.rect(hand[0] - 5, hand[1] - 1, hand[0] + 5, hand[1] + 7, WOOD_D, INK, 1, 1)
    if p['x'] == 'cane': c.line([(hand[0], hand[1]), (hand[0] - 1, Y(46))], WOOD_D, 1.6)
    if frame == 3:   # cup in raised hand
        c.rect(hand[0] - 3, hand[1] - 3, hand[0] + 3, hand[1] + 4, WHITE, INK, .9, 1); c.rect(hand[0] - 2.2, hand[1] - 1, hand[0] + 2.2, hand[1] + 3, YEL, None, 0)
    # head
    hy0, hy1 = Y(3), Y(17); hx0, hx1 = X(8), X(21)
    c.ell(hx0, hy0, hx1, hy1, SKIN[p['skin']], INK, 1)
    c.ell(hx0 - 1.6, (hy0 + hy1) / 2 - 1, hx0 + 1.6, (hy0 + hy1) / 2 + 2, SKIN[p['skin']], INK, .8)   # nose bump (facing left)
    c.ell(X(11), (hy0 + hy1) / 2 - 1.6, X(11) + 2, (hy0 + hy1) / 2 + .4, INK, None, 0)               # eye
    hc = p['hair']
    if name == 'granny':
        c.pie(hx0 - .5, hy0 - .5, hx1 + .5, hy1 - 2, 160, 360, hc, INK, .9); c.ell(X(17), hy0 - 3 * s, X(24), hy0 + 4 * s, hc, INK, .9)
    elif name == 'jogger':
        c.pie(hx0 - .5, hy0 - .5, hx1 + .5, hy1 - 3, 170, 350, hc, INK, .9); c.ell(X(21), hy0 + 2, X(27), hy0 + 8, hc, INK, .9)   # ponytail
        c.rect(hx0 + .5, hy0 + 3 * s, hx1 - .5, hy0 + 5.2 * s, RED, None, 0)
    elif name == 'office':
        c.pie(hx0 - .5, hy0 - .5, hx1 + .5, hy1 - 3, 170, 360, hc, INK, .9)
    else:
        c.pie(hx0 - .5, hy0 - .5, hx1 + .5, hy1 - 4, 180, 360, hc, INK, .9)
    if p['hat'] is not None:
        if name == 'tourist':
            c.ell(hx0 - 4, hy0 + 1, hx1 + 4, hy0 + 6, p['hat'], INK, 1); c.pie(hx0 + 1, hy0 - 3, hx1 - 1, hy0 + 8, 180, 360, p['hat'], INK, 1)
            c.rect(hx0 - 2, (hy0 + hy1) / 2 - 2.2, X(15), (hy0 + hy1) / 2 + .4, INK, None, 0)   # sunglasses
        else:
            c.pie(hx0 - .5, hy0 - 1.5, hx1 + .5, hy1 - 4, 180, 360, p['hat'], INK, 1); c.rect(hx0 - 4, hy0 + 3 * s, hx0 + 6, hy0 + 5.5 * s, p['hat'], INK, 1, 1)
    if name == 'fan': c.ell(X(9), hy0 + 6 * s, X(12), hy0 + 8 * s, RED, None, 0)   # face paint
    return c.done()

# ---- bubbles (28x28) ----
def bubble(kind):
    c = C(30, 32)
    cols = {'buy': (232, 250, 226), 'price': (255, 232, 226), 'out': (236, 238, 242), 'gone': (255, 244, 214), 'love': (255, 232, 244), 'meh': (240, 236, 250),
            'sour': (250, 248, 210), 'sweet': (248, 240, 250), 'warm': (255, 232, 220), 'icy': (226, 240, 255), 'weak': (232, 242, 250), 'rival': (255, 236, 226)}
    bg = cols[kind]
    c.poly([(8, 24), (14, 31), (17, 24)], bg, INK, 1)
    c.rect(1, 1, 29, 25, bg, INK, 1.2, 8); c.poly([(9, 23.5), (14, 29.5), (16.5, 23.5)], bg, None, 0)
    if kind == 'buy':
        lemon_shape(c, 15, 13, 14, 9, YEL, INK, 1, leaf=False); c.rect(12.5, 9.5, 17.5, 10.5, YEL_L, None, 0)
        c.line([(9, 17), (12, 20), (20, 16)], GRN_D, 1.8)   # tick
    elif kind == 'love':
        c.text(15, 13.5, '♥', 17, PINK, 'ExtraBold', 'mm') if False else None
        c.poly([(15, 20), (7, 11), (9, 7), (13, 7), (15, 9), (17, 7), (21, 7), (23, 11)], PINK, INK, 1)
    elif kind == 'price':
        c.text(15, 13.5, '$', 16, RED_D, 'ExtraBold', 'mm'); c.line([(6, 20), (24, 6)], RED, 1.8)
    elif kind == 'out':
        c.rect(7, 8, 23, 18, WHITE, INK, 1, 2); c.text(15, 13, 'OUT', 6, GREY_D, 'ExtraBold', 'mm'); c.line([(6, 20), (24, 6)], RED, 1.6)
    elif kind == 'gone':   # gave up waiting (clock)
        c.ell(7, 5, 23, 21, WHITE, INK, 1); c.line([(15, 13), (15, 8)], INK, 1.2); c.line([(15, 13), (19, 15)], INK, 1.2)
    elif kind == 'meh':    # bought, but did not like the taste
        c.ell(7, 4, 23, 20, (255, 224, 110), INK, 1); c.ell(11, 9, 13, 11, INK, None, 0); c.ell(17, 9, 19, 11, INK, None, 0); c.arc(10.5, 14, 19.5, 21, 200, 340, INK, 1.1)
    elif kind == 'sour':   # too sour: a lemon with a pucker
        lemon_shape(c, 15, 13, 16, 12, YEL, INK, 1, leaf=False, shine=False); c.line([(10, 10), (13, 12)], INK, 1.1); c.line([(20, 10), (17, 12)], INK, 1.1); c.ell(13, 15, 17, 18, INK, None, 0)
    elif kind == 'sweet':  # too sweet: sugar cubes with a plus
        c.rect(6, 11, 13, 18, WHITE, INK, 1, 1); c.rect(13, 11, 20, 18, WHITE, INK, 1, 1); c.rect(9.5, 4.5, 16.5, 11, WHITE, INK, 1, 1); c.line([(22, 5), (22, 11)], RED, 1.6); c.line([(19, 8), (25, 8)], RED, 1.6)
    elif kind == 'warm':   # too warm: thermometer running hot
        c.rect(12.5, 3, 17.5, 16, WHITE, INK, 1, 2.5); c.ell(10.5, 13, 19.5, 22, RED, INK, 1); c.rect(14, 8, 16, 16, RED, None, 0)
        for y in (6, 9, 12): c.line([(19.5, y), (22, y)], INK, .9)
    elif kind == 'icy':    # too icy: a cube with frost lines
        c.rect(8, 6, 22, 20, BLUE_L, INK, 1, 2); c.line([(15, 8), (15, 18)], WHITE, 1.3); c.line([(10, 13), (20, 13)], WHITE, 1.3); c.line([(11, 9), (19, 17)], WHITE, 1); c.line([(19, 9), (11, 17)], WHITE, 1)
    elif kind == 'weak':   # too weak / watery: a drop
        c.poly([(15, 3), (9, 14), (21, 14)], BLUE, None, 0); c.ell(9, 9, 21, 21, BLUE, INK, 1); c.poly([(15, 3.5), (9.4, 13.5), (20.6, 13.5)], BLUE, None, 0)
        c.line([(15, 3), (9.3, 13.4)], INK, 1); c.line([(15, 3), (20.7, 13.4)], INK, 1); c.ell(12, 13, 14.5, 16, WHITE, None, 0)
    elif kind == 'rival':  # went to the cheaper rival: arrow to a red stand
        c.rect(14, 10, 24, 20, RED, INK, 1, 1); c.rect(13, 6, 25, 10, WHITE, INK, 1, 1); c.line([(4, 14), (11, 14)], INK, 1.6); c.poly([(9, 10.5), (13, 14), (9, 17.5)], INK, None, 0)
    return c.done()
BUBBLES = ['buy', 'love', 'price', 'out', 'gone', 'meh', 'sour', 'sweet', 'warm', 'icy', 'weak', 'rival']
