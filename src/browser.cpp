// Wisdom browser core, part 1: sessions, privacy configuration, WebKit settings, theme.
#include "app.h"
#include "motion.h"
#include <glib/gstdio.h>
#include <algorithm>
#include <cstring>

namespace W {

Browser* B = nullptr;

// ---------------------------------------------------------------- sessions
static void setupNet(WebKitNetworkSession* n, bool priv) {
  webkit_network_session_set_itp_enabled(n, TRUE);
  webkit_website_data_manager_set_favicons_enabled(webkit_network_session_get_website_data_manager(n), TRUE);
  conn<void, WebKitDownload*>(n, "download-started", [priv](WebKitDownload* d) { B->onDownload(d, priv); });
}
static void applyNetworkPolicies();

void Browser::resetPrivate() {
  // Closing the last private tab throws the private session (cookies, storage, cache) away.
  if (netPrivate) g_object_unref(netPrivate);
  netPrivate = webkit_network_session_new_ephemeral();
  setupNet(netPrivate, true);
  applyNetworkPolicies();
}

void Browser::makeSessions() {
  // network-process memory ceiling (applies to the process that caches and keeps connections)
  WebKitMemoryPressureSettings* mp = webkit_memory_pressure_settings_new();
  webkit_memory_pressure_settings_set_memory_limit(mp, S.str("memoryMode") == "lowest" ? 256 : 512);
  webkit_network_session_set_memory_pressure_settings(mp);
  webkit_memory_pressure_settings_free(mp);

  std::string wd = dataDir() + "/webkit", cd = cacheDir() + "/webkit";
  g_mkdir_with_parents(wd.c_str(), 0700); g_mkdir_with_parents(cd.c_str(), 0700);
  netNormal = webkit_network_session_new(wd.c_str(), cd.c_str());
  netPrivate = webkit_network_session_new_ephemeral();
  setupNet(netNormal, false);
  setupNet(netPrivate, true);
  store = webkit_user_content_filter_store_new((cacheDir() + "/filters").c_str());
}

static void applyNetworkPolicies() {
  WebKitCookieAcceptPolicy pol = WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY;
  std::string c = S.str("cookies");
  if (c == "all") pol = WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS; else if (c == "none") pol = WEBKIT_COOKIE_POLICY_ACCEPT_NEVER;
  std::string pt = S.str("proxyType"), host = S.str("proxyHost"); int port = (int)S.num("proxyPort");
  for (WebKitNetworkSession* n : {B->netNormal, B->netPrivate}) {
    if (!n) { continue; }
    webkit_cookie_manager_set_accept_policy(webkit_network_session_get_cookie_manager(n), pol);
    if ((pt == "http" || pt == "socks5") && !host.empty() && port > 0) {
      std::string uri = (pt == "socks5" ? "socks5h://" : "http://") + host + ":" + std::to_string(port);
      WebKitNetworkProxySettings* ps = webkit_network_proxy_settings_new(uri.c_str(), nullptr);
      webkit_network_session_set_proxy_settings(n, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, ps);
      webkit_network_proxy_settings_free(ps);
    } else {
      webkit_network_session_set_proxy_settings(n, WEBKIT_NETWORK_PROXY_MODE_DEFAULT, nullptr);
    }
  }
}

void Browser::applySettingsToWebKit() {
  if (!wset) {
    wset = webkit_settings_new();
    webkit_settings_set_enable_developer_extras(wset, FALSE);
    webkit_settings_set_javascript_can_open_windows_automatically(wset, TRUE);   // we gate popups ourselves (needs a click)
    webkit_settings_set_enable_back_forward_navigation_gestures(wset, TRUE);
    webkit_settings_set_enable_encrypted_media(wset, FALSE);
    webkit_settings_set_enable_media_stream(wset, TRUE);
    webkit_settings_set_enable_mediasource(wset, TRUE);
    webkit_settings_set_enable_site_specific_quirks(wset, TRUE);
    webkit_settings_set_enable_fullscreen(wset, TRUE);
    webkit_settings_set_enable_write_console_messages_to_stdout(wset, FALSE);
  }
  std::string hw = S.str("hwAccel");
  webkit_settings_set_hardware_acceleration_policy(wset, hw == "never" ? WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER : WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS);
  webkit_settings_set_enable_smooth_scrolling(wset, S.on("smoothScroll"));
  webkit_settings_set_enable_webrtc(wset, S.on("webrtc"));
  webkit_settings_set_media_playback_requires_user_gesture(wset, S.on("blockAutoplay"));
  webkit_settings_set_enable_page_cache(wset, S.on("pageCache"));
  webkit_settings_set_minimum_font_size(wset, (guint32)S.num("minFont"));
  WebKitWebContext* ctx = webkit_web_context_get_default();
  webkit_web_context_set_spell_checking_enabled(ctx, S.on("spellcheck"));
  webkit_web_context_set_cache_model(ctx, S.str("memoryMode") == "lowest" ? WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER : WEBKIT_CACHE_MODEL_WEB_BROWSER);
  applyNetworkPolicies();
}

// ---------------------------------------------------------------- shield / content rules
void Browser::compileShield(std::function<void()> then) {
  std::vector<std::string> allow;
  for (auto& kv : Sites.v.o) if (kv.second.isObj() && kv.second.find("shield") && !kv.second.boolean("shield", true)) allow.push_back(kv.first);
  if (!S.on("shield")) {
    filter = nullptr; filterReady = true; rebuildContentRules();
    if (then) then();
    auto q = std::move(afterFilter); afterFilter.clear();
    for (auto& f : q) f();
    return;
  }
  std::string json = shieldRulesJson(allow, S.on("blockBanners"), configDir() + "/blocklist.txt");
  std::string id = "wisdom-" + std::string(g_compute_checksum_for_string(G_CHECKSUM_SHA1, json.c_str(), -1));
  struct Ctx { std::string id; std::function<void()> then; };
  Ctx* c = new Ctx{id, then};
  GBytes* bytes = g_bytes_new(json.data(), json.size());
  webkit_user_content_filter_store_save(store, id.c_str(), bytes, nullptr, [](GObject* o, GAsyncResult* r, gpointer d) {
    Ctx* c = (Ctx*)d; GError* e = nullptr;
    WebKitUserContentFilter* f = webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(o), r, &e);
    if (e) { g_warning("wisdom: could not compile the blocker rules: %s", e->message); g_error_free(e); }
    std::string old = B->filterId;
    B->filter = f; B->filterId = c->id; B->filterReady = true;
    if (!old.empty() && old != c->id) webkit_user_content_filter_store_remove(B->store, old.c_str(), nullptr, nullptr, nullptr);
    B->rebuildContentRules();
    if (c->then) c->then();
    auto q = std::move(B->afterFilter); B->afterFilter.clear();
    for (auto& fn : q) fn();
    delete c;
  }, c);
  g_bytes_unref(bytes);
}

