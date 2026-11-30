// Wisdom: actions, menu, application lifecycle, entry point.
#include "app.h"
#include "motion.h"
#include <glib/gstdio.h>
#include <algorithm>
#include <cstring>

namespace W {

// ------------------------------------------------------------------ actions
void Browser::addAct(const char* name, const char* label, const char* def, std::function<void()> fn) {
  auto a = std::make_unique<Act>(); a->name = name; a->label = label; a->def = def; a->fn = fn;
  GSimpleAction* ga = g_simple_action_new(name, nullptr);
  Act* raw = a.get();
  conn<void, GVariant*>(ga, "activate", [this, raw](GVariant*) {
    raw->fn();
    // clicked from a menu rather than typed: show the shortcut, so it is learned (Search does the same)
    if (g_get_monotonic_time() - lastKey > 250000) {
      std::string accel = S.v["shortcuts"].str(raw->name, raw->def); if (accel.empty() || accel.find(' ') != std::string::npos) return;
      guint k; GdkModifierType m; if (gtk_accelerator_parse(accel.c_str(), &k, &m) && k) { gchar* l = gtk_accelerator_get_label(k, m); hint(l); g_free(l); }
    }
  });
  g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(ga)); g_object_unref(ga);
  acts.push_back(std::move(a));
}

std::string shortcutDefaultFor(const std::string& action) {
  for (auto& a : B->acts) if (a->name == action) return a->def;
  return "";
}

void Browser::applyAccels() {
  for (auto& a : acts) {
    std::string accel = S.v["shortcuts"].str(a->name, a->def);
    std::vector<std::string> parts; size_t s = 0;
    for (size_t i = 0; i <= accel.size(); i++) if (i == accel.size() || accel[i] == ' ') { if (i > s) parts.push_back(accel.substr(s, i - s)); s = i + 1; }
    std::vector<const char*> v; for (auto& p : parts) v.push_back(p.c_str()); v.push_back(nullptr);
    std::string full = "app." + a->name;
    gtk_application_set_accels_for_action(app, full.c_str(), v.data());
  }
}

void Browser::goToIndex(int i) {
  auto v = inSpace(); if (v.empty()) return;
  Tab* t = (i >= (int)v.size() || i == 8) ? v.back() : v[i];
  selectTab(t);
}

static void readClipboard(std::function<void(const std::string&)> cb) {
  auto* f = new std::function<void(const std::string&)>(cb);
  gdk_clipboard_read_text_async(gdk_display_get_clipboard(gdk_display_get_default()), nullptr, [](GObject* o, GAsyncResult* r, gpointer p) {
    auto* f = (std::function<void(const std::string&)>*)p; GError* e = nullptr;
    char* t = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(o), r, &e); if (e) g_error_free(e);
    if (t) { (*f)(t); g_free(t); }
    delete f;
  }, f);
}

