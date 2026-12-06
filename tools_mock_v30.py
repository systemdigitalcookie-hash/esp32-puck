# v30 mock: Chinese chess board before (v29) vs after (v30), on the 360x360 round panel. Shows corner points, pieces and the rim distance.
from PIL import Image, ImageDraw, ImageFont
import math
MF = '/usr/share/fonts/truetype/sand-box/google/Montserrat/Montserrat-VariableFont_wght.ttf'
f = ImageFont.truetype(MF, 12)
def board(cw, ch, x0, y0, r, label):
    im = Image.new('RGB', (360, 360), (20, 20, 20)); d = ImageDraw.Draw(im); d.ellipse((0, 0, 359, 359), fill=(255, 255, 255))
    px = lambda c: x0 + cw * c; py = lambda rr: y0 + ch * rr
    for rr in range(10): d.line((px(0), py(rr), px(8), py(rr)), fill=(150, 150, 150))
    for c in range(9):
        if c in (0, 8): d.line((px(c), py(0), px(c), py(9)), fill=(150, 150, 150))
        else: d.line((px(c), py(0), px(c), py(4)), fill=(150, 150, 150)); d.line((px(c), py(5), px(c), py(9)), fill=(150, 150, 150))
    d.rectangle((px(0), py(0), px(8), py(9)), outline=(55, 53, 47), width=2)
    for rr in (0, 9):
        for c in (0, 8): d.ellipse((px(c) - r, py(rr) - r, px(c) + r, py(rr) + r), fill=(251, 245, 230), outline=(192, 57, 43), width=2)
    d.ellipse((0, 0, 359, 359), outline=(255, 0, 0), width=1)
    worst = max(math.hypot(px(c) - 180, py(rr) - 180) + r for rr in (0, 9) for c in (0, 8))
    corner = math.hypot(px(0) - 180, py(9) - 180)
    d.text((180, 12), f'{label}', font=f, fill=(55, 53, 47), anchor='mm')
    d.text((180, 345), f'corner point {corner:.0f}px from centre, piece edge {worst:.0f}px (rim 180)', font=ImageFont.truetype(MF, 9), fill=(120, 119, 116), anchor='mm')
    return im
out = Image.new('RGB', (730, 360), (20, 20, 20))
out.paste(board(28, 27, 68, 57, 12, 'v29 before'), (0, 0)); out.paste(board(26, 25, 76, 66, 11, 'v30 after'), (370, 0))
out.save('layout_mock_v30.png'); print('ok')
