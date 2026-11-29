// Wisdom: shared declarations.
#pragma once
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <ctime>
#include <glib.h>
#include "json.h"

#define WISDOM_VERSION "0.1.0"

namespace W {

// ---------- paths ----------
extern std::string profile;                 // "" = default
std::string configDir();                    // ~/.config/wisdom[/profile]
std::string dataDir();                      // ~/.local/share/wisdom[/profile]
std::string cacheDir();                     // ~/.cache/wisdom[/profile]
bool readFile(const std::string& path, std::string& out);
bool writeFileAtomic(const std::string& path, const std::string& data);
std::string hostOf(const std::string& url); // lowercased host, "" if none
std::string schemeOf(const std::string& url);
std::string baseDomain(const std::string& host); // crude eTLD+1
std::string htmlEscape(const std::string& s);
std::string urlEncode(const std::string& s);
std::string urlDecode(const std::string& s);
std::string randomToken();

// ---------- debounced saver ----------
void saveLater(const std::string& key, std::function<void()> fn, int ms = 800);
void flushSaves();

// ---------- settings ----------
struct Settings {
  J v;
  std::vector<std::function<void(const std::string&)>> observers;
  void load();
  void save();
  std::string str(const std::string& k) const;
  bool on(const std::string& k) const;
  double num(const std::string& k) const;
  void set(const std::string& k, const J& val);
  const J& all() const { return v; }
};
extern Settings S;

// search engines
struct Engine { std::string key, name, url, suggest; };
const std::vector<Engine>& engines();
std::string searchUrl(const std::string& engineKey, const std::string& query);

// ---------- site preferences ----------
struct SitePrefs {
  J v;  // host -> object
  void load();
  void save();
  J* get(const std::string& host);
  J& edit(const std::string& host);
  std::string str(const std::string& host, const std::string& k, const std::string& d = "") const;
  bool boolean(const std::string& host, const std::string& k, bool d) const;
  double num(const std::string& host, const std::string& k, double d) const;
};
extern SitePrefs Sites;

// ---------- bookmarks ----------
struct Bookmark { int id; std::string title, url, folder; long added; };
struct Bookmarks {
  std::vector<Bookmark> items;
  std::vector<std::string> folders;
  int nextId = 1;
  void load();
  void save();
  const Bookmark* find(const std::string& url) const;
  void add(const std::string& title, const std::string& url, const std::string& folder = "");
  void remove(int id);
  void removeUrl(const std::string& url);
  void move(int id, const std::string& folder);
  void addFolder(const std::string& name);
  void removeFolder(const std::string& name);
  std::string exportHtml() const;
  int importHtml(const std::string& html);
  int importChromeJson(const std::string& json);
};
extern Bookmarks BM;

// ---------- history ----------
struct HistEntry { std::string url, title; long last; int visits; };
struct History {
  std::vector<HistEntry> items;  // unique by url
  std::map<std::string, size_t> index;
  void load();
  void visit(const std::string& url, const std::string& title);
  void setTitle(const std::string& url, const std::string& title);
  void remove(const std::string& url);
  void clear();
  void clearSince(long t);
  std::vector<const HistEntry*> search(const std::string& q, size_t max) const;
  std::string complete(const std::string& typed) const;  // inline prediction (host/url)
  void compact();
};
extern History Hist;

// ---------- downloads (persisted list) ----------
struct DownloadRec { int id; std::string name, url, path; long time; long size; bool done; bool failed; };

}  // namespace W
