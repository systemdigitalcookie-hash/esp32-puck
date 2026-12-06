# v24 layout mock (same coordinates as the firmware): Games hub icons, Poker start, Poker table with swipe-down pill, Recorder idle (Nosey).
from PIL import Image, ImageDraw, ImageFont
import os
F = '/usr/share/fonts/truetype/dejavu/'
def f(sz, b=False): return ImageFont.truetype(F + ('DejaVuSans-Bold.ttf' if b else 'DejaVuSans.ttf'), sz)
T, G, L, D, RED = (55, 53, 47), (120, 119, 116), (220, 219, 216), (233, 233, 231), (224, 62, 62)
def canvas():
    im = Image.new('RGB', (360, 360), (20, 20, 20)); d = ImageDraw.Draw(im); d.ellipse((0, 0, 359, 359), fill=(255, 255, 255)); return im, d
def c(d, x, y, t, font, fill=T): d.text((x, y), t, font=font, fill=fill, anchor='mm')
def btn(d, x, y, w, h, t, r=8, fill=None, tc=T, font=None): d.rounded_rectangle((x - w / 2, y, x + w / 2, y + h), r, fill=fill, outline=None if fill else L); c(d, x, y + h / 2, t, font or f(14), tc)
icons = Image.open('/tmp/icons_preview.png')
def hub():
    im, d = canvas(); c(d, 180, 40, 'Games', f(20)); d.line((70, 62, 290, 62), fill=D)
    rows = [('Sudoku', 'Best  E 4:12  M --  H --'), ('Poker', "Texas Hold'em vs bots"), ('Chinese chess', 'Xiangqi vs the puck')]
    for i, (n, s) in enumerate(rows):
        y = 64 + i * 56; ic = icons.crop((10 + i * 122, 10, 122 + i * 122, 122)).resize((28, 28), Image.NEAREST); im.paste(ic, (65, y + 14))
        d.text((103, y + 8), n, font=f(16), fill=T); d.text((103, y + 32), s, font=f(12), fill=G); c(d, 290, y + 28, '>', f(12), L)
        if i < 2: d.line((55, y + 56, 305, y + 56), fill=D)
    return im
def start():
    im, d = canvas(); c(d, 180, 40, 'Poker', f(20)); d.line((70, 62, 290, 62), fill=D)
    c(d, 180, 82, 'Bankroll $1,000 - Normal, 3 bots', f(12), G)
    btn(d, 180, 108, 170, 60, 'Play', 30, fill=T, tc=(255, 255, 255), font=f(20)); btn(d, 180, 182, 170, 40, 'Settings', 20)
    c(d, 180, 246, "Texas Hold'em, blinds $10/$20.", f(12), G); c(d, 180, 262, 'In a game, swipe down from the top', f(12), G); c(d, 180, 278, 'for the menu.', f(12), G)
    btn(d, 180, 292, 80, 28, 'Back'); return im
def table():
    im, d = canvas()
    def seat(x, y, n, ch, a): d.text((x + 4, y + 2), n, font=f(12), fill=T); d.text((x + 4, y + 17), ch, font=f(14), fill=T); d.text((x + 4, y + 36), a, font=f(12), fill=G)
    seat(10, 118, 'Penny', '$1,000', 'Call $20'); seat(260, 118, 'Rex', '$1,120', 'Fold')
    c(d, 180, 145, 'Pot $160', f(14)); c(d, 180, 160, 'Flop - your move', f(12), G); c(d, 180, 248, 'You  $940  (bet $20)', f(14))
    for x, w, t in [(101, 70, 'Fold'), (180, 80, 'Call $40'), (259, 70, 'Raise')]: btn(d, x, 291, w, 28, t, 6)
    ov = Image.new('RGBA', (360, 360), (0, 0, 0, 26)); im.paste(Image.alpha_composite(im.convert('RGBA'), ov).convert('RGB'))
    d = ImageDraw.Draw(im); d.rounded_rectangle((78, 30, 282, 76), 23, fill=(255, 255, 255), outline=L)
    btn(d, 133, 37, 92, 32, '=  Menu', 16, font=f(12)); btn(d, 231, 37, 92, 32, 'x  Exit', 16, font=f(12))
    c(d, 180, 100, 'swipe down from the top edge', f(12), G); return im
def rec():
    im, d = canvas()
    if os.path.exists('headset_preview.png'):
        hs = Image.open('headset_preview.png').crop((0, 0, 150, 150)); im.paste(hs, (105, 20))
    else: d.ellipse((115, 30, 245, 160), outline=T, width=3); c(d, 180, 95, 'Nosey', f(14))
    d.rounded_rectangle((118, 174, 242, 210), 18, outline=L); d.ellipse((136, 186, 148, 198), fill=RED); c(d, 188, 192, 'Record', f(14))
    d.line((62, 221, 298, 221), fill=D)
    for i, (t, du) in enumerate([('Rec 12', '03:14'), ('Rec 11', '00:42')]):
        y = 222 + i * 50; d.text((72, y + 6), t, font=f(14), fill=T); d.text((288, y + 8), du, font=f(12), fill=G, anchor='ra'); d.text((72, y + 26), '6 Dec 11:02', font=f(12), fill=G)
    return im
ims = [hub(), start(), table(), rec()]; out = Image.new('RGB', (4 * 370 - 10, 360), (20, 20, 20))
for i, m in enumerate(ims): out.paste(m, (i * 370, 0))
out.save('layout_mock_v24.png'); print('ok')