static std::vector<std::string> patternsFor(const std::string& host) {
  return {"*://*." + host + "/*"};
}

void Browser::applyContent(WebKitUserContentManager* ucm, bool priv, int tabId) {
  (void)priv; (void)tabId;
  webkit_user_content_manager_remove_all_filters(ucm);
  webkit_user_content_manager_remove_all_scripts(ucm);
  webkit_user_content_manager_remove_all_style_sheets(ucm);
  if (filter && S.on("shield")) webkit_user_content_manager_add_filter(ucm, filter);

  if (S.on("gpc")) {
    WebKitUserScript* s = webkit_user_script_new(JS::kGpc, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, s); webkit_user_script_unref(s);
  }
  if (S.on("fpProtect")) {
    WebKitUserScript* s = webkit_user_script_new(JS::kFp, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, s); webkit_user_script_unref(s);
  }
  if (S.on("referrerTrim")) {
    const char* src = "try{var m=document.createElement('meta');m.name='referrer';m.content='same-origin';document.documentElement.appendChild(m);}catch(e){}";
    WebKitUserScript* s = webkit_user_script_new(src, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, s); webkit_user_script_unref(s);
  }
  if (S.on("savePasswords") || S.on("backspaceBack")) {
    WebKitUserScript* s = webkit_user_script_new_for_world(JS::kForms, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, JS::kWorld, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, s); webkit_user_script_unref(s);
  }
  // dark pages + backspace flag
  J cfg = J::obj(); J hosts = J::arr(), except = J::arr();
  for (auto& kv : Sites.v.o) if (kv.second.isObj() && kv.second.find("darken")) (kv.second.boolean("darken") ? hosts : except).push(J(kv.first));
  cfg["all"] = S.on("darkenPages"); cfg["hosts"] = hosts; cfg["except"] = except; cfg["backspace"] = S.on("backspaceBack");
  std::string dyn = JS::kDynamic; size_t p = dyn.find("%CFG%"); dyn.replace(p, 5, cfg.dump());
  WebKitUserScript* ds = webkit_user_script_new_for_world(dyn.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, JS::kWorld, nullptr, nullptr);
  webkit_user_content_manager_add_script(ucm, ds); webkit_user_script_unref(ds);

  // per-site hidden elements and custom CSS
  for (auto& kv : Sites.v.o) {
    if (!kv.second.isObj()) continue;
    std::string css;
    if (const J* h = kv.second.find("hide")) for (auto& s : h->a) if (s.isStr()) css += s.s + "{display:none!important}\n";
    css += kv.second.str("css");
    if (css.empty()) continue;
    auto pats = patternsFor(kv.first);
    std::vector<const char*> allow; for (auto& s : pats) allow.push_back(s.c_str()); allow.push_back(nullptr);
    WebKitUserStyleSheet* ss = webkit_user_style_sheet_new(css.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, allow.data(), nullptr);
    webkit_user_content_manager_add_style_sheet(ucm, ss); webkit_user_style_sheet_unref(ss);
  }
}