void Browser::setupActions() {
  auto open = [this](const char* url) { newTab(url, true, false, -1, false, S.str("newTabPosition") == "after"); };
  // tabs
  addAct("tab.new", "New tab", "<Ctrl>t", [this]() { newTab("wisdom://newtab", true, false, -1, false, S.str("newTabPosition") == "after"); });
  addAct("tab.newprivate", "New private tab", "<Ctrl><Shift>n", [this]() { newTab("wisdom://newtab", true, true, -1, false, true); });
  addAct("tab.close", "Close tab", "<Ctrl>w", [this]() { if (cur) closeTab(cur); });
  addAct("tab.reopen", "Reopen closed tab", "<Ctrl><Shift>t", [this]() { reopenClosed(); });
  addAct("tab.next", "Next tab", "<Ctrl>Tab <Ctrl>Page_Down", [this]() { if (cur) selectTab(neighbor(cur, 1)); });
  addAct("tab.prev", "Previous tab", "<Ctrl><Shift>ISO_Left_Tab <Ctrl><Shift>Tab <Ctrl>Page_Up", [this]() { if (cur) selectTab(neighbor(cur, -1)); });
  addAct("tab.dup", "Duplicate tab", "<Ctrl><Alt>d", [this]() { if (cur) duplicate(cur); });
  addAct("tab.pin", "Pin or unpin tab", "<Ctrl><Alt>p", [this]() { if (cur) setPinned(cur, !cur->pinned); });
  addAct("tab.mute", "Mute or unmute tab", "<Ctrl><Alt>m", [this]() { if (cur && cur->wv) { cur->muted = !cur->muted; webkit_web_view_set_is_muted(cur->wv, cur->muted); updateRow(cur); } });
  addAct("tab.split", "Split view with the next tab / separate", "<Ctrl><Alt>n", [this]() {
    if (!cur) return;
    if (cur->splitWith) { unsplit(cur); return; }
    auto v = inSpace(); Tab* other = nullptr;
    for (Tab* t : v) if (t != cur && !t->splitWith && !t->pinned) { auto it = std::find(v.begin(), v.end(), cur); if (!other || (it != v.end() && t == *(it + 1 < v.end() ? it + 1 : it))) other = t; }
    if (!other) other = newTab("wisdom://newtab", false, cur->priv, cur->space, false, true);
    splitWith(cur, other);
  });
  for (int i = 1; i <= 9; i++) {
    static std::vector<std::string> names; names.reserve(40);
    names.push_back("tab.goto" + std::to_string(i)); names.push_back("Go to tab " + std::to_string(i)); names.push_back("<Alt>" + std::to_string(i));
    size_t b = names.size() - 3;
    addAct(names[b].c_str(), names[b + 1].c_str(), names[b + 2].c_str(), [this, i]() { goToIndex(i - 1); });
    names.push_back("space.goto" + std::to_string(i)); names.push_back("Go to space " + std::to_string(i)); names.push_back("<Ctrl>" + std::to_string(i));
    b = names.size() - 3;
    addAct(names[b].c_str(), names[b + 1].c_str(), names[b + 2].c_str(), [this, i]() { switchSpace(i - 1); });
  }
  addAct("space.next", "Next space", "<Ctrl><Alt>bracketright", [this]() { size_t n = S.v["spaces"].a.size(); switchSpace((int)((space + 1) % n)); });
  addAct("space.prev", "Previous space", "<Ctrl><Alt>bracketleft", [this]() { size_t n = S.v["spaces"].a.size(); switchSpace((int)((space + n - 1) % n)); });
  // navigation
  addAct("nav.address", "Focus the address bar", "<Ctrl>l <Alt>d F6", [this]() { gtk_widget_grab_focus(addr); gtk_editable_select_region(GTK_EDITABLE(addr), 0, -1); });
  addAct("nav.switcher", "Go to a tab by name", "<Ctrl>k", [this]() { openSwitcher(); });
  addAct("nav.back", "Back", "<Alt>Left", [this]() { if (cur && cur->wv) webkit_web_view_go_back(cur->wv); });
  addAct("nav.forward", "Forward", "<Alt>Right", [this]() { if (cur && cur->wv) webkit_web_view_go_forward(cur->wv); });
  addAct("nav.reload", "Reload", "<Ctrl>r F5", [this]() { if (cur) { ensureView(cur); if (cur->wv) webkit_web_view_reload(cur->wv); } });
  addAct("nav.hardreload", "Reload from origin", "<Ctrl><Shift>r <Ctrl>F5", [this]() { if (cur && cur->wv) webkit_web_view_reload_bypass_cache(cur->wv); });
  addAct("nav.home", "Home page", "<Alt>Home", [this]() { go(S.str("homePage")); });
  addAct("nav.copyurl", "Copy address", "<Ctrl><Shift>c", [this]() { if (cur) { gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), cur->url.c_str()); toast("Address copied"); } });
  addAct("nav.copyclean", "Copy clean address", "<Ctrl><Alt>c", [this]() { if (cur) { gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), stripTrackingParams(cur->url).c_str()); toast("Clean address copied"); } });
  addAct("nav.pastego", "Paste and go", "<Ctrl><Shift>v", [this]() { readClipboard([this](const std::string& t) { go(t); }); });
  // page
  addAct("page.find", "Find on page", "<Ctrl>f", [this]() { showFind(true); });
  addAct("page.findnext", "Find next", "<Ctrl>g F3", [this]() { findNext(true); });
  addAct("page.findprev", "Find previous", "<Ctrl><Shift>g <Shift>F3", [this]() { findNext(false); });
  addAct("page.zoomin", "Zoom in", "<Ctrl>plus <Ctrl>equal <Ctrl>KP_Add", [this]() { zoom(1); });
  addAct("page.zoomout", "Zoom out", "<Ctrl>minus <Ctrl>KP_Subtract", [this]() { zoom(-1); });
  addAct("page.zoomreset", "Reset zoom", "<Ctrl>0 <Ctrl>KP_0", [this]() { zoom(0); });
  addAct("page.reader", "Reading mode", "<Ctrl><Alt>r", [this]() { reader(); });
  addAct("page.hide", "Hide an element", "<Ctrl><Shift>h", [this]() { pickHide(); });
  addAct("page.float", "Float the video", "<Ctrl><Shift>p", [this]() { floatVideo(); });
  addAct("page.print", "Print", "<Ctrl>p", [this]() { printPage(); });
  addAct("page.save", "Save page as", "<Ctrl>s", [this]() { savePage(); });
  addAct("page.capture", "Capture the visible page", "<Ctrl><Shift>s", [this]() { capture(false); });
  addAct("page.capturefull", "Capture the whole page", "<Ctrl><Alt>s", [this]() { capture(true); });
  addAct("page.darken", "Darken or restore this site", "<Ctrl><Alt>k", [this]() {
    std::string h = siteHost(cur); if (h.empty()) return;
    bool now = Sites.boolean(h, "darken", S.on("darkenPages"));
    setSiteFlag(h, "darken", J(!now)); if (cur->wv) webkit_web_view_reload(cur->wv);
  });
  addAct("shield.toggle", "Block ads and trackers on this site", "<Ctrl><Alt>b", [this]() { toggleShield(); });
  addAct("page.fullscreen", "Full screen", "F11", [this]() { if (gtk_window_is_fullscreen(GTK_WINDOW(win))) gtk_window_unfullscreen(GTK_WINDOW(win)); else gtk_window_fullscreen(GTK_WINDOW(win)); });
  // bookmarks / views
  addAct("bm.toggle", "Bookmark this page", "<Ctrl>d", [this]() { toggleBookmark(); });
  addAct("bm.bar", "Show or hide the bookmarks bar", "<Ctrl><Shift>b", [this]() { S.set("showBookmarksBar", !S.on("showBookmarksBar")); });
  addAct("view.bookmarks", "Bookmarks", "<Ctrl><Shift>o", [open]() { open("wisdom://bookmarks"); });
  addAct("view.history", "History", "<Ctrl>h", [open]() { open("wisdom://history"); });
  addAct("view.downloads", "Downloads", "<Ctrl>j", [open]() { open("wisdom://downloads"); });
  addAct("view.playing", "Playing now", "", [this]() { showPlaying(); });
  addAct("view.privacy", "Privacy report", "", [open]() { open("wisdom://privacy"); });
  addAct("view.settings", "Settings", "<Ctrl>comma", [open]() { open("wisdom://settings"); });
  addAct("view.sidebar", "Show or hide the tabs", "<Ctrl>b", [this]() { toggleSidebar(); });
  addAct("view.layout", "Move the tabs (left, right, top)", "<Ctrl><Shift>l", [this]() { cycleLayout(); });
  addAct("app.quit", "Quit", "<Ctrl>q", [this]() { if (S.on("confirmQuit")) confirmQuit(); else quit(); });
  applyAccels();
}

