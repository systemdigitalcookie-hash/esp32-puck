from artlib import *
import math
def _c(sz): return C(sz, sz)
def i_lemon(sz=16):
    c = _c(sz); lemon_shape(c, sz / 2, sz / 2 + 1.5, sz * .6, sz * .58, YEL, INK, max(.8, sz / 18), leaf=sz >= 14, shine=sz >= 16); return c.done()
def i_ice(sz=16):
    c = _c(sz); s = sz / 16
    c.rect(2 * s, 4 * s, 12 * s, 14 * s, BLUE_L, INK, max(.8, s), 2 * s); c.rect(7 * s, 1 * s, 14 * s, 9 * s, (225, 242, 255), INK, max(.8, s), 2 * s)
    c.line([(4 * s, 6 * s), (4 * s, 11 * s)], WHITE, s); return c.done()
def i_cup(sz=16):
    c = _c(sz); s = sz / 16
    c.poly([(3 * s, 3 * s), (13 * s, 3 * s), (11.6 * s, 15 * s), (4.4 * s, 15 * s)], WHITE, INK, max(.8, s))
    c.poly([(3.6 * s, 7 * s), (12.4 * s, 7 * s), (11.6 * s, 15 * s), (4.4 * s, 15 * s)], YEL, None, 0); c.line([(3 * s, 3 * s), (13 * s, 3 * s)], INK, max(.8, s))
    c.line([(9 * s, 0), (10 * s, 5 * s)], RED, max(.8, s)); return c.done()
def i_sugar(sz=16):
    c = _c(sz); s = sz / 16
    c.rect(2 * s, 8 * s, 8 * s, 14 * s, WHITE, INK, max(.8, s), s); c.rect(8 * s, 8 * s, 14 * s, 14 * s, WHITE, INK, max(.8, s), s); c.rect(5 * s, 2 * s, 11 * s, 8 * s, WHITE, INK, max(.8, s), s)
    return c.done()
def i_coin(sz=16):
    c = _c(sz); s = sz / 16
    c.ell(1.5 * s, 1.5 * s, 14.5 * s, 14.5 * s, YEL, INK, max(.8, s)); c.ell(4 * s, 4 * s, 12 * s, 12 * s, YEL_D, None, 0)
    c.text(8 * s, 8.4 * s, '$', 8.5 * s, INK, 'ExtraBold', 'mm'); return c.done()
def i_star(sz=24, on=True):
    c = _c(sz); cx = cy = sz / 2; R = sz * .48; r = R * .45
    pts = [(cx + (R if i % 2 == 0 else r) * math.cos(math.radians(-90 + i * 36)), cy + (R if i % 2 == 0 else r) * math.sin(math.radians(-90 + i * 36)) + sz * .03) for i in range(10)]
    c.poly(pts, YEL if on else (222, 222, 218), INK if on else (180, 180, 176), max(1, sz / 20))
    if on: c.line([(cx - R * .25, cy - R * .25), (cx - R * .05, cy - R * .6)], YEL_L, max(1, sz / 14))
    return c.done()
def i_sun(sz=22):
    c = _c(sz); cx = cy = sz / 2
    for a in range(0, 360, 45):
        x0 = cx + math.cos(math.radians(a)) * sz * .33; y0 = cy + math.sin(math.radians(a)) * sz * .33
        x1 = cx + math.cos(math.radians(a)) * sz * .48; y1 = cy + math.sin(math.radians(a)) * sz * .48; c.line([(x0, y0), (x1, y1)], (245, 170, 30), max(1.2, sz / 10))
    c.ell(cx - sz * .24, cy - sz * .24, cx + sz * .24, cy + sz * .24, (255, 214, 70), (230, 150, 20), max(1, sz / 14)); return c.done()
def i_cloud(sz=22, col=(236, 240, 246), rain=False):
    c = _c(sz); s = sz / 22
    c.ell(2 * s, 8 * s, 12 * s, 17 * s, col, INK, max(.8, s)); c.ell(6 * s, 3 * s, 16 * s, 14 * s, col, INK, max(.8, s)); c.ell(11 * s, 7 * s, 21 * s, 17 * s, col, INK, max(.8, s))
    c.rect(6 * s, 9 * s, 17 * s, 16.4 * s, col, None, 0)
    if rain:
        for x in (6, 11, 16): c.line([(x * s, 18 * s), ((x - 1.5) * s, 21.5 * s)], BLUE, max(1, s * 1.1))
    return c.done()
