// Open/close leak check for every Games hub entry (v55): ./run.sh leak
// Each game is opened and closed 16 times through the hub's own launch/teardown; LVGL allocations (counted by memcap.c) and the host heap
// (ASAN allocated bytes: the sprite / canvas buffers the games malloc themselves) must be back to the same level after the 6th round as after the 16th (the first rounds may allocate one-off caches).
#include <stddef.h>
extern "C" size_t __sanitizer_get_current_allocated_bytes(void);
#include "sim.h"
#include "sim_rtos.h"
#include "games_hub.h"
static int fails = 0;
static size_t heap_now() { return __sanitizer_get_current_allocated_bytes(); }   // ASAN heap: includes LVGL (memcap) + the games' own malloc buffers
static size_t lv_now() { return cap_used + cap_ps; }
int main() {
  printf("leak check: 16 open/close rounds per game\n"); fflush(stdout);   // the first printf allocates the 4 KB stdio buffer: do it before measuring
  sim_init();
  lv_obj_t *tv = lv_tileview_create(lv_scr_act()); lv_obj_set_size(tv, 360, 360); lv_obj_t *t = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT); gh_build(t); run(200);
  for (int g = 0; g < GH_N; g++) {
    size_t h3 = 0, l3 = 0, n3 = 0, h8 = 0, l8 = 0, n8 = 0;
    for (int r = 1; r <= 16; r++) {
      gh_pending = g; gh_launch_async(NULL); run(600);
      if (r == 16) printf("  [%s open: lvgl %zu B, heap %zu B, gh_cur %d]\n", gh_games[g].name, lv_now(), heap_now(), gh_cur);
      gh_teardown(); run(300);   // closes the module + queues the container delete (async), run() lets it happen
      if (r == 6) { h3 = heap_now(); l3 = lv_now(); n3 = cap_nalloc; }
      if (r == 16) { h8 = heap_now(); l8 = lv_now(); n8 = cap_nalloc; }
    }
    long dh = (long)h8 - (long)h3, dl = (long)l8 - (long)l3, dn = (long)n8 - (long)n3;
    bool bad = dh > 2048 || dl > 512 || dn > 8;
    printf("%-15s after 6 rounds: heap %zu B, lvgl %zu B | after 16: heap %+ld B, lvgl %+ld B, lvgl blocks %+ld -> %s\n", gh_games[g].name, h3, l3, dh, dl, dn, bad ? "LEAK" : "ok");
    if (bad) fails++;
  }
  printf("leak check: %d games leaking\n", fails);
  return fails != 0;
}
