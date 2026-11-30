// Wisdom: the wisdom:// scheme (internal pages, favicons, background, floating video) and the page API.
// Pages talk to the browser with GET wisdom://api/<cmd>?t=<per-launch token>&d=<json>.
// A call is honoured only when the token matches AND the asking web view is showing a wisdom:// page.
#include "app.h"
#include <glib/gstdio.h>
#include <gio/gdesktopappinfo.h>
#include <libsoup/soup.h>
#include <algorithm>

namespace W {

static std::string param(const std::string& query, const std::string& key) {
  size_t s = 0;
  while (s <= query.size()) {
    size_t e = query.find('&', s); if (e == std::string::npos) e = query.size();
    std::string kv = query.substr(s, e - s); size_t eq = kv.find('=');
    if (kv.substr(0, eq) == key) return eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
    s = e + 1;
  }
  return "";
}

static bool safeHost(const std::string& h) {
  if (h.empty() || h.size() > 253) return false;
  for (char c : h) if (!(isalnum((unsigned char)c) || c == '.' || c == '-')) return false;
  return true;
}

static void openUri(const std::string& path) {
  gchar* u = g_filename_to_uri(path.c_str(), nullptr, nullptr);
  if (u) { g_app_info_launch_default_for_uri(u, nullptr, nullptr); g_free(u); }
}

static J ok() { J j = J::obj(); j["ok"] = true; return j; }
static J err(const std::string& m) { J j = J::obj(); j["error"] = m; return j; }

// ------------------------------------------------------------------ API
void apiCall(const std::string& cmd, const J& a, std::function<void(J)> reply) {
  Browser& b = *B;
  if (cmd == "go") {  // new tab page search box
    std::string in = a.str("input"); if (in.empty()) { reply(ok()); return; }
    if (b.cur) b.navigate(b.cur, in);
    reply(ok()); return;
  }
  if (cmd == "set") {
    std::string k = a.str("k");
    if (k == "spaces" || k == "shortcuts" || k == "siteShortcuts") { reply(err("not allowed")); return; }
    const J* old = S.v.find(k); const J* nv = a.find("v");
    if (!old || !nv) { reply(err("unknown setting")); return; }
    if (old->t != nv->t) { reply(err("wrong type")); return; }
    S.set(k, *nv); reply(ok()); return;
  }
  // ---- site shortcuts
  if (cmd == "sitesc.list") { J r = J::obj(); r["items"] = S.v["siteShortcuts"]; reply(r); return; }
  if (cmd == "sitesc.set") {
    std::string k = a.str("k"), u = a.str("u");
    for (char c : k) if (!isalnum((unsigned char)c)) { reply(err("Use letters and digits only.")); return; }
    if (k.empty() || u.find("%s") == std::string::npos || (u.compare(0, 8, "https://") != 0 && u.compare(0, 7, "http://") != 0)) { reply(err("Needs a name and an https:// address containing %s.")); return; }
    J sc = S.v["siteShortcuts"]; sc[k] = u; S.set("siteShortcuts", sc); reply(ok()); return;
  }
  if (cmd == "sitesc.remove") { J sc = S.v["siteShortcuts"]; sc.erase(a.str("k")); S.set("siteShortcuts", sc); reply(ok()); return; }
  // ---- keyboard shortcuts
  if (cmd == "shortcuts.list") {
    J r = J::obj(); J items = J::arr();
    for (auto& act : b.acts) {
      J o = J::obj(); o["action"] = act->name; o["label"] = act->label; o["def"] = act->def;
      o["accel"] = S.v["shortcuts"].str(act->name, act->def); items.push(o);
    }
    r["items"] = items; reply(r); return;
  }
  if (cmd == "shortcuts.set") {
    std::string action = a.str("action"), accel = a.str("accel");
    if (shortcutDefaultFor(action).empty() && std::none_of(b.acts.begin(), b.acts.end(), [&](auto& x) { return x->name == action; })) { reply(err("unknown action")); return; }
    size_t s = 0;
    for (size_t i = 0; i <= accel.size(); i++) if (i == accel.size() || accel[i] == ' ') {
      if (i > s) { std::string p = accel.substr(s, i - s); guint key = 0; GdkModifierType m; if (!gtk_accelerator_parse(p.c_str(), &key, &m) || !key) { reply(err("Not a valid shortcut: " + p)); return; } }
      s = i + 1;
    }
    J sc = S.v["shortcuts"]; sc[action] = accel; S.set("shortcuts", sc); b.applyAccels(); reply(ok()); return;
  }
  if (cmd == "shortcuts.reset") { J sc = S.v["shortcuts"]; sc.erase(a.str("action")); S.set("shortcuts", sc); b.applyAccels(); reply(ok()); return; }
  // ---- per-site data
  if (cmd == "sites.list") {
    J items = J::arr();
    for (auto& kv : Sites.v.o) {
      J tags = J::arr();
      for (auto& p : kv.second.o) {
        const std::string& k = p.first;
        if (k == "hide") continue;
        std::string v = p.second.t == J::Str ? p.second.s : p.second.t == J::Bool ? (p.second.b ? "on" : "off") : p.second.t == J::Num ? std::to_string((int)(p.second.n * (k == "zoom" ? 100 : 1))) : "";
        if (k == "zoom") v += "%";
        if (k.compare(0, 5, "perm:") == 0) tags.push(J(k.substr(5) + ": " + v));
        else if (k == "css") tags.push(J("custom CSS"));
        else tags.push(J(k + ": " + v));
      }
      if (tags.a.empty()) continue;
      J o = J::obj(); o["host"] = kv.first; o["tags"] = tags; items.push(o);
    }
    J r = J::obj(); r["items"] = items; reply(r); return;
  }
  if (cmd == "sites.remove") {
    std::string h = a.str("host"); J* s = Sites.get(h);
    if (s) { J keep = J::obj(); if (const J* hide = s->find("hide")) keep["hide"] = *hide; if (keep.o.empty()) Sites.v.erase(h); else *s = keep; Sites.save(); b.rebuildContentRules(); }
    reply(ok()); return;
  }
  if (cmd == "hidden.list") {
    J items = J::arr();
    for (auto& kv : Sites.v.o) if (const J* h = kv.second.find("hide")) for (auto& s : h->a) if (s.isStr()) { J o = J::obj(); o["host"] = kv.first; o["selector"] = s.s; items.push(o); }
    J r = J::obj(); r["items"] = items; reply(r); return;
  }
  if (cmd == "hidden.remove") {
    std::string h = a.str("host"), sel = a.str("selector"); J* s = Sites.get(h);
    if (s) if (J* arr = s->find("hide")) {
      for (size_t i = 0; i < arr->a.size(); i++) if (arr->a[i].s == sel) { arr->a.erase(arr->a.begin() + i); break; }
      if (arr->a.empty()) s->erase("hide");
      if (s->o.empty()) Sites.v.erase(h);
      Sites.save(); b.rebuildContentRules();
    }
    reply(ok()); return;
  }
  // ---- passwords (system keyring)
  if (cmd == "pw.list") {
    J r = J::obj();
    if (!vaultAvailable()) { r["available"] = false; reply(r); return; }
    J items = J::arr();
    for (auto& c : vaultAll()) { J o = J::obj(); o["origin"] = c.origin; o["user"] = c.user; items.push(o); }
    r["items"] = items; reply(r); return;
  }
  if (cmd == "pw.copy") {
    std::string pw = vaultPassword(a.str("origin"), a.str("user"));
    if (!pw.empty()) {
      gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), pw.c_str());
      int secs = (int)S.num("clipboardClearSeconds"); if (secs <= 0) secs = 45;
      std::string copy = pw;
      g_timeout_add_seconds(secs, [](gpointer p) -> gboolean {
        auto* s = (std::string*)p;
        // only clear if the clipboard still holds our password
        auto* cb = gdk_display_get_clipboard(gdk_display_get_default());
        gdk_clipboard_read_text_async(cb, nullptr, [](GObject* o, GAsyncResult* r, gpointer d) {
          auto* s = (std::string*)d; GError* e = nullptr;
          char* t = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(o), r, &e); if (e) g_error_free(e);
          if (t && *s == t) gdk_clipboard_set_text(GDK_CLIPBOARD(o), "");
          g_free(t); delete s;
        }, new std::string(*s));
        delete s; return G_SOURCE_REMOVE;
      }, new std::string(copy));
    }
    reply(ok()); return;
  }
  if (cmd == "pw.remove") { vaultRemove(a.str("origin"), a.str("user")); reply(ok()); return; }
  // ---- spaces
  if (cmd == "spaces.list") { J r = J::obj(); r["items"] = S.v["spaces"]; reply(r); return; }
  if (cmd == "spaces.add") {
    J sp = S.v["spaces"]; if (sp.a.size() >= 9) { reply(err("At most nine spaces.")); return; }
    static const char* cols[] = {"#e5534b", "#3fb950", "#d29922", "#a371f7", "#39c5cf", "#f778ba"};
    J o = J::obj(); std::string n = a.str("name", "Space"); if (n.size() > 40) n.resize(40);
    o["name"] = n; o["color"] = cols[sp.a.size() % 6]; sp.push(o);
    S.set("spaces", sp); b.applyCss(); b.refreshSpaces(); reply(ok()); return;
  }
  if (cmd == "spaces.edit") {
    J sp = S.v["spaces"]; int i = (int)a.num("i", -1); std::string f = a.str("f"), v = a.str("v");
    if (i < 0 || i >= (int)sp.a.size() || (f != "name" && f != "color")) { reply(err("bad request")); return; }
    if (f == "color") { bool good = v.size() == 7 && v[0] == '#'; for (size_t k = 1; good && k < 7; k++) good = isxdigit((unsigned char)v[k]); if (!good) { reply(err("bad colour")); return; } }
    if (f == "name") { if (v.empty()) v = "Space"; if (v.size() > 40) v.resize(40); }
    sp.a[i][f] = v; S.set("spaces", sp); b.applyCss(); b.refreshSpaces(); reply(ok()); return;
  }
  if (cmd == "spaces.remove") {
    J sp = S.v["spaces"]; int i = (int)a.num("i", -1);
    if (i < 0 || i >= (int)sp.a.size() || sp.a.size() < 2) { reply(err("cannot remove")); return; }
    std::vector<Tab*> doomed; for (Tab* t : b.tabs) if (t->space == i) doomed.push_back(t);
    for (Tab* t : doomed) { t->pinned = false; t->splitWith = 0; }
    for (Tab* t : doomed) b.closeTab(t, false);
    for (Tab* t : b.tabs) if (t->space > i) t->space--;
    sp.a.erase(sp.a.begin() + i);
    S.set("spaces", sp); b.applyCss();
    int target = std::min(i, (int)sp.a.size() - 1);
    b.switchSpace(target); b.refreshSpaces(); b.saveSession(); reply(ok()); return;
  }
  // ---- history / bookmarks
  if (cmd == "history.remove") { Hist.remove(a.str("url")); reply(ok()); return; }
  if (cmd == "history.clear") {
    long secs = (long)a.num("secs", 0);
    if (secs <= 0) Hist.clear(); else Hist.clearSince((long)time(nullptr) - secs);
    reply(ok()); return;
  }
  if (cmd == "bm.remove") { BM.remove((int)a.num("id")); b.updateBookmarksBar(); b.updateToolbar(); reply(ok()); return; }
  if (cmd == "bm.folder") { std::string n = a.str("name"); if (!n.empty()) BM.addFolder(n); b.updateBookmarksBar(); reply(ok()); return; }
  if (cmd == "bm.rmfolder") { BM.removeFolder(a.str("name")); b.updateBookmarksBar(); reply(ok()); return; }
  if (cmd == "bm.move") { BM.move((int)a.num("id"), a.str("folder")); b.updateBookmarksBar(); reply(ok()); return; }
  if (cmd == "bm.import") {
    b.pickFile("Import bookmarks", false, "", [reply](const std::string& path) {
      if (path.empty()) { reply(J::obj()); return; }
      std::string raw; if (!readFile(path, raw) || raw.size() > 64u * 1024 * 1024) { reply(err("Could not read that file.")); return; }
      int n = 0; size_t p = raw.find_first_not_of(" \t\r\n");
      if (p != std::string::npos && raw[p] == '{') n = BM.importChromeJson(raw); else n = BM.importHtml(raw);
      B->updateBookmarksBar(); B->updateToolbar();
      J r = J::obj(); r["n"] = n; reply(r);
    });
    return;
  }
  if (cmd == "bm.export") {
    b.pickFile("Export bookmarks", true, "wisdom-bookmarks.html", [reply](const std::string& path) {
      if (!path.empty() && !writeFileAtomic(path, BM.exportHtml())) B->toast("Could not write that file.");
      reply(ok());
    });
    return;
  }
  // ---- your data
  if (cmd == "data.info") {
    J r = J::obj(); r["bookmarks"] = (int)BM.items.size(); r["history"] = (int)Hist.items.size();
    r["blockdomains"] = (int)shieldDomainCount();
    std::string raw, list = configDir() + "/blocklist.txt";
    r["userlist"] = readFile(list, raw) ? (int)std::count(raw.begin(), raw.end(), '\n') + 1 : 0;
    reply(r); return;
  }
  if (cmd == "privacy.info") {
    struct Ctx { std::function<void(const J&)> reply; J base; };
    Ctx* c = new Ctx{reply, J::obj()};
    const char* keys[] = {"shield", "blockBanners", "stripTrackers", "gpc", "fpProtect", "httpsFirst", "webrtc", "referrerTrim", "clearCookiesOnExit", "clearOnExit", "blockAutoplay"};
    for (const char* k : keys) c->base[k] = S.on(k);
    c->base["cookies"] = S.str("cookies"); c->base["blockdomains"] = (int)shieldDomainCount();
    webkit_website_data_manager_get_itp_summary(webkit_network_session_get_website_data_manager(b.netNormal), nullptr, [](GObject* o, GAsyncResult* r, gpointer p) {
      Ctx* c = (Ctx*)p; GError* e = nullptr;
      GList* l = webkit_website_data_manager_get_itp_summary_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, &e);
      if (e) g_error_free(e);
      J arr = J::arr();
      for (GList* i = l; i; i = i->next) {
        WebKitITPThirdParty* tp = (WebKitITPThirdParty*)i->data; J one = J::obj();
        one["domain"] = std::string(webkit_itp_third_party_get_domain(tp)); int n = 0;
        for (GList* f = webkit_itp_third_party_get_first_parties(tp); f; f = f->next) n++;
        one["sites"] = n; arr.push(one);
      }
      g_list_free_full(l, (GDestroyNotify)webkit_itp_third_party_unref);
      c->base["trackers"] = arr; c->reply(c->base); delete c;
    }, c);
    return;
  }
  if (cmd == "data.clear") {
    std::string w = a.str("what");
    if (w != "history" && w != "cookies" && w != "cache" && w != "all") { reply(err("bad request")); return; }
    b.clearData(w, [reply]() { reply(ok()); }); return;
  }
  if (cmd == "blocklist.pick") {
    b.pickFile("Choose a blocklist", false, "", [reply](const std::string& path) {
      if (!path.empty()) {
        std::string raw; if (!readFile(path, raw) || raw.size() > 32u * 1024 * 1024) { B->toast("Could not read that list."); reply(ok()); return; }
        writeFileAtomic(configDir() + "/blocklist.txt", raw);
        B->compileShield([]() { B->rebuildContentRules(); B->toast("Blocklist added."); });
      }
      reply(ok());
    });
    return;
  }
  if (cmd == "blocklist.clear") { g_remove((configDir() + "/blocklist.txt").c_str()); b.compileShield(); reply(ok()); return; }
  if (cmd == "image.pick") {
    b.pickFile("Choose a background picture", false, "", [reply](const std::string& path) {
      J r = J::obj();
      if (!path.empty()) {
        // keep a private copy so the picture survives if the original moves; served only via wisdom://bg
        gchar* data = nullptr; gsize len = 0;
        if (g_file_get_contents(path.c_str(), &data, &len, nullptr) && len < 40u * 1024 * 1024) {
          std::string dst = configDir() + "/background"; g_file_set_contents(dst.c_str(), data, (gssize)len, nullptr);
          S.set("newTabImage", J(path)); r["path"] = path;
        }
        g_free(data);
      }
      reply(r);
    });
    return;
  }
  if (cmd == "default") {
    GDesktopAppInfo* ai = g_desktop_app_info_new("app.wisdom.Browser.desktop");
    if (!ai) { reply(err("Wisdom isn't installed with its launcher file, so it can't be made the default.")); return; }
    for (const char* t : {"x-scheme-handler/http", "x-scheme-handler/https", "text/html"}) g_app_info_set_as_default_for_type(G_APP_INFO(ai), t, nullptr);
    g_object_unref(ai); b.toast("Wisdom is now your default browser."); reply(ok()); return;
  }
  if (cmd == "about.info") {
    J r = J::obj(); r["version"] = WISDOM_VERSION;
    char eng[96]; snprintf(eng, sizeof eng, "WebKitGTK %u.%u.%u", webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version());
    r["engine"] = eng; r["profile"] = profile.empty() ? "default" : profile;
    r["data"] = configDir() + " and " + dataDir(); reply(r); return;
  }
  // ---- downloads
  if (cmd == "dl.list") {
    J items = J::arr();
    for (auto it = b.dls.rbegin(); it != b.dls.rend(); ++it) {
      Dl* d = *it; J o = J::obj();
      o["id"] = d->id; o["name"] = d->name; o["host"] = d->host; o["done"] = d->done; o["failed"] = d->failed;
      o["received"] = (double)d->received; o["total"] = (double)d->total; o["size"] = (double)d->received; o["progress"] = d->progress; items.push(o);
    }
    J r = J::obj(); r["items"] = items; reply(r); return;
  }
  if (cmd.compare(0, 3, "dl.") == 0) {
    int id = (int)a.num("id", -1); Dl* d = nullptr; size_t idx = 0;
    for (size_t i = 0; i < b.dls.size(); i++) if (b.dls[i]->id == id) { d = b.dls[i]; idx = i; }
    if (cmd == "dl.clear") {
      for (size_t i = b.dls.size(); i-- > 0;) if (b.dls[i]->done || b.dls[i]->failed) { g_object_unref(b.dls[i]->d); delete b.dls[i]; b.dls.erase(b.dls.begin() + i); }
      b.updateToolbar(); reply(ok()); return;
    }
    if (!d) { reply(ok()); return; }
    if (cmd == "dl.open" && d->done) openUri(d->path);
    else if (cmd == "dl.show") { gchar* dir = g_path_get_dirname(d->path.c_str()); openUri(dir); g_free(dir); }
    else if (cmd == "dl.cancel" && !d->done && !d->failed) webkit_download_cancel(d->d);
    else if (cmd == "dl.rm") {
      if (!d->done && !d->failed) webkit_download_cancel(d->d);
      else { g_object_unref(d->d); delete d; b.dls.erase(b.dls.begin() + idx); }
    }
    b.updateToolbar(); reply(ok()); return;
  }
  reply(err("unknown command"));
}