def i_mega(sz=16):
    c = _c(sz); s = sz / 16
    c.poly([(2 * s, 6 * s), (6 * s, 6 * s), (13 * s, 2 * s), (13 * s, 13 * s), (6 * s, 10 * s), (2 * s, 10 * s)], RED, INK, max(.8, s)); c.rect(5 * s, 10 * s, 8 * s, 14 * s, RED, INK, max(.8, s))
    return c.done()
def i_smile(sz=16, col=GRN):
    c = _c(sz); s = sz / 16
    c.ell(1 * s, 1 * s, 15 * s, 15 * s, (255, 224, 110), INK, max(.8, s)); c.ell(5 * s, 5.5 * s, 6.8 * s, 7.5 * s, INK, None, 0); c.ell(9.4 * s, 5.5 * s, 11.2 * s, 7.5 * s, INK, None, 0)
    c.arc(4.5 * s, 5 * s, 11.5 * s, 12.5 * s, 20, 160, INK, max(.9, s)); return c.done()
def i_check(sz=14, col=GRN_D):
    c = _c(sz); s = sz / 14; c.line([(2 * s, 7.5 * s), (5.5 * s, 11 * s), (12 * s, 3 * s)], col, max(1.6, s * 2)); return c.done()
def i_lock(sz=14):
    c = _c(sz); s = sz / 14
    c.arc(3.5 * s, 0.5 * s, 10.5 * s, 8 * s, 180, 360, GREY_D, max(1.3, s * 1.5)); c.rect(2 * s, 6 * s, 12 * s, 13 * s, GREY, INK, max(.8, s), s); c.ell(6 * s, 8 * s, 8 * s, 10 * s, INK, None, 0); return c.done()
def i_pin(sz=16):
    c = _c(sz); s = sz / 16
    c.poly([(8 * s, 15 * s), (3 * s, 7 * s), (13 * s, 7 * s)], RED, INK, max(.8, s)); c.ell(3 * s, 1.5 * s, 13 * s, 11.5 * s, RED, INK, max(.8, s)); c.ell(6 * s, 4.5 * s, 10 * s, 8.5 * s, WHITE, None, 0); return c.done()
def i_people(sz=16):
    c = _c(sz); s = sz / 16
    for x, col in ((4.5, BLUE), (11.5, PINK)):
        c.ell((x - 2.4) * s, 2 * s, (x + 2.4) * s, 6.8 * s, SKIN[0], INK, max(.7, s * .8)); c.rect((x - 3.4) * s, 7.2 * s, (x + 3.4) * s, 14 * s, col, INK, max(.7, s * .8), 2 * s)
    return c.done()
def i_staff(sz=16):
    c = _c(sz); s = sz / 16
    c.ell(4.5 * s, 1.5 * s, 11.5 * s, 8.5 * s, SKIN[1], INK, max(.8, s)); c.pie(4 * s, 0, 12 * s, 7 * s, 180, 360, YEL, INK, max(.8, s)); c.rect(3 * s, 9 * s, 13 * s, 15 * s, TEAL, INK, max(.8, s), 2 * s); return c.done()
def i_gear(sz=16):
    c = _c(sz); s = sz / 16; cx = cy = 8 * s
    for a in range(0, 360, 45):
        x = cx + math.cos(math.radians(a)) * 6 * s; y = cy + math.sin(math.radians(a)) * 6 * s; c.rect(x - 1.8 * s, y - 1.8 * s, x + 1.8 * s, y + 1.8 * s, GREY, INK, max(.7, s * .8))
    c.ell(3 * s, 3 * s, 13 * s, 13 * s, GREY, INK, max(.8, s)); c.ell(6 * s, 6 * s, 10 * s, 10 * s, WHITE, INK, max(.8, s)); return c.done()
def i_ad(sz=16):
    return i_mega(sz)
def i_stand(sz=16):
    c = _c(sz); s = sz / 16
    c.rect(2 * s, 8 * s, 14 * s, 15 * s, WOOD, INK, max(.8, s), s)
    for i in range(4): c.poly([(2 * s + i * 3 * s, 3 * s), (5 * s + i * 3 * s, 3 * s), (5 * s + i * 3 * s, 8 * s), (2 * s + i * 3 * s, 8 * s)], YEL if i % 2 == 0 else WHITE, INK, max(.7, s * .8))
    return c.done()