void Browser::buildMenu() {
  GMenu* m = g_menu_new();
  auto sec = [&](std::initializer_list<std::pair<const char*, const char*>> items) {
    GMenu* s = g_menu_new();
    for (auto& i : items) { std::string a = std::string("app.") + i.second; g_menu_append(s, i.first, a.c_str()); }
    g_menu_append_section(m, nullptr, G_MENU_MODEL(s)); g_object_unref(s);
  };
  sec({{"New Tab", "tab.new"}, {"New Private Tab", "tab.newprivate"}, {"Reopen Closed Tab", "tab.reopen"}});
  sec({{"Bookmarks", "view.bookmarks"}, {"History", "view.history"}, {"Downloads", "view.downloads"}, {"Privacy report", "view.privacy"}, {"Playing now", "view.playing"}});
  sec({{"Find on Page", "page.find"}, {"Reading Mode", "page.reader"}, {"Hide an Element", "page.hide"}, {"Float the Video", "page.float"}, {"Split View", "tab.split"}});
  sec({{"Zoom In", "page.zoomin"}, {"Zoom Out", "page.zoomout"}, {"Reset Zoom", "page.zoomreset"}, {"Darken or Restore Page", "page.darken"}});
  sec({{"Save Page As\xE2\x80\xA6", "page.save"}, {"Capture Page", "page.capture"}, {"Print\xE2\x80\xA6", "page.print"}});
  sec({{"Settings", "view.settings"}, {"Full Screen", "page.fullscreen"}, {"Quit", "app.quit"}});
  gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(btnMenu), G_MENU_MODEL(m)); g_object_unref(m);
}

