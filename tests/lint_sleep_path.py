#!/usr/bin/env python3
"""v64 sleep-path lint: one deep-sleep routine, entered only from loop()/setup(), never from an LVGL callback,
with background tasks parked and no Arduino pinMode() on bus-owned pins in the pin-parking block."""
import re, sys, pathlib
D = pathlib.Path(__file__).resolve().parent.parent / 'sketch-ota' / 'puck_ota'
if len(sys.argv) > 1: D = pathlib.Path(sys.argv[1])
src = {p.name: p.read_text() for p in D.iterdir() if p.suffix in ('.h', '.ino', '.cpp')}
err = []
# 1. esp_deep_sleep_start only inside pw_sleep_now
for n, s in src.items():
    for m in re.finditer(r'esp_deep_sleep_start\s*\(', s):
        head = s[:m.start()]
        fn = re.findall(r'\n(?:static\s+)?void\s+(\w+)\s*\([^)]*\)\s*\{', head)
        if not fn or fn[-1] != 'pw_sleep_now': err.append(f'{n}: esp_deep_sleep_start outside pw_sleep_now ({fn[-1] if fn else "?"})')
# 2. no LVGL event callback calls pw_sleep_now directly (they must set the flag via pw_request_sleep)
for n, s in src.items():
    for m in re.finditer(r'(?:static\s+)?void\s+(\w+)\s*\(\s*lv_event_t\s*\*\s*\w*\s*\)\s*\{', s):
        i, depth = m.end(), 1
        while depth and i < len(s):
            depth += {'{': 1, '}': -1}.get(s[i], 0); i += 1
        if 'pw_sleep_now' in s[m.end():i]: err.append(f'{n}: LVGL callback {m.group(1)} calls pw_sleep_now')
# 3. pw_sleep_now body checks
p = src['power.h']; a = p.index('static void pw_sleep_now('); b = p.index('esp_deep_sleep_start', a); body = p[a:b]
ex = body[body.index('if (pw_deep_extras())'):body.index('pw_stage(12)')]
if 'pinMode' in ex: err.append('power.h: pinMode() in the pin-parking block (use pw_out)')
if not re.search(r'if\s*\(net_ok\)\s*\{\s*WiFi\.disconnect', body): err.append('power.h: Wi-Fi torn down without net_task parked')
if not re.search(r'if\s*\(sd_free\)\s*SD_MMC\.end', body): err.append('power.h: SD_MMC.end() not guarded against the music scan')
if 'pw_down = true' not in body: err.append('power.h: pw_sleep_now does not ask net_task to park')
st = [int(x) for x in re.findall(r'pw_stage\((\d+)\)', body + p[b-40:b+40])]
if st != sorted(st) or st[-1] != 13: err.append(f'power.h: sleep stages out of order {st}')
ino = next(v for k,v in src.items() if k.endswith('.ino')); nt = ino[ino.index('static void net_task('):]
if not re.search(r'for \(;;\) \{\s*if \(pw_down\)', nt): err.append('puck_ota.ino: net_task does not park on pw_down')
print('\n'.join(err) if err else 'lint_sleep_path: OK'); sys.exit(1 if err else 0)