def i_trophy(sz=16):
    c = _c(sz); s = sz / 16
    c.poly([(4 * s, 2 * s), (12 * s, 2 * s), (11 * s, 8 * s), (5 * s, 8 * s)], YEL, INK, max(.8, s)); c.rect(7 * s, 8 * s, 9 * s, 12 * s, YEL_D, INK, max(.7, s)); c.rect(4.5 * s, 12 * s, 11.5 * s, 15 * s, YEL_D, INK, max(.8, s), s)
    c.arc(1 * s, 3 * s, 6 * s, 8 * s, 90, 270, INK, max(.8, s)); c.arc(10 * s, 3 * s, 15 * s, 8 * s, 270, 90, INK, max(.8, s)); return c.done()

# v44: event + storage icons
def i_heat(sz=18):
    c = _c(sz); s = sz / 18
    c.rect(6.5 * s, 1.5 * s, 11.5 * s, 12 * s, WHITE, INK, max(.8, s), 2.5 * s); c.ell(4.5 * s, 9.5 * s, 13.5 * s, 17.5 * s, RED, INK, max(.8, s)); c.rect(8 * s, 5 * s, 10 * s, 12 * s, RED, None, 0)
    for y in (4, 7): c.line([(13 * s, y * s), (16 * s, y * s)], ORG, max(1, s * 1.2))
    return c.done()
def i_rival(sz=18):
    c = _c(sz); s = sz / 18
    c.rect(3 * s, 8 * s, 15 * s, 16 * s, RED, INK, max(.8, s), s)
    for i in range(4): c.rect((3 + i * 3) * s, 3 * s, (6 + i * 3) * s, 8 * s, RED_D if i % 2 == 0 else WHITE, INK, max(.7, s * .8))
    c.text(9 * s, 12 * s, '$', 7 * s, WHITE, 'ExtraBold', 'mm'); return c.done()
def i_inspect(sz=18):
    c = _c(sz); s = sz / 18
    c.rect(3.5 * s, 2.5 * s, 14.5 * s, 16.5 * s, WOOD_L, INK, max(.8, s), s); c.rect(5.5 * s, 5 * s, 12.5 * s, 15 * s, WHITE, None, 0); c.rect(6.5 * s, 1 * s, 11.5 * s, 4 * s, GREY, INK, max(.7, s * .8))
    c.line([(6.5 * s, 10 * s), (8.5 * s, 12.5 * s), (12 * s, 7 * s)], GRN_D, max(1.2, s * 1.5)); return c.done()
def i_fest(sz=18):
    c = _c(sz); s = sz / 18
    c.ell(3 * s, 1.5 * s, 10 * s, 9.5 * s, PINK, INK, max(.8, s)); c.ell(8.5 * s, 3 * s, 15.5 * s, 11 * s, BLUE, INK, max(.8, s))
    c.line([(6.5 * s, 9.5 * s), (9 * s, 17 * s)], INK, max(.7, s * .8)); c.line([(12 * s, 11 * s), (9 * s, 17 * s)], INK, max(.7, s * .8)); return c.done()
def i_box(sz=14):
    c = _c(sz); s = sz / 14
    c.rect(1.5 * s, 4 * s, 12.5 * s, 12.5 * s, WOOD_L, INK, max(.8, s), s); c.rect(1 * s, 2 * s, 13 * s, 5 * s, WOOD, INK, max(.8, s), s); c.rect(5.5 * s, 6.5 * s, 8.5 * s, 8 * s, WOOD_D, None, 0)
    return c.done()
def i_bin(sz=14):
    c = _c(sz); s = sz / 14
    c.poly([(3 * s, 4 * s), (11 * s, 4 * s), (10 * s, 13 * s), (4 * s, 13 * s)], GREY, INK, max(.8, s)); c.rect(2 * s, 2.5 * s, 12 * s, 4.5 * s, GREY_D, INK, max(.7, s * .8))
    for x in (5.5, 7, 8.5): c.line([(x * s, 6 * s), (x * s, 11.5 * s)], GREY_D, max(.7, s * .7))
    return c.done()
