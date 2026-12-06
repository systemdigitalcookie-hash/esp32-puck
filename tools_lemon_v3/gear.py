"""Upgrade props drawn with the same palette / outline / shading rules: cooler, fridge, ice maker, juicers, flyers, radio, glyphs for the complaint bubbles."""
from pxlib import *
import icons

def cooler():      # picnic cooler box, white lid, blue body
    def f(g):
        shape(g, 'blu', lambda t, c: t.rect(0, 4, 13, 11, c)); shape(g, 'white', lambda t, c: t.rect(0, 1, 13, 4, c))
        g.rect(5, 0, 8, 0, IDX['gry']); g.rect(1, 6, 12, 6, IDX['bluS']) if False else None
        g.px(3, 8, IDX['bluH']); g.px(4, 8, IDX['bluH']); g.rect(1, 4, 12, 4, IDX['gry'])
    return obj(14, 12, f)

def fridge():      # tall fridge: white body, two doors, black handle, lemon magnet
    def f(g):
        shape(g, 'white', lambda t, c: t.rect(0, 0, 11, 17, c)); g.rect(0, 7, 11, 7, IDX['gry'])
        g.rect(9, 2, 9, 5, IDX['dgy']); g.rect(9, 9, 9, 12, IDX['dgy']); g.px(2, 10, IDX['lem']); g.px(3, 10, IDX['lem']); g.px(2, 11, IDX['lemS'])
        g.px(2, 2, IDX['skyH']); g.px(2, 3, IDX['skyH'])
    return obj(12, 18, f)

def icemaker():    # grey machine, ice-blue window with cubes, drip
    def f(g):
        shape(g, 'gry', lambda t, c: t.rect(0, 0, 11, 14, c)); g.rect(2, 2, 9, 6, IDX['sky']); g.rect(2, 2, 9, 2, IDX['skyH']); g.rect(2, 6, 9, 6, IDX['skyS'])
        g.rect(3, 3, 4, 4, IDX['white']); g.rect(6, 4, 7, 5, IDX['white']); g.rect(3, 9, 8, 9, IDX['dgy']); g.rect(4, 11, 7, 14, IDX['white']) if False else None
        g.px(9, 11, IDX['red']); g.rect(4, 12, 7, 13, IDX['sky']); g.rect(4, 12, 7, 12, IDX['skyH'])
    return obj(12, 15, f)

def juicer(fast=False):   # squeezer: orange base, half-lemon dome; the fast one is chrome with a red button
    def f(g):
        shape(g, 'gry' if fast else 'org', lambda t, c: t.rect(0, 5, 10, 8, c))
        shape(g, 'lem', lambda t, c: t.ell(5, 3, 4.6, 3.2, c)); g.rect(5, 0, 5, 3, IDX['lemS']); g.px(3, 2, IDX['lemH']); g.px(7, 2, IDX['lemH'])
        g.rect(1, 8, 9, 8, IDX['dgy'] if fast else IDX['orgS'])
        if fast: g.px(8, 6, IDX['red']); g.px(9, 6, IDX['red']); g.rect(1, 6, 3, 6, IDX['white'])
    return obj(11, 10, f)

def flyers():      # a stack of flyers with a lemon
    def f(g):
        g.rect(1, 1, 10, 11, IDX['white']); g.rect(0, 3, 9, 13, IDX['gryH']); g.rect(2, 0, 11, 10, IDX['white'])
        g.rect(2, 0, 11, 0, IDX['white'])
        shape_ = lambda t, c: t.ell(6, 5, 3.2, 2.6, c)
        shape(g, 'lem', shape_) if False else None
        g.ell(6.5, 5.5, 2.6, 2.0, IDX['lem']); g.px(5, 4, IDX['lemH']); g.px(9, 3, IDX['grn']); g.rect(3, 8, 10, 8, IDX['gry']); g.rect(3, 9, 8, 9, IDX['gry'])
    return obj(13, 14, f)

