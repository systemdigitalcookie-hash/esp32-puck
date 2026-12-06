from artlib import *

def stripes(c, x0, x1, ytop, ybot, n, c1=YEL, c2=WHITE, slope=0, scallop=True):
    """striped awning: n vertical bands, optional scalloped bottom edge"""
    w = (x1 - x0) / n
    for i in range(n):
        xa, xb = x0 + i * w, x0 + (i + 1) * w
        col = c1 if i % 2 == 0 else c2
        c.poly([(xa, ytop + slope * i * 0), (xb, ytop), (xb, ybot), (xa, ybot)], col, INK, 1)
        if scallop: c.pie(xa, ybot - w / 2, xb, ybot + w / 2, 0, 180, col, INK, 1)

def cart():   # tier 0: wooden cart + umbrella
    c = C(112, 100)
    # umbrella pole + canopy
    c.rect(54, 22, 58, 62, WOOD_D, INK, 1)
    n = 6; cx, cy, rx, ry = 56, 30, 50, 24
    for i in range(n):
        a0 = 180 + i * 180 / n; a1 = 180 + (i + 1) * 180 / n
        c.pie(cx - rx, cy - ry, cx + rx, cy + ry + 6, a0, a1, YEL if i % 2 == 0 else WHITE, INK, 1)
    c.line([(cx - rx, cy + 3), (cx + rx, cy + 3)], INK, 1)
    for i in range(7):   # scallops
        x = cx - rx + 1 + i * (2 * rx - 2) / 7; c.ell(x, cy, x + 14, cy + 9, YEL if i % 2 == 0 else WHITE, INK, 1)
    c.ell(53, 3, 59, 9, RED, INK, 1)
    # cart box
    c.rect(14, 64, 100, 86, WOOD, INK, 1, 2)
    for x in (30, 46, 62, 78): c.line([(x, 65), (x, 85)], WOOD_D, 1)
    c.rect(10, 60, 104, 66, WOOD_L, INK, 1, 2)       # counter top
    c.rect(34, 70, 80, 82, YEL, INK, 1, 3); c.text(57, 76, 'LEMONADE', 6.2, INK, 'ExtraBold', 'mm')
    # handle + wheels
    c.line([(14, 76), (3, 70), (3, 62)], INK, 2); c.line([(14, 76), (3, 70), (3, 62)], WOOD_D, 1)
    for wx in (30, 84):
        c.ell(wx - 11, 74, wx + 11, 96, WOOD_D, INK, 1); c.ell(wx - 4, 81, wx + 4, 89, WOOD_L, INK, 1)
        for a in range(0, 180, 45):
            import math; dx = 9 * math.cos(math.radians(a)); dy = 9 * math.sin(math.radians(a)); c.line([(wx - dx, 85 - dy), (wx + dx, 85 + dy)], WOOD_L, 0.8)
    # pitcher + cups on counter
    c.rect(74, 46, 86, 60, (255, 240, 130), INK, 1, 2); c.rect(75, 52, 85, 59, YEL, None, 0); c.line([(86, 49), (90, 49), (90, 55), (86, 55)], INK, 1)
    c.rect(24, 52, 32, 60, WHITE, INK, 1, 1); c.rect(33, 52, 41, 60, WHITE, INK, 1, 1); c.line([(24, 55), (32, 55)], RED, 1.5); c.line([(33, 55), (41, 55)], RED, 1.5)
    return c.done()

