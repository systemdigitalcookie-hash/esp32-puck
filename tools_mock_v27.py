# v27 mock: Recorder idle (Nosey) Record pill, before (v26: theme pad 16 + dot at 18, label centre +8) vs after (v27: no pad, dot + 10 px gap + text centred).
from PIL import Image, ImageDraw, ImageFont
import os
MF = '/usr/share/fonts/truetype/sand-box/google/Montserrat/Montserrat-VariableFont_wght.ttf'
def f(sz):
    ft = ImageFont.truetype(MF, sz)
    try: ft.set_variation_by_name('Medium')
    except Exception: pass
    return ft
T, G, L, D, RED = (55, 53, 47), (120, 119, 116), (220, 219, 216), (233, 233, 231), (224, 62, 62)
def rec(after):
    im = Image.new('RGB', (360, 360), (20, 20, 20)); d = ImageDraw.Draw(im); d.ellipse((0, 0, 359, 359), fill=(255, 255, 255))
    if os.path.exists('headset_preview.png'): im.paste(Image.open('headset_preview.png').crop((0, 0, 150, 150)), (105, 20))
    else: d.ellipse((115, 30, 245, 160), outline=T, width=3); d.text((180, 95), 'Nosey', font=f(14), fill=T, anchor='mm')
    bx, by, bw = 118, 174, 124
    d.rounded_rectangle((bx, by, bx + bw - 1, by + 35), 18, outline=L)
    ft = f(14); tw = int(d.textlength('Record', font=ft))
    if after:
        x0 = (bw - 2 - (12 + 10 + tw)) // 2; dot_x = bx + 1 + x0; txt_x = dot_x + 22
    else:
        pad = 16; dot_x = bx + 1 + pad + 18; cw = bw - 2 - 2 * pad; txt_x = bx + 1 + pad + (cw - tw) // 2 + 8
    d.ellipse((dot_x, by + 12, dot_x + 11, by + 23), fill=RED); d.text((txt_x, by + 18), 'Record', font=ft, fill=T, anchor='lm')
    d.text((180, 240), ('v27 after' if after else 'v26 before') + f'  gap {txt_x - (dot_x + 12)} px', font=f(12), fill=G, anchor='mm')
    d.line((62, 221, 298, 221), fill=D)
    return im
out = Image.new('RGB', (730, 360), (20, 20, 20)); out.paste(rec(False), (0, 0)); out.paste(rec(True), (370, 0))
out.save('layout_mock_v27.png'); print('ok')
