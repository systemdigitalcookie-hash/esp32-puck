#pragma once
// in-memory NVS stand-in for the host sim
#include <map>
#include <string>
#include <vector>
#include <stdint.h>
#include <string.h>
typedef enum { PT_I8, PT_U8, PT_I16, PT_U16, PT_I32, PT_U32, PT_I64, PT_U64, PT_STR, PT_BLOB, PT_INVALID } PreferenceType;
struct SimNvsVal { PreferenceType t; std::vector<uint8_t> b; };
static std::map<std::string, SimNvsVal> &sim_nvs() { static std::map<std::string, SimNvsVal> m; return m; }
class Preferences {
  std::string ns; bool open = false;
  std::string k(const char *key) const { return ns + "/" + key; }
  template <typename T> size_t put(const char *key, T v, PreferenceType t) { SimNvsVal x; x.t = t; x.b.resize(sizeof v); memcpy(x.b.data(), &v, sizeof v); sim_nvs()[k(key)] = x; return sizeof v; }
  template <typename T> T get(const char *key, T d) const { auto it = sim_nvs().find(k(key)); if (it == sim_nvs().end() || it->second.b.size() != sizeof(T)) return d; T v; memcpy(&v, it->second.b.data(), sizeof v); return v; }
 public:
  bool begin(const char *n, bool = false) { ns = n; open = true; return true; }
  void end() { open = false; }
  bool isKey(const char *key) { return sim_nvs().count(k(key)) > 0; }
  PreferenceType getType(const char *key) { auto it = sim_nvs().find(k(key)); return it == sim_nvs().end() ? PT_INVALID : it->second.t; }
  bool remove(const char *key) { return sim_nvs().erase(k(key)) > 0; }
  bool clear() { for (auto it = sim_nvs().begin(); it != sim_nvs().end();) if (it->first.rfind(ns + "/", 0) == 0) it = sim_nvs().erase(it); else ++it; return true; }
  size_t putUInt(const char *key, uint32_t v) { return put(key, v, PT_U32); } uint32_t getUInt(const char *key, uint32_t d = 0) { return get(key, d); }
  size_t putInt(const char *key, int32_t v) { return put(key, v, PT_I32); } int32_t getInt(const char *key, int32_t d = 0) { return get(key, d); }
  size_t putUChar(const char *key, uint8_t v) { return put(key, v, PT_U8); } uint8_t getUChar(const char *key, uint8_t d = 0) { return get(key, d); }
  size_t putChar(const char *key, int8_t v) { return put(key, v, PT_I8); } int8_t getChar(const char *key, int8_t d = 0) { return get(key, d); }
  size_t putUShort(const char *key, uint16_t v) { return put(key, v, PT_U16); } uint16_t getUShort(const char *key, uint16_t d = 0) { return get(key, d); }
  size_t putShort(const char *key, int16_t v) { return put(key, v, PT_I16); } int16_t getShort(const char *key, int16_t d = 0) { return get(key, d); }
  size_t putBool(const char *key, bool v) { return put(key, (uint8_t)v, PT_U8); } bool getBool(const char *key, bool d = false) { return get(key, (uint8_t)d); }
  size_t putBytes(const char *key, const void *v, size_t n) { SimNvsVal x; x.t = PT_BLOB; x.b.assign((const uint8_t *)v, (const uint8_t *)v + n); sim_nvs()[k(key)] = x; return n; }
  size_t getBytesLength(const char *key) { auto it = sim_nvs().find(k(key)); return it == sim_nvs().end() ? 0 : it->second.b.size(); }
  size_t getBytes(const char *key, void *v, size_t n) { auto it = sim_nvs().find(k(key)); if (it == sim_nvs().end() || it->second.b.size() > n) return 0; memcpy(v, it->second.b.data(), it->second.b.size()); return it->second.b.size(); }
};
