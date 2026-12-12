#!/bin/bash
# Host simulator (v45). Usage: tests/sim/run.sh <sim> [mode] [args]   e.g.  tests/sim/run.sh lemon check
#   sims: lemon (check | shots | soak | fuzz [seed] | migrate1 | migrate2), apps (edge-tap report for the hub + other games), tama (check | shots), leak (open/close every game 16x: LVGL + host-heap growth must be 0), storage (Settings > Storage layout), power (v60: power_logic.h unit tests + Saver details edge-tap)
# Builds LVGL 8.4 from the repo checkout (repo/examples/Arduino-V3.2.0/libraries/lvgl, override with LVGL=...) once into tests/sim/work/.
set -e
cd "$(dirname "$0")"; ROOT=$(cd ../.. && pwd)
L=${LVGL:-$ROOT/repo/examples/Arduino-V3.2.0/libraries/lvgl}; P=$ROOT/sketch-ota/puck_ota
W=work; mkdir -p $W/o $W/out
CF="-O1 -g -fsanitize=address -I stub -I $L -I $L/src -DLV_CONF_INCLUDE_SIMPLE -w"
if [ ! -f $W/lv.a ]; then
  echo "building LVGL for the host (once)..."
  objs=(); while read -r s; do o=$W/o/${s%.c}.o; mkdir -p "$(dirname $o)"; gcc $CF -c "$L/src/$s" -o "$o"; objs+=("$o"); done < lvgl_srcs.txt
  ar rcs $W/lv.a "${objs[@]}"
fi
S=${1:-lemon}; shift || true
FONTS=""; for f in $P/font_*.c; do o=$W/o/$(basename ${f%.c}).o; [ -f $o -a $o -nt $f ] || gcc $CF -DLV_LVGL_H_INCLUDE_SIMPLE -c $f -o $o; FONTS="$FONTS $o"; done
g++ $CF -std=gnu++17 -I $P -DLV_LVGL_H_INCLUDE_SIMPLE sim_$S.cpp memcap.c $FONTS $W/lv.a -o $W/sim_$S
SIM_OUT=$W/out ASAN_OPTIONS=detect_leaks=0 ./$W/sim_$S "$@"
