#include "wisdom.h"
#include <glib/gstdio.h>
#include <algorithm>
#include <cstring>
#include <cctype>
#include <cstdio>

namespace W {

std::string profile;

static std::string joinProfile(const std::string& base) {
  std::string p = base + "/wisdom";
  if (!profile.empty()) p += "/profiles/" + profile;
  g_mkdir_with_parents(p.c_str(), 0700);
  return p;
}
std::string configDir() { return joinProfile(g_get_user_config_dir()); }
std::string dataDir()   { return joinProfile(g_get_user_data_dir()); }
std::string cacheDir()  { return joinProfile(g_get_user_cache_dir()); }

bool readFile(const std::string& path, std::string& out) {
  gchar* c = nullptr; gsize n = 0;
  if (!g_file_get_contents(path.c_str(), &c, &n, nullptr)) return false;
  out.assign(c, n); g_free(c); return true;
}
bool writeFileAtomic(const std::string& path, const std::string& data) {
  std::string tmp = path + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return false;
  fchmod(fileno(f), 0600);
  bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
  ok = (fclose(f) == 0) && ok;
  if (!ok) { g_unlink(tmp.c_str()); return false; }
  return rename(tmp.c_str(), path.c_str()) == 0;
}

std::string schemeOf(const std::string& url) {
  size_t p = url.find(':');
  if (p == std::string::npos) return "";
  std::string s = url.substr(0, p);
  for (auto& c : s) c = (char)tolower((unsigned char)c);
  return s;
}
std::string hostOf(const std::string& url) {
  size_t p = url.find("://");
  if (p == std::string::npos) return "";
  size_t b = p + 3, e = url.find_first_of("/?#", b);
  std::string a = url.substr(b, e == std::string::npos ? std::string::npos : e - b);
  size_t at = a.rfind('@'); if (at != std::string::npos) a = a.substr(at + 1);
  if (!a.empty() && a[0] == '[') { size_t r = a.find(']'); return a.substr(0, r == std::string::npos ? a.size() : r + 1); }
  size_t c = a.find(':'); if (c != std::string::npos) a = a.substr(0, c);
  for (auto& ch : a) ch = (char)tolower((unsigned char)ch);
  return a;
}
std::string baseDomain(const std::string& host) {
  // crude: last two labels, or three when the second-level is a known short suffix (co.uk, com.au ...)
  std::vector<std::string> parts; size_t s = 0;
  for (size_t i = 0; i <= host.size(); i++)
    if (i == host.size() || host[i] == '.') { parts.push_back(host.substr(s, i - s)); s = i + 1; }
  if (parts.size() <= 2) return host;
  static const char* sl[] = {"co", "com", "org", "net", "gov", "edu", "ac", "ne", "or", "go"};
  std::string sec = parts[parts.size() - 2];
  bool two = parts.back().size() == 2 && std::any_of(std::begin(sl), std::end(sl), [&](const char* x) { return sec == x; });
  size_t n = two ? 3 : 2;
  std::string r;
  for (size_t i = parts.size() - n; i < parts.size(); i++) { if (!r.empty()) r += '.'; r += parts[i]; }
  return r;
}
std::string htmlEscape(const std::string& s) {
  std::string o; o.reserve(s.size());
  for (char c : s) switch (c) { case '&': o += "&amp;"; break; case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '"': o += "&quot;"; break; case '\'': o += "&#39;"; break; default: o += c; }
  return o;
}
std::string urlEncode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF"; std::string o;
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else if (c == ' ') o += '+';
    else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
  }
  return o;
}
std::string urlDecode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) { o += (char)((g_ascii_xdigit_value(s[i + 1]) << 4) | g_ascii_xdigit_value(s[i + 2])); i += 2; }
    else if (s[i] == '+') o += ' ';
    else o += s[i];
  }
  return o;
}
std::string randomToken() {
  std::string t; static const char* h = "0123456789abcdef";
  FILE* f = fopen("/dev/urandom", "rb"); unsigned char b[16] = {0};
  if (f) { if (fread(b, 1, 16, f) != 16) {} fclose(f); }
  for (int i = 0; i < 16; i++) { t += h[b[i] >> 4]; t += h[b[i] & 15]; }
  return t;
}

