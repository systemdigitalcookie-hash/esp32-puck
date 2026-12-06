#!/usr/bin/env python3
# tests/sim/sheet.py <out_dir> <sheet.png> [--hit]: PPM renders -> PNGs (round-masked) + a contact sheet. --hit uses the *_hit overlay renders.
import sys, glob, os
from PIL import Image, ImageDraw
src, dst = sys.argv[1], sys.argv[2]; hit = '--hit' in sys.argv
fs = sorted(f for f in glob.glob(os.path.join(src, '*.ppm')) if f.endswith('_hit.ppm') == hit)
mask = Image.new('L', (360, 360), 0); ImageDraw.Draw(mask).ellipse((0, 0, 359, 359), fill=255)
cols = 6; rows = (len(fs) + cols - 1) // cols; W = 380
sheet = Image.new('RGB', (cols * W, rows * (W + 20)), (40, 40, 44)); d = ImageDraw.Draw(sheet)
for i, f in enumerate(fs):
    im = Image.open(f).convert('RGB'); bg = Image.new('RGB', (360, 360), (40, 40, 44)); bg.paste(im, (0, 0), mask)
    bg.save(f[:-4] + '.png'); x, y = (i % cols) * W + 10, (i // cols) * (W + 20) + 10
    sheet.paste(bg, (x, y)); d.text((x, y + 362), os.path.basename(f)[:-4], fill=(230, 230, 230))
sheet.save(dst); print(dst, len(fs), 'screens')