def radio():       # little radio with antenna and waves
    def f(g):
        shape(g, 'red', lambda t, c: t.rect(0, 4, 13, 12, c)); g.ell(4, 8, 2.2, 2.2, IDX['gryH']); g.rect(3, 7, 4, 8, IDX['gry']); g.rect(8, 6, 11, 6, IDX['ink2']); g.rect(8, 8, 11, 8, IDX['ink2']); g.rect(8, 10, 11, 10, IDX['ink2'])
        g.line(10, 0, 6, 4, IDX['gry']); g.px(10, 0, IDX['lem'])
    return obj(14, 13, f)

def megaphone():
    def f(g):
        shape(g, 'org', lambda t, c: t.poly([(0, 3), (7, 0), (7, 9), (0, 6)], c)); g.rect(8, 1, 9, 8, IDX['gry']); g.rect(0, 3, 1, 6, IDX['dgy']); g.px(11, 2, IDX['lem']); g.px(12, 4, IDX['lem']); g.px(11, 7, IDX['lem'])
        g.rect(2, 7, 3, 10, IDX['wod'])
    return obj(14, 12, f)

def host():        # queue host sign: board on a post (used beside the queue)
    pass

def stand_ico():
    def f(g):
        shape(g, 'wod', lambda t, c: t.rect(1, 6, 14, 12, c)); g.rect(0, 2, 15, 5, IDX['red']); g.rect(0, 2, 15, 2, IDX['redH'])
        for x in (3, 7, 11): g.rect(x, 2, x + 1, 5, IDX['white'])
        g.rect(3, 8, 6, 10, IDX['lem'])
    return obj(16, 14, f)

# 5x5 glyphs for the complaint bubbles (the bubble is drawn by icons.bubble)
def glyph(rows, cols):
    g = G(len(rows[0]), len(rows))
    for j, r in enumerate(rows):
        for i, ch in enumerate(r):
            if ch in cols: g.px(i, j, IDX[cols[ch]])
    return g
GLY2 = {
 'weak':  glyph(["..B..", ".BBB.", "BBHBB", "BBBBB", ".BBB."], {'B': 'blu', 'H': 'bluH'}),                     # water drop: too watery
 'warm':  glyph(["..R..", "..R..", "..R..", ".RRR.", ".RRR."], {'R': 'red'}),                                 # thermometer
 'sour':  glyph([".GG..", "GGGG.", "GGGGG", ".GGGG", "..GG."], {'G': 'grn'}),                                 # lime wedge
 'sweet': glyph(["WWW..", "WGGW.", "WGGW.", ".WWW.", "....."], {'W': 'gry', 'G': 'white'}),                   # sugar cube
 'icy':   glyph(["..S..", "S.S.S", ".SSS.", "S.S.S", "..S.."], {'S': 'sky'}),                                  # snowflake
 'rival': glyph(["..R..", "...R.", "RRRRR", "...R.", "..R.."], {'R': 'red'}),                                  # arrow to the rival
 'heart': glyph([".R.R.", "RRRRR", "RRRRR", ".RRR.", "..R.."], {'R': 'red'}),
 'coin':  glyph([".YYY.", "YYOYY", "YOYYY", "YYOYY", ".YYY."], {'Y': 'lem', 'O': 'lemS'}),
 'x':     glyph(["R...R", ".R.R.", "..R..", ".R.R.", "R...R"], {'R': 'red'}),
 'clock': glyph([".GGG.", "G.G.G", "G.GGG", "G...G", ".GGG."], {'G': 'gryS'}),
 'price': glyph([".YYY.", "YROYY", "YOROY", "YYORY", ".YYY."], {'Y': 'lem', 'O': 'lemS', 'R': 'red'}),
}
def bubble(kind):
    b = icons.bubble(kind).copy(); b.blit(GLY2[kind], 5, 3); return b

if __name__ == '__main__':
    ims = [cooler(), fridge(), icemaker(), juicer(), juicer(True), flyers(), radio(), megaphone(), stand_ico()] + [bubble(k) for k in GLY2]
    sheet(ims, 10, 8, gap=4).save('/workspace/esp32-puck-lemon-mocks/v3/previews/_gear_dbg1.png')