// ---------- debounced saves ----------
static std::map<std::string, std::pair<guint, std::function<void()>>>& pending() {
  static std::map<std::string, std::pair<guint, std::function<void()>>> m; return m;
}
void saveLater(const std::string& key, std::function<void()> fn, int ms) {
  auto& m = pending();
  auto it = m.find(key);
  if (it != m.end()) g_source_remove(it->second.first);
  std::string k = key;
  guint id = g_timeout_add(ms, [](gpointer p) -> gboolean {
    auto* kk = (std::string*)p; auto& mm = pending(); auto i = mm.find(*kk);
    if (i != mm.end()) { auto f = i->second.second; mm.erase(i); f(); }
    delete kk; return G_SOURCE_REMOVE;
  }, new std::string(k));
  m[key] = {id, fn};
}
void flushSaves() {
  auto& m = pending();
  std::vector<std::function<void()>> fs;
  for (auto& kv : m) { g_source_remove(kv.second.first); fs.push_back(kv.second.second); }
  m.clear();
  for (auto& f : fs) f();
}

// ---------- search engines ----------
const std::vector<Engine>& engines() {
  static std::vector<Engine> e = {
    {"duckduckgo", "DuckDuckGo", "https://duckduckgo.com/?q=%s", "https://duckduckgo.com/ac/?q=%s&type=list"},
    {"brave", "Brave Search", "https://search.brave.com/search?q=%s", ""},
    {"startpage", "Startpage", "https://www.startpage.com/do/search?q=%s", ""},
    {"ecosia", "Ecosia", "https://www.ecosia.org/search?q=%s", ""},
    {"kagi", "Kagi", "https://kagi.com/search?q=%s", ""},
    {"mojeek", "Mojeek", "https://www.mojeek.com/search?q=%s", ""},
    {"google", "Google", "https://www.google.com/search?q=%s", "https://suggestqueries.google.com/complete/search?client=firefox&q=%s"},
    {"bing", "Bing", "https://www.bing.com/search?q=%s", ""},
    {"custom", "Custom (SearXNG etc.)", "", ""},
  };
  return e;
}
std::string searchUrl(const std::string& key, const std::string& q) {
  std::string tmpl;
  for (auto& e : engines()) if (e.key == key) tmpl = e.url;
  if (key == "custom" || tmpl.empty()) tmpl = S.str("customEngine");
  if (tmpl.find("%s") == std::string::npos) tmpl = engines()[0].url;
  size_t p = tmpl.find("%s");
  return tmpl.substr(0, p) + urlEncode(q) + tmpl.substr(p + 2);
}

// ---------- settings ----------
Settings S;

