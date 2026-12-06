#pragma once
// FreeRTOS / heap_caps / main-sketch shims so the Games hub and the AI games compile on the host (sim only)
#define pdPASS 1
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_8BIT 4
static inline void vTaskDelay(int) {}
static inline void vTaskDelete(void *) {}
typedef void (*TaskFunction_t)(void *);
static inline int xTaskCreatePinnedToCore(TaskFunction_t f, const char *, int, void *a, int, void *, int) { f(a); return pdPASS; }   // run the AI inline
static inline size_t heap_caps_get_free_size(int) { return 200000; }
static inline size_t heap_caps_get_minimum_free_size(int) { return 150000; }
static inline size_t heap_caps_get_largest_free_block(int) { return 100000; }
static bool lock_game = false;
static inline void nav_apply() {}