def stand():  # tier 1: wooden stall, striped awning, lemon crate
    c = C(144, 116)
    # back wall + posts
    c.rect(14, 40, 118, 92, CREAM, INK, 1)
    c.rect(14, 40, 20, 92, WOOD_D, INK, 1); c.rect(112, 40, 118, 92, WOOD_D, INK, 1)
    c.rect(22, 58, 108, 62, WOOD, INK, 1)      # shelf
    for x, col in ((30, YEL), (46, YEL), (62, GRN), (78, YEL)): c.rect(x, 48, x + 8, 58, col, INK, 1, 2)   # jars
    # awning
    stripes(c, 8, 126, 22, 40, 8, YEL, WHITE)
    c.rect(8, 18, 126, 24, WOOD_D, INK, 1)
    # counter front with plank sign
    c.rect(10, 78, 124, 106, WOOD, INK, 1, 1)
    for y in (86, 94): c.line([(11, y), (123, y)], WOOD_D, 1)
    c.rect(32, 82, 102, 102, YEL, INK, 1, 4); c.text(67, 92, 'LEMONADE', 9.5, INK, 'ExtraBold', 'mm')
    c.rect(6, 72, 128, 80, WOOD_L, INK, 1, 2)   # counter top
    # pitcher, cups
    c.rect(86, 52, 100, 72, (255, 240, 130), INK, 1, 2); c.rect(87, 60, 99, 71, YEL, None, 0); c.line([(100, 56), (105, 56), (105, 64), (100, 64)], INK, 1)
    for i in range(3): c.rect(24 + i * 9, 62, 31 + i * 9, 72, WHITE, INK, 1, 1); c.line([(24 + i * 9, 66), (31 + i * 9, 66)], RED, 1.5)
    # lemon crate at right
    c.rect(122, 90, 142, 112, WOOD_L, INK, 1); c.line([(122, 97), (142, 97)], WOOD_D, 1); c.line([(122, 105), (142, 105)], WOOD_D, 1)
    for x, y in ((126, 86), (134, 85), (130, 80)): lemon_shape(c, x, y, 9, 7, leaf=False)
    # feet
    c.rect(14, 106, 22, 114, WOOD_D, INK, 1); c.rect(104, 106, 112, 114, WOOD_D, INK, 1)
    # roof lemon sign
    c.rect(64, 8, 70, 18, WOOD_D, INK, 1); lemon_shape(c, 67, 8, 24, 15)
    return c.done()

def kiosk():  # tier 2: painted kiosk, window, menu board, string lights
    c = C(164, 128)
    # body
    c.rect(20, 40, 144, 112, TEAL, INK, 1, 2)
    c.rect(20, 100, 144, 114, TEAL_D, INK, 1)
    # roof
    c.poly([(8, 40), (156, 40), (146, 22), (18, 22)], YEL, INK, 1)
    c.rect(4, 38, 160, 46, YEL_D, INK, 1, 2)
    for i in range(8): c.line([(18 + i * 16.5, 23), (12 + i * 18.5, 38)], YEL_D, 1)
    # window with interior
    c.rect(34, 52, 130, 90, (70, 50, 40), INK, 1, 2)
    c.rect(36, 54, 128, 70, (255, 226, 140), None, 0)     # lit shelves
    c.rect(36, 70, 128, 88, (110, 78, 56), None, 0)
    for i, col in enumerate((YEL, GRN_L, YEL, GRN_L, YEL, GRN_L)): c.rect(42 + i * 14, 58, 49 + i * 14, 70, col, INK, 1, 2)
    # window frame + awning
    c.rect(30, 48, 134, 54, WHITE, INK, 1)
    stripes(c, 30, 134, 44, 50, 9, RED, WHITE, scallop=True)
    c.rect(28, 90, 136, 98, WHITE, INK, 1, 2)             # counter ledge
    # fascia sign
    c.rect(44, 26, 120, 38, (255, 250, 220), INK, 1, 3); c.text(82, 32.5, 'LEMONADE', 10, TEAL_D, 'ExtraBold', 'mm')
    # menu board left
    c.rect(2, 62, 20, 104, WOOD_D, INK, 1, 2); c.rect(4, 64, 18, 102, (50, 62, 60), None, 0)
    for y in (70, 78, 86, 94): c.line([(6, y), (16, y)], (230, 230, 220), 1)
    lemon_shape(c, 11, 67, 7, 5, leaf=False)
    # string lights
    pts = []
    for i in range(0, 17): x = 6 + i * 9.4; pts.append((x, 46 + 3 * abs(((i % 4) - 2)) * 0.5))
    c.line([(6, 46), (82, 53), (158, 46)], INK, 1)
    for i in range(9):
        t = i / 8; x = 6 + 152 * t; y = 46 + 7 * (1 - (2 * t - 1) ** 2)
        c.ell(x - 2.2, y, x + 2.2, y + 5, [YEL_L, (255, 180, 120), (180, 235, 255)][i % 3], INK, 0.8)
    # plant
    c.rect(146, 100, 160, 116, WOOD_L, INK, 1, 2)
    for a in (-30, 0, 30): c.ell(150 + a * 0.2, 80 + abs(a) * 0.2, 157 + a * 0.2, 102, GRN, INK, 1)
    # steps/base
    c.rect(14, 114, 150, 124, GREY, INK, 1, 2)
    # roof finial lemon
    lemon_shape(c, 82, 14, 26, 16)
    return c.done()

