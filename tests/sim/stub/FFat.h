#pragma once
#include "Arduino.h"
#include <string>
#define FILE_READ "rb"
#define FILE_WRITE "wb"
struct File { FILE *f = NULL; operator bool() const { return f != NULL; } size_t read(uint8_t *b, size_t n) { return fread(b, 1, n, f); } size_t write(const uint8_t *b, size_t n) { return fwrite(b, 1, n, f); } void close() { if (f) fclose(f); f = NULL; } };
struct FFatClass { bool begin(bool) { return true; } bool exists(const char *p) { std::string s = std::string("/tmp/lemon_fat") + p; FILE *f = fopen(s.c_str(), "rb"); if (f) { fclose(f); return true; } return false; }
  void mkdir(const char *) { system("mkdir -p /tmp/lemon_fat/games"); }
  File open(const char *p, const char *m) { File r; std::string s = std::string("/tmp/lemon_fat") + p; r.f = fopen(s.c_str(), m); return r; } };
static FFatClass FFat;
