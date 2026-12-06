#!/usr/bin/env python3
# Lemonade Stand v2 sprites (v42; v45 adds feedback bubbles and event icons): draws the original art in tools_lemon_art/ -> art/lemon/*.png -> sketch-ota/puck_ota/lemon_sprites.h
# (LV_IMG_CF_INDEXED_4BIT via tools_png2lvgl4.py). Run: python3 tools_lemon_sprites.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, 'tools_lemon_art')); sys.path.insert(0, HERE); sys.path.insert(0, HERE)
from PIL import Image, ImageDraw
from artlib import *
import stands, people, backdrops, icons2 as ic
import tools_png2lvgl4 as cv
OUT_PNG = os.path.join(HERE, 'art', 'lemon'); OUT_H = os.path.join(HERE, 'sketch-ota', 'puck_ota', 'lemon_sprites.h')
os.makedirs(OUT_PNG, exist_ok=True)
def half(im, z):
    return im.convert('RGBa').resize((max(1, round(im.width * z)), max(1, round(im.height * z))), Image.LANCZOS).convert('RGBA')
S = []   # (name, image, trim)
tiers = [stands.cart(), stands.stand(), stands.kiosk(), stands.booth()]
for i, t in enumerate(tiers):
    S.append((f'tier{i}', t, False)); S.append((f'tierp{i}', half(t, .5), False))
    z = min(30 / t.width, 18 / t.height); S.append((f'tiert{i}', half(t, z), False))
    cy = (62, 76, 92, 108)[i]; S.append((f'tierf{i}', t.crop((0, cy - 2, t.width, t.height)), False))   # counter front, drawn again over the staff busts
for n, im in (('cool1', stands.cooler(1)), ('cool2', stands.cooler(2)), ('icem', stands.icemaker()), ('juice', stands.juicer()), ('ad1', stands.sign_flyer()),
              ('ad2', stands.sign_radio()), ('neon', stands.neon(True)), ('owner', stands.owner()), ('server', stands.server()), ('host', stands.host())): S.append((n, im, False))
for k, n in enumerate(people.NAMES):
    for f in range(4): S.append((f'p{k}_{f}', people.person(n, f), False))