def booth():  # tier 3: big lemon booth
    c = C(190, 150)
    # base steps
    c.rect(6, 138, 184, 148, GREY_D, INK, 1, 2); c.rect(14, 130, 176, 140, GREY, INK, 1, 2)
    c.rect(18, 134, 172, 137, (90, 235, 255), None, 0)       # LED strip
    # body
    c.rect(18, 56, 172, 132, YEL, INK, 1, 3)
    c.poly([(18, 112), (60, 56), (84, 56), (18, 132)], YEL_L, None, 0)
    c.poly([(118, 132), (172, 76), (172, 100), (146, 132)], YEL_L, None, 0)
    c.rect(18, 112, 172, 132, YEL_D, INK, 1)
    # two windows
    for x0 in (30, 100):
        c.rect(x0, 70, x0 + 62, 106, (70, 50, 40), INK, 1, 2); c.rect(x0 + 2, 72, x0 + 60, 86, (255, 226, 140), None, 0)
        c.rect(x0 + 2, 86, x0 + 60, 104, (120, 82, 58), None, 0)
        c.rect(x0 - 3, 106, x0 + 65, 113, WHITE, INK, 1, 2)
    for i, col in enumerate((GRN_L, YEL, GRN_L, YEL, GRN_L)): c.rect(36 + i * 11, 76, 43 + i * 11, 86, col, INK, 1, 2)
    # candy awnings
    stripes(c, 24, 162, 48, 62, 10, RED, WHITE)
    c.rect(24, 44, 162, 50, RED_D, INK, 1)
    # roof
    c.rect(12, 36, 176, 46, TEAL, INK, 1, 3)
    c.rect(12, 42, 176, 46, TEAL_D, None, 0)
    # giant lemon on roof
    lemon_shape(c, 94, 20, 70, 38, YEL, INK, 1.4)
    c.arc(76, 8, 100, 28, 200, 275, YEL_L, 3)
    c.ell(104, 0, 120, 8, GRN, INK, 1); c.line([(100, 4), (110, 4)], GRN_D, 1)
    # side flags
    c.line([(176, 36), (176, 6)], INK, 1.4)
    c.poly([(176, 6), (190, 11), (176, 16)], RED, INK, 1)
    c.line([(12, 36), (12, 10)], INK, 1.4); c.poly([(12, 10), (0, 15), (12, 20)], BLUE, INK, 1)
    return c.done()

# ---- add-ons ----
def cooler(lv):
    if lv == 1:
        c = C(30, 22); c.rect(2, 8, 28, 21, BLUE, INK, 1, 2); c.rect(0, 4, 30, 10, WHITE, INK, 1, 2); c.rect(11, 12, 19, 15, WHITE, INK, 1)
    else:
        c = C(26, 44); c.rect(1, 1, 25, 43, WHITE, INK, 1, 3); c.rect(4, 4, 22, 30, BLUE_L, INK, 1, 1)
        for y in (10, 18, 25): c.rect(6, y, 20, y + 4, YEL, INK, 0.8, 1)
        c.rect(4, 34, 22, 40, GREY_L, INK, 1, 1); c.rect(8, 36, 18, 38, BLUE, None, 0)
    return c.done()
def icemaker():
    c = C(28, 30); c.rect(1, 6, 27, 29, GREY_L, INK, 1, 3); c.rect(1, 1, 27, 9, GREY, INK, 1, 2)
    c.rect(5, 12, 23, 24, BLUE_L, INK, 1, 2)
    for x, y in ((8, 14), (13, 17), (17, 14), (10, 20)): c.rect(x, y, x + 4, y + 4, WHITE, BLUE_D, 0.8, 1)
    c.ell(22, 3, 25, 6, RED, None, 0)
    return c.done()
def juicer():
    c = C(26, 32); c.rect(3, 18, 23, 31, ORG, INK, 1, 3); c.rect(5, 6, 21, 18, (255, 245, 190), INK, 1, 2)
    c.pie(6, 0, 20, 14, 180, 360, YEL, INK, 1); c.ell(10, 7, 16, 11, YEL_L, INK, 0.8)
    c.ell(18, 22, 21, 25, WHITE, None, 0); c.rect(9, 24, 15, 29, WHITE, INK, 0.8, 1)
    return c.done()