// ------------------------------------------------------------------ scheme handler
static void respond(WebKitURISchemeRequest* req, const std::string& body, const char* type, const char* csp, int status = 200, bool cors = false) {
  gchar* copy = (gchar*)g_memdup2(body.data(), body.size() + 1);
  GInputStream* st = g_memory_input_stream_new_from_data(copy, (gssize)body.size(), g_free);
  WebKitURISchemeResponse* rs = webkit_uri_scheme_response_new(st, (gint64)body.size());
  webkit_uri_scheme_response_set_status(rs, status, nullptr);
  webkit_uri_scheme_response_set_content_type(rs, type);
  SoupMessageHeaders* h = soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
  soup_message_headers_append(h, "Cache-Control", "no-store");
  soup_message_headers_append(h, "X-Content-Type-Options", "nosniff");
  soup_message_headers_append(h, "Referrer-Policy", "no-referrer");
  if (csp && *csp) soup_message_headers_append(h, "Content-Security-Policy", csp);
  if (cors) soup_message_headers_append(h, "Access-Control-Allow-Origin", "*");
  webkit_uri_scheme_response_set_http_headers(rs, h);
  webkit_uri_scheme_request_finish_with_response(req, rs);
  g_object_unref(rs); g_object_unref(st);
}

static const char* kPageCsp = "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src wisdom: data:; connect-src wisdom:; base-uri 'none'; form-action 'none'";
static const char* kFloatCsp = "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; media-src https: http:; base-uri 'none'; form-action 'none'";

