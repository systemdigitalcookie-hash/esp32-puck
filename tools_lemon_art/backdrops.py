from artlib import *
import random
BW, BH = 360, 124   # bottom edge = back of the pavement (screen y 106..230)

def tree(c, x, y, r, col=GRN, dk=GRN_D, trunk=WOOD_D):
    c.rect(x - 2.5, y - r * .6, x + 2.5, y + 14, trunk, INK, 1)
    c.ell(x - r, y - r * 1.5, x + r, y + r * .5, col, INK, 1); c.ell(x - r * .5, y - r * 1.9, x + r * .8, y - r * .3, dk if False else col, None, 0)
    c.arc(x - r * .7, y - r * 1.3, x + r * .1, y - r * .4, 190, 260, GRN_L, 1.6)
def house(c, x, y, w, h, wall, roof, door=RED):
    c.rect(x, y - h, x + w, y, wall, INK, 1)
    c.poly([(x - 4, y - h), (x + w / 2, y - h - 20), (x + w + 4, y - h)], roof, INK, 1)
    c.rect(x + w * .5 - 4, y - 18, x + w * .5 + 4, y, door, INK, 1); 
    for wx in (x + 6, x + w - 16):
        c.rect(wx, y - h + 8, wx + 10, y - h + 20, (190, 225, 245), INK, 1); c.line([(wx + 5, y - h + 8), (wx + 5, y - h + 20)], INK, .8)
def fence(c, x0, x1, y):
    c.rect(x0, y - 9, x1, y - 6, WHITE, INK, .9); 
    x = x0
    while x < x1: c.rect(x, y - 14, x + 4, y, WHITE, INK, .9); x += 8
def suburbs():
    c = C(BW, BH)
    c.ell(-60, 34, 260, 200, (170, 214, 150), None, 0); c.ell(160, 50, 440, 210, (150, 202, 130), None, 0)
    house(c, 18, 104, 62, 44, (255, 214, 214), RED_D, TEAL)
    tree(c, 100, 98, 16)
    house(c, 118, 104, 70, 54, (214, 232, 255), BLUE_D, YEL_D)
    house(c, 214, 104, 58, 40, (255, 240, 190), WOOD_D, BLUE)
    tree(c, 292, 96, 18, GRN_L); tree(c, 332, 100, 14)
    fence(c, 4, 356, 120)
    # mailbox
    c.rect(200, 100, 203, 120, WOOD_D, INK, .9); c.rect(194, 92, 210, 102, BLUE, INK, 1, 3); c.rect(208, 90, 211, 96, RED, INK, .8)
    c.rect(0, 118, 360, 124, (140, 196, 110), None, 0)
    return c.done()