def sign_flyer():   # ads lvl1 : easel board
    c = C(26, 40); c.line([(4, 38), (10, 20)], INK, 1.4); c.line([(22, 38), (16, 20)], INK, 1.4)
    c.rect(2, 2, 24, 26, (255, 250, 225), INK, 1, 2); lemon_shape(c, 13, 11, 12, 8, leaf=False); c.text(13, 20, 'ICE COLD', 4.4, RED, 'ExtraBold', 'mm')
    return c.done()
def sign_radio():   # ads lvl2 : speaker tower with waves
    c = C(34, 44); c.rect(8, 8, 24, 42, GREY_D, INK, 1, 2); c.ell(11, 12, 21, 22, GREY, INK, 1); c.ell(13, 14, 19, 20, GREY_D, INK, 1); c.ell(10, 27, 22, 39, GREY, INK, 1); c.ell(13, 30, 19, 36, GREY_D, INK, 1)
    c.line([(16, 8), (16, 1)], INK, 1); c.ell(14, 0, 18, 4, RED, INK, 0.8)
    for r in (3, 6): c.arc(24 - r, 16 - r * 1.4, 28 + r, 16 + r * 1.4, 300, 60, (255, 200, 60), 1.2)
    return c.done()
def neon(on=True):
    c = C(76, 28); c.rect(1, 1, 75, 27, (30, 28, 50), INK, 1, 5)
    col = PINK if on else (110, 60, 90); col2 = (90, 235, 255) if on else (50, 90, 100)
    c.rect(4, 4, 72, 24, None, col2, 1.4, 4)
    c.text(38, 14.5, 'LEMON', 13, col, 'ExtraBold', 'mm')
    return c.done()
def bunting():
    c = C(180, 20); c.line([(2, 2), (90, 12), (178, 2)], INK, 1)
    cols = [RED, YEL, BLUE, GRN, PINK, ORG]
    for i in range(14):
        t = (i + .5) / 14; x = 2 + 176 * t; y = 2 + 10 * (1 - (2 * t - 1) ** 2)
        c.poly([(x - 4.5, y), (x + 4.5, y), (x, y + 9)], cols[i % 6], INK, 0.8)
    return c.done()
def owner():   # the player behind the window (bust)
    c = C(26, 30); c.rect(4, 17, 22, 30, WHITE, INK, 1, 3); c.rect(8, 17, 18, 30, YEL, INK, 1, 1)
    c.ell(7, 3, 19, 17, SKIN[1], INK, 1)
    c.pie(6, 1, 20, 14, 180, 360, YEL, INK, 1); c.rect(12, 4, 23, 7, YEL, INK, 1, 1)   # cap
    c.ell(10, 10, 12, 12, INK, None, 0); c.ell(14, 10, 16, 12, INK, None, 0); c.arc(10, 11, 16, 15, 20, 160, INK, 0.8)
    return c.done()
def server():
    c = C(26, 30); c.rect(4, 17, 22, 30, TEAL, INK, 1, 3); c.rect(9, 20, 17, 30, WHITE, INK, 1, 1)
    c.ell(7, 3, 19, 17, SKIN[2], INK, 1); c.pie(6, 1, 20, 12, 180, 360, (60, 40, 30), INK, 1); c.ell(5, 4, 11, 12, (60, 40, 30), INK, 1)
    c.ell(10, 10, 12, 12, INK, None, 0); c.ell(14, 10, 16, 12, INK, None, 0); c.arc(10, 11, 16, 15, 20, 160, INK, 0.8)
    return c.done()
def host():   # queue host with clipboard + rope posts
    c = C(46, 48)
    c.line([(2, 20), (26, 24)], RED, 1.6)
    for x in (3, 26): c.rect(x - 1.5, 18, x + 1.5, 46, GOLD := (214, 170, 60), INK, 1); c.ell(x - 3, 14, x + 3, 21, GOLD, INK, 1)
    c.rect(31, 24, 43, 46, BLUE, INK, 1, 3); c.rect(33, 38, 41, 46, GREY_D, INK, 1, 1)   # body vest
    c.ell(32, 8, 42, 22, SKIN[0], INK, 1); c.pie(31, 6, 43, 19, 180, 360, BLUE_D, INK, 1)
    c.ell(34, 14, 36, 16, INK, None, 0); c.ell(38, 14, 40, 16, INK, None, 0)
    c.rect(27, 28, 33, 38, WHITE, INK, 0.8, 1)   # clipboard
    return c.done()
