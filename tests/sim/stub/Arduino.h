#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern uint32_t g_fake_ms;
static inline uint32_t millis() { return g_fake_ms; }
static inline uint32_t esp_random() { return (uint32_t)rand(); }
#define Serial_printf(...) 
struct SimSerial { template <typename... A> void printf(const char *f, A... a) { (void)f; (void)sizeof...(a); } template <typename T> void println(T) {} void println() {} template <typename T> void print(T) {} };
static SimSerial Serial;
static inline void delay(uint32_t) {}