static J defaults() {
  J d = J::obj();
  // appearance
  d["theme"] = "system";            // system | light | dark
  d["accent"] = "#4f7cff";
  d["tabLayout"] = "left";          // left | right | top
  d["sidebarAutoHide"] = false;
  d["sidebarWidth"] = 240;
  d["roomyTabs"] = false;
  d["iconsOnly"] = false;
  d["pageCard"] = true;
  d["tintChrome"] = true;
  d["reduceMotion"] = false;
  d["highContrastTabs"] = false;
  d["dimSleeping"] = true;
  d["showBookmarksBar"] = false;
  d["bookmarksBarOnlyNewTab"] = false;
  d["newTabBackground"] = "gradient";   // none | color | gradient | image
  d["newTabColor"] = "#1b1f2a";
  d["newTabImage"] = "";
  d["newTabTiles"] = true;
  d["newTabClock"] = true;
  d["uiScale"] = 1.0;
  // search / address bar
  d["searchEngine"] = "duckduckgo";
  d["customEngine"] = "";
  d["shiftReturnEngine"] = "brave";
  d["searchSuggestions"] = false;
  d["inlinePredictions"] = true;
  d["returnTakesTop"] = false;
  d["httpsFirst"] = true;
  // tabs
  d["sleepTabs"] = true;
  d["sleepMinutes"] = 15;
  d["closeIdleHours"] = 0;
  d["lazyRestore"] = true;
  d["startWith"] = "restore";        // restore | newtab | home
  d["homePage"] = "wisdom://newtab";
  d["newTabPosition"] = "end";       // end | after
  d["pinsEverySpace"] = false;
  d["closeGoesBack"] = false;
  d["backspaceBack"] = false;
  d["middleClickClose"] = true;
  d["confirmQuit"] = false;
  d["keepWindowOnLastClose"] = false;
  d["linksFromPinsNewTab"] = false;
  // privacy
  d["shield"] = true;
  d["blockBanners"] = true;
  d["stripTrackers"] = true;
  d["gpc"] = true;
  d["fpProtect"] = true;
  d["cookies"] = "no-third";         // all | no-third | none
  d["clearOnExit"] = false;
  d["clearCookiesOnExit"] = false;
  d["webrtc"] = true;
  d["blockAutoplay"] = true;
  d["referrerTrim"] = false;
  d["proxyType"] = "none";           // none | http | socks5 | system
  d["proxyHost"] = "";
  d["proxyPort"] = 0;
  d["savePasswords"] = true;
  d["askPermissions"] = true;
  // memory / performance
  d["memoryMode"] = "lowest";        // lowest (one shared web process) | balanced (one per tab)
  d["pageCache"] = false;
  d["hwAccel"] = "always";           // always | never
  d["smoothScroll"] = true;
  // pages
  d["defaultZoom"] = 100;
  d["minFont"] = 0;
  d["darkenPages"] = false;
  d["spellcheck"] = true;
  d["readerFollowsTheme"] = true;
  d["readerFont"] = "serif";
  d["readerSize"] = 19;
  // downloads
  d["askWhereToSave"] = false;
  d["downloadDir"] = "";
  d["downloadsButton"] = true;
  // float video
  d["floatVideoSize"] = 420;
  // site shortcuts: "yt" -> search url
  J sc = J::obj();
  sc["yt"] = "https://www.youtube.com/results?search_query=%s";
  sc["w"] = "https://en.wikipedia.org/w/index.php?search=%s";
  sc["gh"] = "https://github.com/search?q=%s";
  sc["maps"] = "https://www.openstreetmap.org/search?query=%s";
  d["siteShortcuts"] = sc;
  // spaces
  J sp = J::arr();
  J s0 = J::obj(); s0["name"] = "Home"; s0["color"] = "#4f7cff"; sp.push(s0);
  d["spaces"] = sp;
  d["shortcuts"] = J::obj();
  return d;
}

void Settings::load() {
  v = defaults();
  std::string raw;
  if (readFile(configDir() + "/settings.json", raw)) {
    bool ok; J u = J::parse(raw, &ok);
    if (ok && u.isObj()) for (auto& kv : u.o) v[kv.first] = kv.second;
  }
}
void Settings::save() {
  saveLater("settings", [this] { writeFileAtomic(configDir() + "/settings.json", v.dump(2)); }, 300);
}
std::string Settings::str(const std::string& k) const { return v.str(k); }
bool Settings::on(const std::string& k) const { return v.boolean(k); }
double Settings::num(const std::string& k) const { return v.num(k); }
void Settings::set(const std::string& k, const J& val) {
  v[k] = val; save();
  for (auto& o : observers) o(k);
}

