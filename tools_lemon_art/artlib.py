# Lemonade Stand v2 art library (v42): all drawings are original (PIL vector shapes), supersampled, then quantized by tools_png2lvgl4.py
# to LV_IMG_CF_INDEXED_4BIT (15 colours + 1 transparent). Run tools_lemon_sprites.py to regenerate art/lemon/*.png and lemon_sprites.h.
from PIL import Image, ImageDraw, ImageFont
K = 4
INK = (55, 53, 47)
WHITE = (255, 255, 255); CREAM = (250, 243, 224)
YEL = (246, 210, 62); YEL_D = (222, 168, 28); YEL_L = (255, 238, 150)
RED = (214, 76, 60); RED_D = (160, 48, 40)
TEAL = (52, 160, 150); TEAL_D = (30, 110, 105)
WOOD = (176, 122, 70); WOOD_D = (120, 78, 44); WOOD_L = (206, 152, 96)
GRN = (96, 168, 72); GRN_D = (56, 116, 56); GRN_L = (150, 205, 100)
BLUE = (80, 140, 210); BLUE_D = (46, 90, 160); BLUE_L = (170, 210, 245)
GREY = (160, 164, 170); GREY_D = (100, 104, 112); GREY_L = (214, 218, 224)
SKIN = [(246, 206, 170), (226, 172, 124), (170, 118, 80), (120, 80, 56)]
PINK = (240, 90, 160); PURP = (140, 90, 180); ORG = (240, 150, 50)
import os
FONT_B = os.environ.get('LEMON_ART_FONT', '/usr/share/fonts/truetype/sand-box/google/Montserrat/Montserrat-VariableFont_wght.ttf')   # Montserrat (OFL), only letters the signs
def font(sz, w='Bold'):
    f = ImageFont.truetype(FONT_B, int(sz))
    try: f.set_variation_by_name(w)
    except Exception: pass
    return f

class C:
    def __init__(s, w, h, bg=(0, 0, 0, 0)):
        s.w, s.h = w, h; s.im = Image.new('RGBA', (int(w * K), int(h * K)), bg); s.d = ImageDraw.Draw(s.im)
    def _b(s, x0, y0, x1, y1): return [x0 * K, y0 * K, x1 * K - 1, y1 * K - 1]
    def rect(s, x0, y0, x1, y1, f=None, o=INK, ow=1, r=0):
        if r: s.d.rounded_rectangle(s._b(x0, y0, x1, y1), radius=r * K, fill=f, outline=o if ow else None, width=int(ow * K))
        else: s.d.rectangle(s._b(x0, y0, x1, y1), fill=f, outline=o if ow else None, width=int(ow * K))
    def ell(s, x0, y0, x1, y1, f=None, o=INK, ow=1): s.d.ellipse(s._b(x0, y0, x1, y1), fill=f, outline=o if ow else None, width=int(ow * K))
    def poly(s, pts, f=None, o=INK, ow=1):
        p = [(x * K, y * K) for x, y in pts]
        s.d.polygon(p, fill=f)
        if o and ow: s.d.line(p + [p[0]], fill=o, width=int(ow * K), joint='curve')
    def line(s, pts, c=INK, w=1): s.d.line([(x * K, y * K) for x, y in pts], fill=c, width=int(w * K), joint='curve')
    def arc(s, x0, y0, x1, y1, a0, a1, c=INK, w=1): s.d.arc(s._b(x0, y0, x1, y1), a0, a1, fill=c, width=int(w * K))
    def pie(s, x0, y0, x1, y1, a0, a1, f, o=INK, ow=1): s.d.pieslice(s._b(x0, y0, x1, y1), a0, a1, fill=f, outline=o if ow else None, width=int(ow * K))
    def text(s, x, y, t, sz, c=INK, w='Bold', anchor='la'): s.d.text((x * K, y * K), t, font=font(sz * K, w), fill=c, anchor=anchor)
    def paste(s, im, x, y): s.im.alpha_composite(im, (int(x * K), int(y * K)))
    def done(s):
        a = s.im.convert('RGBa').resize((s.w, s.h), Image.LANCZOS).convert('RGBA'); return a

def lemon_shape(c, cx, cy, w, h, f=YEL, o=INK, ow=1, leaf=True, shine=True):
    c.ell(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, f, o, ow)
    t = h * 0.22
    c.poly([(cx - w / 2 - t, cy - 1), (cx - w / 2 + 2, cy - t), (cx - w / 2 + 2, cy + t)], f, o, ow)
    c.poly([(cx + w / 2 + t, cy - 1), (cx + w / 2 - 2, cy - t), (cx + w / 2 - 2, cy + t)], f, o, ow)
    c.ell(cx - w / 2 + 2, cy - h / 2 + 2, cx + w / 2 - 2, cy + h / 2 - 2, f, None, 0)
    if shine: c.arc(cx - w * 0.32, cy - h * 0.34, cx + w * 0.1, cy + h * 0.1, 190, 270, YEL_L, max(1, w / 14))
    if leaf: c.ell(cx + w * 0.05, cy - h / 2 - 3, cx + w * 0.3, cy - h / 2 + 3, GRN, o, ow)

def quant(im, n=15, key=None):
    """RGBA -> (indexed image preview RGBA, palette list, index image) with 1 transparent entry. Alpha thresholded at 50%."""
    a = im.split()[3].point(lambda v: 255 if v >= 110 else 0)
    rgb = Image.new('RGB', im.size, (255, 0, 255)); rgb.paste(im.convert('RGB'), (0, 0), a)
    q = rgb.quantize(colors=n + 1, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = q.getpalette()[:3 * (n + 1)]
    out = q.convert('RGB').convert('RGBA'); out.putalpha(a)
    ncol = len(set(out.convert('RGBA').getdata()))
    return out, ncol

def sizes(w, h, bits):
    return (w * h * bits + 7) // 8 + (1 << bits) * 4