static bool askerIsInternal(WebKitURISchemeRequest* req) {
  WebKitWebView* v = webkit_uri_scheme_request_get_web_view(req);
  if (!v) return false;
  const char* u = webkit_web_view_get_uri(v);
  return u && strncmp(u, "wisdom://", 9) == 0;
}

static void onScheme(WebKitURISchemeRequest* req, gpointer) {
  std::string uri = webkit_uri_scheme_request_get_uri(req);
  std::string rest = uri.size() > 9 ? uri.substr(9) : "";
  size_t cut = rest.find_first_of("?#"); std::string pathPart = rest.substr(0, cut);
  std::string query = cut == std::string::npos || rest[cut] == '#' ? "" : rest.substr(cut + 1);
  size_t h = query.find('#'); if (h != std::string::npos) query.resize(h);
  while (!pathPart.empty() && pathPart.back() == '/') pathPart.pop_back();
  size_t sl = pathPart.find('/');
  std::string name = pathPart.substr(0, sl), sub = sl == std::string::npos ? "" : pathPart.substr(sl + 1);

  if (name == "api") {
    if (!askerIsInternal(req) || param(query, "t") != apiToken) { respond(req, "{\"error\":\"denied\"}", "application/json", "", 403, true); return; }
    bool good; J arg = J::parse(param(query, "d"), &good); if (!good || !arg.isObj()) arg = J::obj();
    WebKitURISchemeRequest* keep = (WebKitURISchemeRequest*)g_object_ref(req);
    apiCall(sub, arg, [keep](J r) { respond(keep, r.dump(), "application/json", "", 200, true); g_object_unref(keep); });
    return;
  }
  if (name == "favicon") {
    if (!askerIsInternal(req) || !safeHost(sub)) { respond(req, "", "image/png", "", 404); return; }
    std::string data; std::string path = cacheDir() + "/favicons/" + sub + ".png";
    if (!readFile(path, data)) { respond(req, "", "image/png", "", 404); return; }
    respond(req, data, "image/png", "default-src 'none'"); return;
  }
  if (name == "bg") {
    std::string data;
    if (!askerIsInternal(req) || !readFile(configDir() + "/background", data)) { respond(req, "", "image/png", "", 404); return; }
    GBytes* bytes = g_bytes_new(data.data(), data.size());
    gboolean unc = FALSE; char* ct = g_content_type_guess(nullptr, (const guchar*)data.data(), data.size(), &unc);
    char* mime = ct ? g_content_type_get_mime_type(ct) : nullptr; g_bytes_unref(bytes);
    std::string m = mime ? mime : "";
    if (m.compare(0, 6, "image/") != 0 || m == "image/svg+xml") m = "image/png";   // never serve SVG/HTML from here
    respond(req, data, m.c_str(), "default-src 'none'"); g_free(ct); g_free(mime); return;
  }
  if (name == "float") {
    std::string src = param(query, "src"), t = param(query, "t");
    std::string sch = schemeOf(src);
    if (sch != "http" && sch != "https") { respond(req, "", "text/plain", "", 400); return; }
    double ts = atof(t.c_str()); if (ts < 0 || ts > 1e7) ts = 0;
    char tb[32]; snprintf(tb, sizeof tb, "%.2f", ts);
    J jsrc(src);
    std::string s = jsrc.dump(); std::string safe;
    for (char c : s) { if (c == '<') safe += "\\u003c"; else safe += c; }
    std::string html = "<!doctype html><meta charset=utf-8><title>Wisdom video</title><style>html,body{margin:0;height:100%;background:#000;overflow:hidden}video{width:100%;height:100%;object-fit:contain;display:block}</style>"
      "<video id=v controls autoplay></video><script>var v=document.getElementById('v');v.src=" + safe + ";v.addEventListener('loadedmetadata',function(){try{v.currentTime=" + tb + "}catch(e){}});v.play().catch(function(){});</script>";
    respond(req, html, "text/html", kFloatCsp); return;
  }
  if (name == "proceed") { respond(req, "<!doctype html><title></title>", "text/html", kPageCsp); return; }
  std::string html = renderInternal(name, query);
  if (html.empty()) { respond(req, "<!doctype html><meta charset=utf-8><title>Not found</title><p>There is no such page.", "text/html", kPageCsp, 404); return; }
  respond(req, html, "text/html", kPageCsp);
}

void registerSchemes() {
  WebKitWebContext* ctx = webkit_web_context_get_default();
  WebKitSecurityManager* sm = webkit_web_context_get_security_manager(ctx);
  webkit_security_manager_register_uri_scheme_as_secure(sm, "wisdom");
  webkit_security_manager_register_uri_scheme_as_cors_enabled(sm, "wisdom");
  webkit_security_manager_register_uri_scheme_as_display_isolated(sm, "wisdom");   // web pages can't embed our pages
  webkit_web_context_register_uri_scheme(ctx, "wisdom", onScheme, nullptr, nullptr);
}

}  // namespace W