// ---------- site prefs ----------
SitePrefs Sites;
void SitePrefs::load() {
  std::string raw; v = J::obj();
  if (readFile(configDir() + "/sites.json", raw)) { bool ok; J u = J::parse(raw, &ok); if (ok && u.isObj()) v = u; }
}
void SitePrefs::save() { saveLater("sites", [this] { writeFileAtomic(configDir() + "/sites.json", v.dump(2)); }, 500); }
J* SitePrefs::get(const std::string& h) { return v.find(h); }
J& SitePrefs::edit(const std::string& h) { J& r = v[h]; if (!r.isObj()) r = J::obj(); return r; }
std::string SitePrefs::str(const std::string& h, const std::string& k, const std::string& d) const { const J* s = v.find(h); return s ? s->str(k, d) : d; }
bool SitePrefs::boolean(const std::string& h, const std::string& k, bool d) const { const J* s = v.find(h); return s ? s->boolean(k, d) : d; }
double SitePrefs::num(const std::string& h, const std::string& k, double d) const { const J* s = v.find(h); return s ? s->num(k, d) : d; }

// ---------- bookmarks ----------
Bookmarks BM;
void Bookmarks::load() {
  items.clear(); folders.clear(); nextId = 1;
  std::string raw; if (!readFile(dataDir() + "/bookmarks.json", raw)) return;
  bool ok; J j = J::parse(raw, &ok); if (!ok) return;
  if (const J* f = j.find("folders")) for (auto& x : f->a) folders.push_back(x.s);
  if (const J* it = j.find("items")) for (auto& x : it->a) {
    Bookmark b{(int)x.num("id"), x.str("title"), x.str("url"), x.str("folder"), (long)x.num("added")};
    if (b.id >= nextId) nextId = b.id + 1;
    items.push_back(b);
  }
}
void Bookmarks::save() {
  saveLater("bookmarks", [this] {
    J j = J::obj(); J f = J::arr(), it = J::arr();
    for (auto& x : folders) f.push(J(x));
    for (auto& b : items) { J o = J::obj(); o["id"] = b.id; o["title"] = b.title; o["url"] = b.url; o["folder"] = b.folder; o["added"] = (double)b.added; it.push(o); }
    j["folders"] = f; j["items"] = it;
    writeFileAtomic(dataDir() + "/bookmarks.json", j.dump(1));
  }, 400);
}
const Bookmark* Bookmarks::find(const std::string& url) const { for (auto& b : items) if (b.url == url) return &b; return nullptr; }
void Bookmarks::add(const std::string& t, const std::string& u, const std::string& f) {
  if (find(u)) return;
  items.push_back({nextId++, t.empty() ? u : t, u, f, (long)time(nullptr)}); save();
}
void Bookmarks::remove(int id) { items.erase(std::remove_if(items.begin(), items.end(), [&](const Bookmark& b) { return b.id == id; }), items.end()); save(); }
void Bookmarks::removeUrl(const std::string& u) { items.erase(std::remove_if(items.begin(), items.end(), [&](const Bookmark& b) { return b.url == u; }), items.end()); save(); }
void Bookmarks::move(int id, const std::string& f) { for (auto& b : items) if (b.id == id) b.folder = f; save(); }
void Bookmarks::addFolder(const std::string& n) { if (n.empty() || std::find(folders.begin(), folders.end(), n) != folders.end()) return; folders.push_back(n); save(); }
void Bookmarks::removeFolder(const std::string& n) {
  folders.erase(std::remove(folders.begin(), folders.end(), n), folders.end());
  for (auto& b : items) if (b.folder == n) b.folder = "";
  save();
}
std::string Bookmarks::exportHtml() const {
  std::string o = "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n";
  auto line = [&](const Bookmark& b) { o += "<DT><A HREF=\"" + htmlEscape(b.url) + "\" ADD_DATE=\"" + std::to_string(b.added) + "\">" + htmlEscape(b.title) + "</A>\n"; };
  for (auto& f : folders) {
    o += "<DT><H3>" + htmlEscape(f) + "</H3>\n<DL><p>\n";
    for (auto& b : items) if (b.folder == f) line(b);
    o += "</DL><p>\n";
  }
  for (auto& b : items) if (b.folder.empty()) line(b);
  return o + "</DL><p>\n";
}
static std::string unesc(std::string s) {
  struct R { const char* a; const char* b; } r[] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}};
  for (auto& x : r) { size_t p = 0; while ((p = s.find(x.a, p)) != std::string::npos) { s.replace(p, strlen(x.a), x.b); p += strlen(x.b); } }
  return s;
}
int Bookmarks::importHtml(const std::string& html) {
  // Netscape bookmark format (Firefox, Chrome, Edge, Brave, Safari exports)
  int n = 0; std::vector<std::string> stack; std::string cur;
  std::string low = html; for (auto& c : low) c = (char)tolower((unsigned char)c);
  size_t p = 0;
  while (p < low.size()) {
    size_t lt = low.find('<', p); if (lt == std::string::npos) break;
    if (low.compare(lt, 4, "<h3") == 0) {
      size_t gt = low.find('>', lt), end = low.find("</h3>", gt);
      if (gt == std::string::npos || end == std::string::npos) break;
      cur = unesc(html.substr(gt + 1, end - gt - 1)); addFolder(cur); p = end;
    } else if (low.compare(lt, 3, "<a ") == 0) {
      size_t gt = low.find('>', lt), end = low.find("</a>", gt);
      if (gt == std::string::npos || end == std::string::npos) break;
      std::string tag = html.substr(lt, gt - lt), tl = low.substr(lt, gt - lt);
      size_t h = tl.find("href=\"");
      if (h != std::string::npos) {
        size_t e = tag.find('"', h + 6);
        if (e != std::string::npos) {
          std::string u = unesc(tag.substr(h + 6, e - h - 6));
          std::string sch = schemeOf(u);
          if (sch == "http" || sch == "https") { size_t before = items.size(); add(unesc(html.substr(gt + 1, end - gt - 1)), u, cur); if (items.size() > before) n++; }
        }
      }
      p = end;
    } else if (low.compare(lt, 5, "</dl>") == 0) { cur = ""; p = lt + 5; }
    else p = lt + 1;
  }
  save(); return n;
}
static void walkChrome(Bookmarks& b, const J& node, const std::string& folder, int& n, int depth) {
  if (depth > 32) return;
  std::string type = node.str("type");
  if (type == "url") {
    std::string u = node.str("url"), s = schemeOf(u);
    if (s == "http" || s == "https") { size_t before = b.items.size(); b.add(node.str("name"), u, folder); if (b.items.size() > before) n++; }
  } else if (const J* ch = node.find("children")) {
    std::string f = folder;
    if (type == "folder" && !node.str("name").empty()) { f = node.str("name"); b.addFolder(f); }
    for (auto& c : ch->a) walkChrome(b, c, f, n, depth + 1);
  }
}
int Bookmarks::importChromeJson(const std::string& raw) {
  bool ok; J j = J::parse(raw, &ok); if (!ok) return 0;
  int n = 0;
  if (const J* r = j.find("roots")) for (auto& kv : r->o) if (kv.second.isObj()) walkChrome(*this, kv.second, "", n, 0);
  save(); return n;
}

