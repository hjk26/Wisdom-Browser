// Tiny JSON value, parser and writer. No dependencies.
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <cstdlib>
#include <cstdio>
#include <cmath>

struct J {
  enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<J> a;
  std::vector<std::pair<std::string, J>> o;

  J() {}
  J(bool v) : t(Bool), b(v) {}
  J(int v) : t(Num), n(v) {}
  J(long v) : t(Num), n((double)v) {}
  J(double v) : t(Num), n(v) {}
  J(const char* v) : t(Str), s(v) {}
  J(const std::string& v) : t(Str), s(v) {}
  static J arr() { J j; j.t = Arr; return j; }
  static J obj() { J j; j.t = Obj; return j; }

  bool isObj() const { return t == Obj; }
  bool isArr() const { return t == Arr; }
  bool isStr() const { return t == Str; }

  J* find(const std::string& k) {
    for (auto& p : o) if (p.first == k) return &p.second;
    return nullptr;
  }
  const J* find(const std::string& k) const {
    for (auto& p : o) if (p.first == k) return &p.second;
    return nullptr;
  }
  J& operator[](const std::string& k) {
    if (t != Obj) { *this = obj(); }
    if (J* f = find(k)) return *f;
    o.emplace_back(k, J());
    return o.back().second;
  }
  void erase(const std::string& k) {
    for (size_t i = 0; i < o.size(); i++) if (o[i].first == k) { o.erase(o.begin() + i); return; }
  }
  void push(const J& v) { if (t != Arr) *this = arr(); a.push_back(v); }

  std::string str(const std::string& k, const std::string& d = "") const {
    const J* f = find(k); return (f && f->t == Str) ? f->s : d;
  }
  double num(const std::string& k, double d = 0) const {
    const J* f = find(k); return (f && f->t == Num) ? f->n : d;
  }
  bool boolean(const std::string& k, bool d = false) const {
    const J* f = find(k); return (f && f->t == Bool) ? f->b : d;
  }

  static void esc(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (c < 0x20) { char buf[8]; snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
          else out += (char)c;
      }
    }
    out += '"';
  }

  void dump(std::string& out, int ind = -1, int lvl = 0) const {
    auto nl = [&](int l) { if (ind >= 0) { out += '\n'; out.append((size_t)l * ind, ' '); } };
    switch (t) {
      case Null: out += "null"; break;
      case Bool: out += b ? "true" : "false"; break;
      case Num: {
        char buf[40];
        if (n == std::floor(n) && std::fabs(n) < 1e15) snprintf(buf, sizeof buf, "%.0f", n);
        else snprintf(buf, sizeof buf, "%.10g", n);
        out += buf; break;
      }
      case Str: esc(out, s); break;
      case Arr:
        out += '[';
        for (size_t i = 0; i < a.size(); i++) { if (i) out += ','; nl(lvl + 1); a[i].dump(out, ind, lvl + 1); }
        if (!a.empty()) nl(lvl);
        out += ']'; break;
      case Obj:
        out += '{';
        for (size_t i = 0; i < o.size(); i++) {
          if (i) out += ',';
          nl(lvl + 1); esc(out, o[i].first); out += ind >= 0 ? ": " : ":"; o[i].second.dump(out, ind, lvl + 1);
        }
        if (!o.empty()) nl(lvl);
        out += '}'; break;
    }
  }
  std::string dump(int ind = -1) const { std::string r; dump(r, ind); return r; }

  // ---- parser ----
  static J parse(const std::string& src, bool* ok = nullptr) {
    size_t p = 0; bool good = true;
    J v = parseVal(src, p, good, 0);
    ws(src, p);
    if (p != src.size()) good = false;
    if (ok) *ok = good;
    return good ? v : J();
  }
 private:
  static void ws(const std::string& s, size_t& p) { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\t' || s[p] == '\r')) p++; }
  static unsigned hex4(const std::string& t) { unsigned v = 0; for (char c : t) { v <<= 4; if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; } return v; }
  static void utf8(std::string& o, unsigned cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
  }
  static bool parseStr(const std::string& s, size_t& p, std::string& out) {
    if (p >= s.size() || s[p] != '"') return false;
    p++;
    while (p < s.size() && s[p] != '"') {
      char c = s[p++];
      if (c != '\\') { out += c; continue; }
      if (p >= s.size()) return false;
      char e = s[p++];
      switch (e) {
        case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break;
        case 'b': out += '\b'; break; case 'f': out += '\f'; break;
        case 'u': {
          if (p + 4 > s.size()) return false;
          unsigned cp = hex4(s.substr(p, 4)); p += 4;
          if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
            unsigned lo = hex4(s.substr(p + 2, 4));
            if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
          }
          utf8(out, cp); break;
        }
        default: out += e;
      }
    }
    if (p >= s.size()) return false;
    p++; return true;
  }
  static J parseVal(const std::string& s, size_t& p, bool& ok, int depth) {
    if (depth > 64) { ok = false; return J(); }
    ws(s, p);
    if (p >= s.size()) { ok = false; return J(); }
    char c = s[p];
    if (c == '{') {
      J r = obj(); p++; ws(s, p);
      if (p < s.size() && s[p] == '}') { p++; return r; }
      while (ok) {
        ws(s, p); std::string k;
        if (!parseStr(s, p, k)) { ok = false; break; }
        ws(s, p); if (p >= s.size() || s[p] != ':') { ok = false; break; } p++;
        J v = parseVal(s, p, ok, depth + 1); if (!ok) break;
        r.o.emplace_back(k, v);
        ws(s, p);
        if (p < s.size() && s[p] == ',') { p++; continue; }
        if (p < s.size() && s[p] == '}') { p++; break; }
        ok = false;
      }
      return r;
    }
    if (c == '[') {
      J r = arr(); p++; ws(s, p);
      if (p < s.size() && s[p] == ']') { p++; return r; }
      while (ok) {
        J v = parseVal(s, p, ok, depth + 1); if (!ok) break;
        r.a.push_back(v); ws(s, p);
        if (p < s.size() && s[p] == ',') { p++; continue; }
        if (p < s.size() && s[p] == ']') { p++; break; }
        ok = false;
      }
      return r;
    }
    if (c == '"') { std::string v; if (!parseStr(s, p, v)) { ok = false; return J(); } return J(v); }
    if (s.compare(p, 4, "true") == 0) { p += 4; return J(true); }
    if (s.compare(p, 5, "false") == 0) { p += 5; return J(false); }
    if (s.compare(p, 4, "null") == 0) { p += 4; return J(); }
    char* end = nullptr; double d = strtod(s.c_str() + p, &end);
    if (end == s.c_str() + p) { ok = false; return J(); }
    p = (size_t)(end - s.c_str()); return J(d);
  }
};