for b in people.BUBBLES: S.append((f'b_{b}', people.bubble(b), False))
SKYTH = [(186, 222, 245), (186, 222, 245), (176, 196, 222), (250, 190, 140)]
for i, (nm, fn) in enumerate(backdrops.LOCS):
    bd = fn(); S.append((f'bd{i}', bd, True))
    th = Image.new('RGBA', (30, 30), SKYTH[i] + (255,)); zz = 30 / bd.height * .85; bi = half(bd, zz)
    th.alpha_composite(bi, (15 - bi.width // 2, 30 - bi.height)); m = Image.new('L', (120, 120), 0); ImageDraw.Draw(m).ellipse((0, 0, 119, 119), fill=255)
    th.putalpha(m.resize((30, 30), Image.LANCZOS)); S.append((f'loc{i}', th, False))
for n, im in (('i_lemon', ic.i_lemon(16)), ('i_sugar', ic.i_sugar(16)), ('i_ice', ic.i_ice(16)), ('i_cup', ic.i_cup(16)), ('i_cup14', ic.i_cup(14)), ('i_coin14', ic.i_coin(14)), ('i_coin16', ic.i_coin(16)),
              ('i_star34', ic.i_star(34)), ('i_star26', ic.i_star(26)), ('i_star26off', ic.i_star(26, False)), ('i_star34off', ic.i_star(34, False)), ('i_sun18', ic.i_sun(18)), ('i_cloud20', ic.i_cloud(20)),
              ('i_rain20', ic.i_cloud(20, (190, 198, 212), True)), ('i_mega14', ic.i_mega(14)), ('i_smile14', ic.i_smile(14)), ('i_trophy14', ic.i_trophy(14)), ('i_check10', ic.i_check(10)),
              ('i_lock14', ic.i_lock(14)), ('i_lock10', ic.i_lock(10)), ('i_lock18', ic.i_lock(18)), ('i_pin18', ic.i_pin(18)), ('i_stand18', ic.i_stand(18)), ('i_gear18', ic.i_gear(18)), ('i_staff18', ic.i_staff(18)),
              ('i_mega18', ic.i_mega(18)), ('c_w38', ic.i_cloud(38, (255, 255, 255))), ('c_w28', ic.i_cloud(28, (255, 255, 255))), ('c_g38', ic.i_cloud(38, (176, 184, 198))), ('c_g28', ic.i_cloud(28, (176, 184, 198))),
              ('i_heat18', ic.i_heat(18)), ('i_rival18', ic.i_rival(18)), ('i_inspect18', ic.i_inspect(18)), ('i_fest18', ic.i_fest(18)), ('i_box14', ic.i_box(14)), ('i_bin14', ic.i_bin(14))):
    S.append((n, im, False))
parts = []; tot = 0; rows = []
for n, im, tr in S:
    im.save(os.path.join(OUT_PNG, n + '.png'))
    c, nb, prev = cv.to_c(n, im, tr); parts.append(c); tot += nb; rows.append((n, prev.width, prev.height, nb))
tab = ['\n// ---- tables ----',
       'static const lv_img_dsc_t *const LSP_TIER[4] = {&lsp_tier0, &lsp_tier1, &lsp_tier2, &lsp_tier3};',
       'static const lv_img_dsc_t *const LSP_TIERP[4] = {&lsp_tierp0, &lsp_tierp1, &lsp_tierp2, &lsp_tierp3};',
       'static const lv_img_dsc_t *const LSP_TIERT[4] = {&lsp_tiert0, &lsp_tiert1, &lsp_tiert2, &lsp_tiert3};',
       'static const lv_img_dsc_t *const LSP_BD[4] = {&lsp_bd0, &lsp_bd1, &lsp_bd2, &lsp_bd3};',
       'static const int16_t LSP_BD_OY[4] = {LSP_BD0_OY, LSP_BD1_OY, LSP_BD2_OY, LSP_BD3_OY};',
       'static const lv_img_dsc_t *const LSP_LOC[4] = {&lsp_loc0, &lsp_loc1, &lsp_loc2, &lsp_loc3};',
       'static const lv_img_dsc_t *const LSP_TIERF[4] = {&lsp_tierf0, &lsp_tierf1, &lsp_tierf2, &lsp_tierf3};',
       'static const lv_img_dsc_t *const LSP_BUB[6] = {&lsp_b_buy, &lsp_b_love, &lsp_b_price, &lsp_b_out, &lsp_b_gone, &lsp_b_meh};   // bought, loved, too pricey, sold out, gave up, did not like it',
       '// v45: why they did not like it (index = LM_C_*: weak, warm, sour, sweet, icy) + went to the rival',
       'static const lv_img_dsc_t *const LSP_BUBC[5] = {&lsp_b_weak, &lsp_b_warm, &lsp_b_sour, &lsp_b_sweet, &lsp_b_icy};',
       'static const lv_img_dsc_t *const LSP_EV[5] = {NULL, &lsp_i_heat18, &lsp_i_rival18, &lsp_i_inspect18, &lsp_i_fest18};',
       '// customers: kid, jogger, office, granny, tourist, fan x {walk A, walk B, stand, sip}; 30x48, feet at y 47, facing left',
       'static const lv_img_dsc_t *const LSP_PPL[6][4] = {' + ', '.join('{' + ', '.join(f'&lsp_p{k}_{f}' for f in range(4)) + '}' for k in range(6)) + '};']
open(OUT_H, 'w').write(cv.header(parts, 'tools_lemon_sprites.py') + '\n'.join(tab) + f'\n// {len(S)} images, {tot} bytes of image data (flash)\n')
print(f'{len(S)} images, {tot} bytes'); 
for r in rows:
    if r[3] > 3000: print(' ', r)