// ---------- history ----------
History Hist;
void History::load() {
  items.clear(); index.clear();
  std::string raw; if (!readFile(dataDir() + "/history.tsv", raw)) return;
  size_t p = 0;
  while (p < raw.size()) {
    size_t e = raw.find('\n', p); if (e == std::string::npos) e = raw.size();
    std::string line = raw.substr(p, e - p); p = e + 1;
    size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) continue;
    long t = atol(line.substr(0, a).c_str());
    std::string url = line.substr(a + 1, b - a - 1), title = line.substr(b + 1);
    auto it = index.find(url);
    if (it == index.end()) { index[url] = items.size(); items.push_back({url, title, t, 1}); }
    else { auto& h = items[it->second]; h.last = std::max(h.last, t); h.visits++; if (!title.empty()) h.title = title; }
  }
}
static std::string clean(std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }
void History::visit(const std::string& url, const std::string& title) {
  std::string sch = schemeOf(url);
  if (sch != "http" && sch != "https") return;
  long t = time(nullptr);
  auto it = index.find(url);
  if (it == index.end()) { index[url] = items.size(); items.push_back({url, clean(title), t, 1}); }
  else { auto& h = items[it->second]; h.last = t; h.visits++; if (!title.empty()) h.title = clean(title); }
  FILE* f = fopen((dataDir() + "/history.tsv").c_str(), "ab");
  if (f) { fchmod(fileno(f), 0600); fprintf(f, "%ld\t%s\t%s\n", t, url.c_str(), clean(title).c_str()); fclose(f); }
}
void History::setTitle(const std::string& url, const std::string& title) {
  auto it = index.find(url); if (it != index.end() && !title.empty()) items[it->second].title = clean(title);
}
void History::compact() {
  std::string o;
  std::vector<const HistEntry*> v; for (auto& h : items) v.push_back(&h);
  std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->last > b->last; });
  if (v.size() > 20000) v.resize(20000);
  std::reverse(v.begin(), v.end());
  for (auto* h : v) o += std::to_string(h->last) + "\t" + h->url + "\t" + h->title + "\n";
  writeFileAtomic(dataDir() + "/history.tsv", o);
}
void History::remove(const std::string& url) {
  items.erase(std::remove_if(items.begin(), items.end(), [&](const HistEntry& h) { return h.url == url; }), items.end());
  index.clear(); for (size_t i = 0; i < items.size(); i++) index[items[i].url] = i;
  compact();
}
void History::clear() { items.clear(); index.clear(); writeFileAtomic(dataDir() + "/history.tsv", ""); }
void History::clearSince(long t) {
  items.erase(std::remove_if(items.begin(), items.end(), [&](const HistEntry& h) { return h.last >= t; }), items.end());
  index.clear(); for (size_t i = 0; i < items.size(); i++) index[items[i].url] = i;
  compact();
}
static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::vector<const HistEntry*> History::search(const std::string& q, size_t max) const {
  std::vector<const HistEntry*> out;
  std::string ql = lower(q);
  std::vector<std::string> words; { size_t s = 0; for (size_t i = 0; i <= ql.size(); i++) if (i == ql.size() || ql[i] == ' ') { if (i > s) words.push_back(ql.substr(s, i - s)); s = i + 1; } }
  for (auto& h : items) {
    std::string hay = lower(h.url + " " + h.title); bool all = true;
    for (auto& w : words) if (hay.find(w) == std::string::npos) { all = false; break; }
    if (all) out.push_back(&h);
  }
  std::sort(out.begin(), out.end(), [](auto* a, auto* b) {
    double sa = a->visits * 2.0 + a->last / 86400.0, sb = b->visits * 2.0 + b->last / 86400.0; return sa > sb; });
  if (out.size() > max) out.resize(max);
  return out;
}
std::string History::complete(const std::string& typed) const {
  if (typed.size() < 2) return "";
  std::string t = lower(typed), best; int bv = -1;
  for (auto& h : items) {
    std::string u = lower(h.url);
    size_t b = u.find("://"); std::string rest = b == std::string::npos ? u : u.substr(b + 3);
    if (rest.compare(0, 4, "www.") == 0) rest = rest.substr(4);
    if (rest.compare(0, t.size(), t) == 0 && h.visits > bv) { bv = h.visits; best = rest; }
  }
  if (best.empty()) return "";
  if (best.back() == '/') best.pop_back();
  return best.size() > t.size() ? best : "";
}

}  // namespace W