void Browser::rebuildContentRules() {
  for (Tab* t : tabs) if (t->ucm) applyContent(t->ucm, t->priv, t->id);
}

// ---------------------------------------------------------------- theme / css
static gboolean baseDark = FALSE;
static bool baseDarkSet = false;

void Browser::applyTheme() {
  if (!gtkSettings) return;
  if (!baseDarkSet) { g_object_get(gtkSettings, "gtk-application-prefer-dark-theme", &baseDark, nullptr); baseDarkSet = true; }
  std::string th = S.str("theme");
  if (th == "dark") g_object_set(gtkSettings, "gtk-application-prefer-dark-theme", TRUE, nullptr);
  else if (th == "light") g_object_set(gtkSettings, "gtk-application-prefer-dark-theme", FALSE, nullptr);
  else g_object_set(gtkSettings, "gtk-application-prefer-dark-theme", baseDark, nullptr);   // follow the system
  if (win) {   // is the system theme dark? ask the theme itself
    GdkRGBA c; GtkStyleContext* sc = gtk_widget_get_style_context(win);
    if (th == "dark") systemDark = true;
    else if (th == "light") systemDark = false;
    else if (gtk_style_context_lookup_color(sc, "theme_bg_color", &c)) systemDark = (0.2126 * c.red + 0.7152 * c.green + 0.0722 * c.blue) < 0.5;
  }
  double sc2 = S.num("uiScale"); if (sc2 < 0.5) sc2 = 1;
  static int baseDpi = 0;
  if (!baseDpi) { g_object_get(gtkSettings, "gtk-xft-dpi", &baseDpi, nullptr); if (baseDpi <= 0) baseDpi = 96 * 1024; }
  g_object_set(gtkSettings, "gtk-xft-dpi", (int)(baseDpi * sc2), nullptr);
}

