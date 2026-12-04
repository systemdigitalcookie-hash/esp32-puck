#!/usr/bin/env bash
# Regenerates the game fonts (pieces + card suits). Needs node + lv_font_conv (npm i lv_font_conv) and Noto Serif CJK Bold TC extracted to NotoSerifTC-Bold.ttf.
# Pieces (traditional set): red 帥仕相傌俥炮兵, black 將士象馬車砲卒; river 楚河 漢界; suits from DejaVu Sans Bold.
gen(){ npx lv_font_conv --font "$1" --size "$2" --bpp 4 --format lvgl --lv-include lvgl.h -r "$3" --no-compress --force-fast-kern-format -o "$4" --lv-font-name "$5"; }
D=sketch-ota/puck_ota
gen NotoSerifTC-Bold.ttf 19 "0x5E25,0x4ED5,0x76F8,0x508C,0x4FE5,0x70AE,0x5175,0x5C07,0x58EB,0x8C61,0x99AC,0x8ECA,0x7832,0x5352" $D/font_xq19.c font_xq19
gen NotoSerifTC-Bold.ttf 14 "0x695A,0x6CB3,0x6F22,0x754C" $D/font_xq14.c font_xq14
for s in 12 18 24; do gen /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf $s "0x2660,0x2663,0x2665,0x2666" $D/font_suit$s.c font_suit$s; done
