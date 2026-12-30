// Lo justo de Arduino para compilar en el PC los ficheros del firmware sin hardware (aprs.cpp,
// digi.cpp, kiss.cpp). Solo para las pruebas: tools/prueba_admin.py
#pragma once
#define _USE_MATH_DEFINES
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#if defined(_MSC_VER)
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif

extern uint32_t ahora;  // la pone cada prueba
inline uint32_t millis() { return ahora; }
#if defined(_WIN32) || !defined(__APPLE__)
inline size_t pc_strlcpy(char* d, const char* s, size_t n) {
  size_t l = strlen(s);
  if (n) { size_t k = l < n - 1 ? l : n - 1; memcpy(d, s, k); d[k] = 0; }
  return l;
}
#define strlcpy pc_strlcpy
#endif

class String {
  std::string s_;
 public:
  String() {}
  String(const char* s) : s_(s ? s : "") {}
  String(const std::string& s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(int v) : s_(std::to_string(v)) {}
  String(unsigned v) : s_(std::to_string(v)) {}
  String(long v) : s_(std::to_string(v)) {}
  String(unsigned long v) : s_(std::to_string(v)) {}
  unsigned length() const { return (unsigned)s_.size(); }
  const char* c_str() const { return s_.c_str(); }
  char operator[](size_t i) const { return i < s_.size() ? s_[i] : 0; }
  char& operator[](size_t i) { static char no; return i < s_.size() ? s_[i] : (no = 0); }
  String& operator+=(const String& o) { s_ += o.s_; return *this; }
  String& operator+=(char c) { s_ += c; return *this; }
  friend String operator+(const String& a, const String& b) { return String(a.s_ + b.s_); }
  friend String operator+(const String& a, const char* b) { return String(a.s_ + b); }
  friend String operator+(const char* a, const String& b) { return String(a + b.s_); }
  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* o) const { return s_ == o; }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  int indexOf(char c, unsigned from = 0) const { return pos(s_.find(c, from)); }
  int indexOf(const char* c, unsigned from = 0) const { return pos(s_.find(c, from)); }
  int lastIndexOf(char c) const { return pos(s_.rfind(c)); }
  // Como el de Arduino: con los extremos al revés, los cambia; fuera, recorta
  String substring(unsigned a) const { return substring(a, length()); }
  String substring(unsigned a, unsigned b) const {
    if (a > b) { unsigned t = a; a = b; b = t; }
    if (a >= length()) return String();
    return String(s_.substr(a, (b > length() ? length() : b) - a));
  }
  bool startsWith(const char* p) const { return !s_.compare(0, strlen(p), p); }
  bool endsWith(const char* p) const { size_t n = strlen(p); return s_.size() >= n && !s_.compare(s_.size() - n, n, p); }
  void remove(unsigned i) { if (i < s_.size()) s_.erase(i); }
  void trim() {
    while (s_.size() && isspace((unsigned char)s_.back())) s_.pop_back();
    size_t i = 0;
    while (i < s_.size() && isspace((unsigned char)s_[i])) ++i;
    s_.erase(0, i);
  }
  void toUpperCase() { for (auto& c : s_) c = (char)toupper((unsigned char)c); }
  bool equalsIgnoreCase(const String& o) const { return s_.size() == o.s_.size() && !strcasecmp(c_str(), o.c_str()); }
  long toInt() const { return atol(c_str()); }
 private:
  static int pos(size_t p) { return p == std::string::npos ? -1 : (int)p; }
};