def park():
    c = C(BW, BH)
    c.ell(-80, 52, 300, 220, (150, 205, 120), None, 0); c.ell(120, 40, 460, 230, (126, 186, 100), None, 0)
    for x, y, r, col in ((24, 96, 24, GRN_D), (74, 100, 20, GRN), (300, 92, 26, GRN_D), (344, 100, 20, GRN)): tree(c, x, y, r, col)
    # pond
    c.ell(120, 92, 250, 120, (120, 190, 235), INK, 1); c.arc(140, 98, 200, 112, 200, 330, BLUE_L, 1.4)
    c.ell(196, 100, 206, 108, WHITE, INK, .8); c.ell(203, 98, 209, 103, WHITE, INK, .8); c.poly([(208, 100), (213, 101), (208, 102)], ORG, INK, .6)
    c.ell(150, 108, 156, 114, GRN_L, INK, .8)
    # fountain
    c.rect(176, 78, 184, 94, GREY_L, INK, 1); c.ell(166, 88, 194, 98, GREY_L, INK, 1)
    for dx in (-5, 0, 5): c.line([(180, 78), (180 + dx * 1.6, 68), (180 + dx * 2.5, 84)], BLUE_L, 1.2)
    # lamp + bench
    c.rect(262, 70, 264, 118, GREY_D, INK, .9); c.ell(257, 62, 269, 72, YEL_L, INK, 1)
    c.rect(52, 106, 94, 110, WOOD, INK, 1); c.rect(52, 98, 94, 103, WOOD, INK, 1); c.rect(56, 110, 59, 119, WOOD_D, INK, .9); c.rect(87, 110, 90, 119, WOOD_D, INK, .9)
    # flower dots
    for x in range(8, 360, 22): c.ell(x, 114, x + 5, 119, [PINK, YEL, WHITE, ORG][x // 22 % 4], INK, .6)
    c.rect(0, 118, 360, 124, (104, 168, 84), None, 0)
    return c.done()
def downtown():
    c = C(BW, BH)
    c.rect(0, 40, 360, 124, (176, 190, 214), None, 0) if False else None
    bl = [(4, 56, 52, BLUE_D), (60, 22, 44, (110, 120, 150)), (108, 46, 56, (170, 90, 80)), (170, 10, 46, GREY_D), (222, 38, 50, (90, 140, 170)), (278, 30, 44, (196, 150, 90)), (326, 52, 40, (120, 100, 140))]
    for x, top, w, col in bl:
        c.rect(x, top, x + w, 122, col, INK, 1)
        for yy in range(top + 6, 112, 11):
            for xx in range(x + 5, x + w - 6, 11):
                lit = ((xx * 7 + yy * 3) % 5) < 2
                c.rect(xx, yy, xx + 6, yy + 6, YEL_L if lit else (190, 215, 235), INK, .6)
    c.rect(60, 14, 62, 22, INK, 1); c.rect(170, 2, 172, 10, INK, 1)
    # billboard
    c.rect(122, 26, 160, 40, (255, 250, 225), INK, 1); lemon_shape(c, 141, 33, 16, 10, leaf=False); c.rect(139, 40, 143, 46, GREY_D, INK, .8)
    # traffic light
    c.rect(344, 70, 347, 116, GREY_D, INK, .9); c.rect(339, 62, 352, 84, INK, INK, 1, 2); c.ell(342, 64, 349, 70, RED, None, 0); c.ell(342, 72, 349, 78, (90, 70, 40), None, 0)
    c.rect(0, 118, 360, 124, (150, 154, 162), None, 0)
    return c.done()
def stadium():
    c = C(BW, BH)
    # outer bowl
    c.pie(-20, 12, 380, 260, 180, 360, (120, 130, 170), INK, 1.2)
    c.pie(10, 30, 350, 250, 180, 360, (80, 90, 130), None, 0)
    c.pie(34, 44, 326, 240, 180, 360, (60, 140, 90), INK, 1)    # pitch glimpse
    rnd = random.Random(7)
    cols = [RED, YEL, WHITE, BLUE_L, ORG]
    for i in range(160):   # crowd dots on the stands
        ang = rnd.uniform(188, 352); r = rnd.uniform(.80, .97)
        import math
        x = 180 + math.cos(math.radians(ang)) * 190 * r; y = 124 + math.sin(math.radians(ang)) * 112 * r + 6
        if y < 118: c.rect(x, y, x + 3, y + 3, cols[rnd.randrange(5)], None, 0)
    # roof ring + sign
    c.pie(-20, 12, 380, 260, 195, 345, None, INK, 1.2) if False else None
    c.rect(124, 52, 236, 72, (36, 40, 64), INK, 1, 4); c.text(180, 62.5, 'STADIUM', 11, (255, 226, 120), 'ExtraBold', 'mm')
    # floodlight towers
    for x in (14, 346):
        c.rect(x - 1.5, 36, x + 1.5, 120, GREY_D, INK, .9); c.rect(x - 12, 20, x + 12, 38, GREY, INK, 1, 2)
        for i in range(3):
            for j in range(2): c.ell(x - 10 + i * 8, 22 + j * 8, x - 4 + i * 8, 28 + j * 8, YEL_L, INK, .6)
    # flags
    for x, col in ((70, RED), (110, BLUE), (250, BLUE), (290, RED)):
        c.line([(x, 50), (x, 100)], INK, 1.2); c.poly([(x, 50), (x + 16, 55), (x, 61)], col, INK, 1)
    # entrance gates
    for x in (60, 270):
        c.rect(x, 94, x + 30, 122, (200, 205, 215), INK, 1); c.rect(x + 8, 102, x + 22, 122, (50, 50, 70), INK, 1)
    c.rect(0, 118, 360, 124, (170, 168, 172), None, 0)
    return c.done()
LOCS = [('The Suburbs', suburbs), ('The Park', park), ('Downtown', downtown), ('Stadium', stadium)]
