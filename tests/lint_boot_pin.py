#!/usr/bin/env python3
# v63: BOOT pin lint. gpio_wakeup_enable() leaves GPIO0's interrupt type at LOW_LEVEL; Arduino pinMode() re-applies the current type via gpio_config(),
# which ENABLES the interrupt -> a BOOT press re-fires it forever (no handler) -> interrupt watchdog reset (the v62 "button restarts the puck" bug).
# Rule: every pinMode() of GPIO0 (0 / SB_PIN / PW_PIN_BOOT) must be preceded on the same line by gpio_set_intr_type(..., GPIO_INTR_DISABLE),
# every gpio_wakeup_disable(GPIO_NUM_0) must be followed by the type reset within 7 lines, and no EXT0 wake may be armed on BOOT.
import re, sys, glob, os
d = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'sketch-ota', 'puck_ota')
bad = 0
for f in sorted(glob.glob(os.path.join(d, '*.h')) + glob.glob(os.path.join(d, '*.ino')) + glob.glob(os.path.join(d, '*.cpp'))):
    L = open(f, errors='ignore').read().split('\n')
    for i, l in enumerate(L):
        code = l.split('//')[0]
        if re.search(r'pinMode\(\s*(0|SB_PIN|PW_PIN_BOOT)\s*,', code):
            prev = (L[i-1].split('//')[0] if i else '') + code
            if 'GPIO_INTR_DISABLE' not in prev: print('FAIL %s:%d pinMode(BOOT) without resetting its interrupt type' % (os.path.basename(f), i+1)); bad += 1
        if 'gpio_wakeup_disable(GPIO_NUM_0)' in code:
            if 'GPIO_INTR_DISABLE' not in ' '.join(x.split('//')[0] for x in L[i:i+8]): print('FAIL %s:%d gpio_wakeup_disable(GPIO_NUM_0) without the type reset' % (os.path.basename(f), i+1)); bad += 1
        if re.search(r'esp_sleep_enable_ext0_wakeup\(\s*GPIO_NUM_0', code): print('FAIL %s:%d EXT0 on BOOT' % (os.path.basename(f), i+1)); bad += 1
print('boot-pin lint: %s' % ('PASS' if not bad else '%d problems' % bad)); sys.exit(1 if bad else 0)