void Browser::applyCss() {
  if (!css) {
    css = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    if (getenv("WISDOM_DEBUG")) g_signal_connect(css, "parsing-error", G_CALLBACK(+[](GtkCssProvider*, GtkCssSection* sec, GError* e, gpointer) { char* s = gtk_css_section_to_string(sec); fprintf(stderr, "css: %s: %s\n", s, e->message); g_free(s); }), nullptr);
  }
  std::string acc = S.str("accent");
  bool ok = acc.size() == 7 && acc[0] == '#'; for (size_t i = 1; ok && i < 7; i++) ok = isxdigit((unsigned char)acc[i]);
  if (!ok) acc = "#4f7cff";
  bool roomy = S.on("roomyTabs");
  std::string c = "@define-color wz_accent " + acc + ";\n";
  c += R"CSS(
.wz-sidebar { background-color: alpha(@theme_fg_color, 0.045); }
.tabrow { padding: PADpx 9px; border-radius: 9px; margin: 1px 6px; min-height: 16px; transition: background-color 140ms ease-out, transform 140ms ease-out; }
.tabrow label { font-size: 12px; font-weight: 500; color: alpha(@theme_fg_color, 0.62); transition: color 140ms ease-out; }
.tabrow.pinned { padding: 11px 0; margin: 3px; border-radius: 12px; background-color: alpha(@theme_fg_color, 0.05); }
.tabrow.pinned:hover { background-color: alpha(@theme_fg_color, 0.09); }
.tabrow.pinned.active { background-color: alpha(@theme_fg_color, 0.13); }
.wz-sidebar button.flat { color: alpha(@theme_fg_color, 0.45); font-size: 12px; }
.wz-sidebar button.flat:hover { color: alpha(@theme_fg_color, 0.8); background-color: alpha(@theme_fg_color, 0.04); }
.tabrow:hover { background-color: alpha(@theme_fg_color, 0.04); }
.tabrow:hover label { color: alpha(@theme_fg_color, 0.85); }
.tabrow:active { transform: scale(0.97); }
.tabrow.active { background-color: transparent; }
.wz-pill { background-color: alpha(@theme_fg_color, 0.07); border-radius: 9px; }
.tabrow.active label { color: @theme_fg_color; }
.tabrow.asleep image, .tabrow.asleep label { opacity: 0.5; }
.tabrow.loading label { font-style: italic; }
.hc .tabrow label { color: @theme_fg_color; }
.tabrow .tabclose { transition: opacity 120ms ease-out; opacity: 0; min-height: 18px; min-width: 18px; padding: 0; margin: 0; border-radius: 9px; }
.tabrow:hover .tabclose { opacity: 1; }
.tabrow.pinned .tabclose { opacity: 0; min-width: 0; min-height: 0; }
.wz-card { border-radius: 10px; margin: 0 8px 8px 0; box-shadow: 0 0 0 1px alpha(@theme_fg_color, 0.09); }
.wz-bar { background-color: alpha(@wz_accent, 0.13); padding: 6px 12px; border-bottom: 1px solid alpha(@theme_fg_color, 0.10); }
.wz-find { padding: 6px 10px; background-color: alpha(@theme_fg_color, 0.05); border-top: 1px solid alpha(@theme_fg_color, 0.10); }
.wz-bm { padding: 2px 6px; min-height: 20px; }
.wz-bmbar { padding: 2px 8px; border-bottom: 1px solid alpha(@theme_fg_color, 0.08); }
.spacebtn { transition: background-color 160ms ease-out, transform 140ms ease-out; min-width: 28px; min-height: 24px; padding: 0; border-radius: 9px; margin: 4px 2px; border: none; background: transparent; box-shadow: none; }
.spacebtn label { font-size: 12px; font-weight: 600; color: alpha(@theme_fg_color, 0.55); }
.spacebtn:hover { background-color: alpha(@theme_fg_color, 0.05); }
.spacebtn.cur { background-color: alpha(@theme_fg_color, 0.09); }
.spacebtn:active { transform: scale(0.94); }
entry progress { background-color: @wz_accent; min-height: 2px; }
.wz-sug row { padding: 6px 10px; }
.wz-switch { padding: 10px; }
.wz-hover { background: transparent; }
.wz-shieldoff { color: alpha(@theme_fg_color, 0.45); }
.wz-title { font-weight: 600; }
@keyframes wz-pop { from { opacity: 0; transform: translateY(-3px) scale(0.98); } to { opacity: 1; transform: none; } }
@keyframes wz-fade { from { opacity: 0.25; } to { opacity: 1; } }
.wz-in { animation: wz-fade 110ms ease-out; }
.wz-hint { background-color: alpha(black, 0.74); color: white; padding: 6px 14px; border-radius: 999px; font-size: 12px; font-weight: 600; }
.wz-hint.show { animation: wz-hintin 1500ms ease-out both; }
@keyframes wz-hintin { 0% { opacity: 0; transform: translateY(6px); } 9% { opacity: 1; transform: none; } 80% { opacity: 1; } 100% { opacity: 0; } }
.wz-shake { animation: wz-shake 480ms ease-out; }
@keyframes wz-shake { 0% { transform: none; } 15% { transform: translateX(-7px); } 35% { transform: translateX(6px); } 55% { transform: translateX(-4px); } 75% { transform: translateX(2px); } 100% { transform: none; } }
.wz-fly { color: @wz_accent; background-color: alpha(@theme_bg_color, 0.95); border-radius: 999px; padding: 6px; box-shadow: 0 3px 10px alpha(black, 0.25); }
.wz-pulse { animation: wz-pulse 400ms ease-out; }
@keyframes wz-pulse { 0% { transform: scale(1); } 40% { transform: scale(1.28); } 100% { transform: scale(1); } }
.wz-slide-r { animation: wz-sl-r 240ms ease-out; }
.wz-slide-l { animation: wz-sl-l 240ms ease-out; }
@keyframes wz-sl-r { from { opacity: 0; transform: translateX(26px); } to { opacity: 1; transform: none; } }
@keyframes wz-sl-l { from { opacity: 0; transform: translateX(-26px); } to { opacity: 1; transform: none; } }
popover > contents { animation: wz-pop 140ms ease-out; border-radius: 14px; box-shadow: 0 8px 24px alpha(black, 0.16), 0 0 0 1px alpha(@theme_fg_color, 0.09); }
button { transition: background-color 110ms ease-out, opacity 110ms ease-out; }
)CSS";
  size_t p = c.find("PAD"); c.replace(p, 3, roomy ? "10" : "6");
  for (size_t i = 0; i < S.v["spaces"].a.size(); i++) {
    std::string col = S.v["spaces"].a[i].str("color", "#4f7cff");
    bool good = col.size() == 7 && col[0] == '#'; for (size_t k = 1; good && k < 7; k++) good = isxdigit((unsigned char)col[k]);
    if (!good) col = "#4f7cff";
    c += ".spc" + std::to_string(i) + ".cur label { color: " + col + "; }\n";
  }
  gtk_css_provider_load_from_string(css, c.c_str());
}