// ------------------------------------------------------------------ lifecycle
void Browser::startup(GApplication*) {
  S.load(); Sites.load(); BM.load(); Hist.load();
  if (Hist.items.size() > 25000) Hist.compact();
  S.observers.push_back([](const std::string& k) { if (B) B->applySettingChange(k); });
  gtkSettings = gtk_settings_get_default();
  makeSessions(); applySettingsToWebKit(); registerSchemes();
  setupActions();
  Motion::apply();
  applyTheme(); applyCss();
  compileShield();
  tickSleep();
}

void Browser::activate() {
  if (win) { gtk_window_present(GTK_WINDOW(win)); return; }
  buildWindow();
  applyTheme(); applyCss();
  std::string start = S.str("startWith");
  if (start == "restore") loadSession();
  if (tabs.empty()) newTab(start == "home" ? S.str("homePage") : "wisdom://newtab", true);
  gtk_window_present(GTK_WINDOW(win));
  g_timeout_add(1500, [](gpointer) -> gboolean { Motion::markReady(); return G_SOURCE_REMOVE; }, nullptr);
  auto pend = std::move(pendingOpen); pendingOpen.clear();
  for (auto& p : pend) openUrls(p.second);
}

void Browser::openUrls(const std::vector<std::string>& urls) {
  if (!win) { pendingOpen.push_back({"", urls}); return; }
  for (auto& u : urls) {
    bool s; std::string r = resolveInput(u, false, s);
    if (r.empty()) continue;
    if (cur && (cur->url.empty() || cur->url == "wisdom://newtab") && !cur->priv && urls.size() == 1) navigate(cur, u);
    else newTab(r, true);
  }
  gtk_window_present(GTK_WINDOW(win));
}

}  // namespace W

// ------------------------------------------------------------------ entry point
int main(int argc, char** argv) {
  using namespace W;
  std::vector<char*> args; bool priv = false;
  for (int i = 0; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--version" || a == "-v") { printf("Wisdom %s\n", WISDOM_VERSION); return 0; }
    if (a == "--help" || a == "-h") {
      printf("Wisdom %s\nUsage: wisdom [--profile NAME] [--private] [URL...]\n  --profile NAME   use separate settings, history, passwords-by-site and cookies\n  --private        open the given URLs in a private tab\n", WISDOM_VERSION);
      return 0;
    }
    if (a == "--private") { priv = true; continue; }
    if (a == "--profile" && i + 1 < argc) { profile = argv[++i]; continue; }
    if (a.compare(0, 10, "--profile=") == 0) { profile = a.substr(10); continue; }
    args.push_back(argv[i]);
  }
  for (auto& c : profile) if (!(isalnum((unsigned char)c) || c == '-' || c == '_')) c = '_';
  if (profile.size() > 40) profile.resize(40);
  std::string id = "app.wisdom.Browser" + (profile.empty() ? "" : "." + profile);
  int ac = (int)args.size(); args.push_back(nullptr);
  gtk_init();
  B = new Browser;
  GtkApplication* app = gtk_application_new(id.c_str(), G_APPLICATION_HANDLES_OPEN);
  B->app = app;
  g_set_prgname("wisdom"); g_set_application_name("Wisdom");
  g_signal_connect(app, "startup", G_CALLBACK(+[](GApplication* a, gpointer) { B->startup(a); }), nullptr);
  g_signal_connect(app, "activate", G_CALLBACK(+[](GApplication*, gpointer) { B->activate(); }), nullptr);
  static bool openPriv; openPriv = priv;
  g_signal_connect(app, "open", G_CALLBACK(+[](GApplication*, GFile** files, int n, const char*, gpointer) {
    std::vector<std::string> urls;
    for (int i = 0; i < n; i++) { char* u = g_file_get_uri(files[i]); if (u) { urls.push_back(u); g_free(u); } }
    B->activate();
    if (openPriv) { for (auto& u : urls) B->newTab(u, true, true); }
    else B->openUrls(urls);
  }), nullptr);
  int rc = g_application_run(G_APPLICATION(app), ac, args.data());
  g_object_unref(app);
  return rc;
}