// The whole window takes the colour of the current space, softly, as Search's does: the title bar,
// the column and the gaps around the page card share it, and it fades over when the space changes.
void Browser::applyTint() {
  if (!win) return;
  static GtkCssProvider* tint = nullptr;
  if (!tint) { tint = gtk_css_provider_new(); gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(tint), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1); }
  if (!S.on("tintChrome")) { gtk_widget_remove_css_class(win, "wz-tinted"); gtk_css_provider_load_from_string(tint, ""); return; }
  gtk_widget_add_css_class(win, "wz-tinted");
  const J& sp = S.v["spaces"]; std::string col = "#4f7cff";
  if (space >= 0 && space < (int)sp.a.size()) col = sp.a[space].str("color", col);
  bool good = col.size() == 7 && col[0] == '#'; for (size_t k = 1; good && k < 7; k++) good = isxdigit((unsigned char)col[k]);
  if (!good) col = "#4f7cff";
  int c[3]; for (int k = 0; k < 3; k++) c[k] = (int)strtol(col.substr(1 + 2 * k, 2).c_str(), nullptr, 16);
  const int base[3] = {255, 255, 255}, dbase[3] = {32, 32, 37};
  // Ask the window what colour its text is: light text means a dark theme. This is the truth even when
  // the theme was chosen by the system and applyTheme() has not looked yet.
  GdkRGBA fg; gtk_widget_get_color(win, &fg);
  bool dark = (0.2126 * fg.red + 0.7152 * fg.green + 0.0722 * fg.blue) > 0.5;
  static bool watching = false;
  if (!watching && gtkSettings) { watching = true;
    for (const char* p : {"notify::gtk-application-prefer-dark-theme", "notify::gtk-theme-name"})
      g_signal_connect_swapped(gtkSettings, p, G_CALLBACK(+[](Browser* b) { g_idle_add([](gpointer q) -> gboolean { ((Browser*)q)->applyTint(); return G_SOURCE_REMOVE; }, b); }), this); }
  double w = dark ? 0.17 : 0.33; char hex[16]; int o[3];
  for (int k = 0; k < 3; k++) { int b = dark ? dbase[k] : base[k]; o[k] = (int)(c[k] * w + b * (1 - w) + 0.5); }
  snprintf(hex, sizeof hex, "#%02x%02x%02x", o[0], o[1], o[2]);
  std::string css = std::string("window.wz-tinted { background-color: ") + hex + "; transition: background-color 260ms ease-out; }\n"
    "window.wz-tinted headerbar { background: transparent; box-shadow: none; border-bottom: none; }\n"
    "window.wz-tinted .wz-sidebar, window.wz-tinted .wz-bmbar { background: transparent; }\n"
    "window.wz-tinted .wz-bmbar { border-bottom-color: alpha(@theme_fg_color, 0.05); }\n";
  gtk_css_provider_load_from_string(tint, css.c_str());
}

void Browser::applySettingChange(const std::string& key) {
  static const std::set<std::string> content = {"shield", "blockBanners"};
  static const std::set<std::string> rules = {"gpc", "fpProtect", "referrerTrim", "savePasswords", "backspaceBack", "darkenPages"};
  static const std::set<std::string> looks = {"tintChrome", "accent", "roomyTabs", "theme", "uiScale", "spaces"};
  static const std::set<std::string> layout = {"tabLayout", "sidebarAutoHide", "iconsOnly", "sidebarWidth", "pageCard", "showBookmarksBar", "bookmarksBarOnlyNewTab", "highContrastTabs", "dimSleeping", "pinsEverySpace"};
  if (key == "reduceMotion") Motion::apply();
  if (content.count(key)) compileShield();
  if (rules.count(key)) rebuildContentRules();
  if (looks.count(key)) { applyTheme(); applyCss(); applyTint(); refreshSpaces(); }
  if (layout.count(key)) rebuildLayout();
  if (key == "memoryMode" || key == "webrtc" || key == "blockAutoplay" || key == "hwAccel" || key == "smoothScroll" || key == "pageCache" ||
      key == "minFont" || key == "spellcheck" || key == "cookies" || key.compare(0, 5, "proxy") == 0) applySettingsToWebKit();
  if (key == "sleepTabs" || key == "sleepMinutes") tickSleep();
}

}  // namespace W
