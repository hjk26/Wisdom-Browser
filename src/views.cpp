// Wisdom browser core, part 3: web views, navigation policy, downloads, permissions, passwords, page tools.
#include "app.h"
#include <glib/gstdio.h>
#include <algorithm>
#include <cstring>

namespace W {

static std::string originOf(const std::string& url) {
  size_t p = url.find("://"); if (p == std::string::npos) return "";
  size_t b = p + 3, e = url.find_first_of("/?#", b);
  std::string a = url.substr(b, e == std::string::npos ? std::string::npos : e - b);
  size_t at = a.rfind('@'); if (at != std::string::npos) a = a.substr(at + 1);
  return url.substr(0, p) + "://" + a;
}
static bool isLocalHost(const std::string& h) {
  if (h == "localhost" || h.empty()) return true;
  auto ends = [&](const char* s) { size_t n = strlen(s); return h.size() >= n && h.compare(h.size() - n, n, s) == 0; };
  if (ends(".local") || ends(".localhost") || ends(".internal") || ends(".lan") || ends(".home") || ends(".test")) return true;
  if (h[0] == '[') return true;
  { int dots = 0, digits = 0; bool v4 = !h.empty(); for (char ch : h) { if (ch == '.') { dots++; digits = 0; } else if (ch >= '0' && ch <= '9') digits++; else { v4 = false; break; } } if (v4 && dots == 3 && digits > 0) return true; }   // plain IPv4: no certificates
  return false;
}
static std::string sanitizeName(const std::string& in) {
  char* b = g_path_get_basename(in.c_str()); std::string n = b; g_free(b);
  for (auto& c : n) if (c == '/' || c == '\\' || c == ':' || (unsigned char)c < 0x20) c = '_';
  if (n.empty() || n == "." || n == "..") n = "download";
  if (n[0] == '.') n = "_" + n;
  return n;
}

std::string Browser::siteHost(Tab* t) {
  if (!t) return "";
  std::string s = schemeOf(t->url);
  return (s == "http" || s == "https") ? hostOf(t->url) : "";
}

void Browser::setSiteFlag(const std::string& host, const std::string& key, const J& v) {
  if (host.empty()) return;
  Sites.edit(host)[key] = v; Sites.save();
  if (key == "shield") { compileShield([this]() { if (cur && cur->wv) webkit_web_view_reload(cur->wv); }); }
  else if (key == "darken" || key == "css" || key == "hide") rebuildContentRules();
  updateToolbar();
}

void Browser::toast(const std::string& msg) {
  showBar(msg, {}, "toast");
  g_timeout_add_seconds(4, [](gpointer) -> gboolean { if (B) B->clearBar("toast"); return G_SOURCE_REMOVE; }, nullptr);
}

// ------------------------------------------------------------------ evaluating scripts
struct EvalCtx { std::function<void(const std::string&)> cb; };
void Browser::evalUi(Tab* t, const std::string& script, std::function<void(const std::string&)> cb) {
  if (!t || !t->wv) { if (cb) cb(""); return; }
  EvalCtx* c = new EvalCtx{cb};
  webkit_web_view_evaluate_javascript(t->wv, script.c_str(), -1, JS::kWorld, nullptr, nullptr, [](GObject* o, GAsyncResult* r, gpointer d) {
    EvalCtx* c = (EvalCtx*)d; GError* e = nullptr; std::string out;
    JSCValue* v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, &e);
    if (e) g_error_free(e);
    if (v) { char* s = jsc_value_to_string(v); if (s) out = s; g_free(s); g_object_unref(v); }
    if (c->cb) c->cb(out);
    delete c;
  }, c);
}

// ------------------------------------------------------------------ view construction
WebKitWebView* Browser::makeView(Tab* t, WebKitWebView* related) {
  WebKitNetworkSession* net = t->priv ? netPrivate : netNormal;
  t->ucm = webkit_user_content_manager_new();
  webkit_user_content_manager_register_script_message_handler(t->ucm, "wisdom", JS::kWorld);
  int id = t->id;
  conn<void, JSCValue*>(t->ucm, "script-message-received::wisdom", [this, id](JSCValue* v) { if (Tab* x = tabById(id)) onMessage(x, v); });
  applyContent(t->ucm, t->priv, t->id);
  if (!related && S.str("memoryMode") == "lowest")
    for (Tab* x : tabs) if (x->wv && x != t && x->priv == t->priv) { related = x->wv; break; }
  GtkWidget* w = related
    ? GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "user-content-manager", t->ucm, "settings", wset, "related-view", related, nullptr))  // the related view already carries the network session
    : GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", net, "user-content-manager", t->ucm, "settings", wset, nullptr));
  gtk_widget_set_hexpand(w, TRUE); gtk_widget_set_vexpand(w, TRUE);
  t->wv = WEBKIT_WEB_VIEW(w);
  connectView(t);
  double z = S.num("defaultZoom") / 100.0; if (z > 0.1) webkit_web_view_set_zoom_level(t->wv, z);
  return t->wv;
}

static void promptAuth(Browser* b, WebKitAuthenticationRequest* req) {
  g_object_ref(req);
  GtkWidget* dlg = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(dlg), "Sign in"); gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
  gtk_window_set_transient_for(GTK_WINDOW(dlg), b->parentWin()); gtk_window_set_default_size(GTK_WINDOW(dlg), 380, -1);
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_widget_set_margin_top(box, 16); gtk_widget_set_margin_bottom(box, 16); gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16);
  std::string msg = std::string(webkit_authentication_request_get_host(req)) + " asks you to sign in";
  const char* realm = webkit_authentication_request_get_realm(req); if (realm && *realm) msg += "\n\xE2\x80\x9C" + std::string(realm) + "\xE2\x80\x9D";
  if (webkit_authentication_request_is_for_proxy(req)) msg = "Your proxy asks you to sign in";
  gtk_box_append(GTK_BOX(box), gtk_label_new(msg.c_str()));
  GtkWidget* u = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(u), "Username");
  GtkWidget* p = gtk_password_entry_new(); gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(p), TRUE);
  gtk_box_append(GTK_BOX(box), u); gtk_box_append(GTK_BOX(box), p);
  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_widget_set_halign(row, GTK_ALIGN_END);
  GtkWidget* cancel = gtk_button_new_with_label("Cancel"); GtkWidget* ok = gtk_button_new_with_label("Sign in"); gtk_widget_add_css_class(ok, "suggested-action");
  gtk_box_append(GTK_BOX(row), cancel); gtk_box_append(GTK_BOX(row), ok); gtk_box_append(GTK_BOX(box), row);
  gtk_window_set_child(GTK_WINDOW(dlg), box);
  auto done = std::make_shared<bool>(false);
  conn<void>(ok, "clicked", [=]() {
    *done = true;
    WebKitCredential* c = webkit_credential_new(gtk_editable_get_text(GTK_EDITABLE(u)), gtk_editable_get_text(GTK_EDITABLE(p)), WEBKIT_CREDENTIAL_PERSISTENCE_NONE);
    webkit_authentication_request_authenticate(req, c); webkit_credential_free(c);
    gtk_window_destroy(GTK_WINDOW(dlg));
  });
  conn<void>(cancel, "clicked", [=]() { gtk_window_destroy(GTK_WINDOW(dlg)); });
  conn<void>(dlg, "destroy", [=]() { if (!*done) webkit_authentication_request_cancel(req); g_object_unref(req); });
  gtk_window_present(GTK_WINDOW(dlg)); gtk_widget_grab_focus(u);
}

void Browser::connectView(Tab* t) {
  WebKitWebView* wv = t->wv; int id = t->id;
  auto T = [this, id]() { return tabById(id); };
  conn<void, GParamSpec*>(wv, "notify::title", [this, T](GParamSpec*) {
    Tab* x = T(); if (!x || !x->wv) return;
    const char* s = webkit_web_view_get_title(x->wv); x->title = s ? s : "";
    if (!x->priv) Hist.setTitle(x->url, x->title);
    updateRow(x); if (x == cur) gtk_window_set_title(GTK_WINDOW(win), x->title.empty() ? "Wisdom" : (x->title + " \xE2\x80\x94 Wisdom").c_str());
    saveSession();
  });
  conn<void, GParamSpec*>(wv, "notify::uri", [this, T](GParamSpec*) { if (Tab* x = T()) onUriChanged(x); });
  conn<void, GParamSpec*>(wv, "notify::estimated-load-progress", [this, T](GParamSpec*) {
    Tab* x = T(); if (!x || !x->wv) return; x->progress = webkit_web_view_get_estimated_load_progress(x->wv); if (x == cur) updateToolbar();
  });
  conn<void, GParamSpec*>(wv, "notify::is-playing-audio", [this, T](GParamSpec*) {
    Tab* x = T(); if (!x || !x->wv) return; x->audible = webkit_web_view_is_playing_audio(x->wv); if (x->audible) x->lastActive = time(nullptr); updateRow(x);
  });
  conn<void, GParamSpec*>(wv, "notify::favicon", [this, T](GParamSpec*) { if (Tab* x = T()) onFavicon(x); });
  conn<void, WebKitLoadEvent>(wv, "load-changed", [this, T](WebKitLoadEvent e) { if (Tab* x = T()) onLoadChanged(x, e); });
  conn<gboolean, WebKitPolicyDecision*, WebKitPolicyDecisionType>(wv, "decide-policy", [this, T](WebKitPolicyDecision* d, WebKitPolicyDecisionType ty) -> gboolean {
    Tab* x = T(); return x ? onDecide(x, d, ty) : FALSE; });
  conn<gboolean, WebKitPermissionRequest*>(wv, "permission-request", [this, T](WebKitPermissionRequest* r) -> gboolean {
    Tab* x = T(); if (!x) return FALSE; onPermission(x, r); return TRUE; });
  conn<gboolean, WebKitContextMenu*, WebKitHitTestResult*>(wv, "context-menu", [this, T](WebKitContextMenu* m, WebKitHitTestResult* h) -> gboolean {
    if (Tab* x = T()) { onContextMenu(x, m, h); }
    return FALSE; });
  conn<void>(wv, "close", [this, id]() { g_idle_add([](gpointer p) -> gboolean { if (Tab* x = B->tabById(GPOINTER_TO_INT(p))) B->closeTab(x, false); return G_SOURCE_REMOVE; }, GINT_TO_POINTER(id)); });
  conn<gboolean, WebKitAuthenticationRequest*>(wv, "authenticate", [this](WebKitAuthenticationRequest* r) -> gboolean { promptAuth(this, r); return TRUE; });
  conn<void, WebKitHitTestResult*, guint>(wv, "mouse-target-changed", [this](WebKitHitTestResult* h, guint) {
    if (!statusLbl) return;
    const char* u = webkit_hit_test_result_context_is_link(h) ? webkit_hit_test_result_get_link_uri(h) : nullptr;
    if (u && *u) {
      gtk_label_set_text(GTK_LABEL(statusLbl), u);
      gtk_widget_set_visible(statusLbl, TRUE);
    } else {
      gtk_widget_set_visible(statusLbl, FALSE);
    }
  });
  conn<gboolean>(wv, "enter-fullscreen", [this]() -> gboolean { gtk_widget_set_visible(header, FALSE); gtk_widget_set_visible(sideRev ? sideRev : sidebar, FALSE); return FALSE; });
  conn<gboolean>(wv, "leave-fullscreen", [this]() -> gboolean { gtk_widget_set_visible(header, TRUE); gtk_widget_set_visible(sideRev ? sideRev : sidebar, TRUE); return FALSE; });
  conn<gboolean, WebKitNotification*>(wv, "show-notification", [this](WebKitNotification* n) -> gboolean {
    GNotification* g = g_notification_new(webkit_notification_get_title(n)); const char* b = webkit_notification_get_body(n);
    if (b) g_notification_set_body(g, b);
    g_application_send_notification(G_APPLICATION(app), nullptr, g); g_object_unref(g); return TRUE; });
  conn<void, WebKitWebProcessTerminationReason>(wv, "web-process-terminated", [this, id](WebKitWebProcessTerminationReason r) {
    Tab* x = tabById(id); if (!x) return;
    showBar(r == WEBKIT_WEB_PROCESS_CRASHED ? "This page crashed." : "This page ran out of memory.", {{"Reload", [this, id]() { Tab* y = tabById(id); if (y && y->wv) webkit_web_view_reload(y->wv); }}}, "crash");
  });
  conn<gboolean, WebKitLoadEvent, const char*, GError*>(wv, "load-failed", [this, T](WebKitLoadEvent, const char* uri, GError* err) -> gboolean {
    Tab* x = T(); if (!x || !x->wv) return FALSE;
    if (g_error_matches(err, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED) || g_error_matches(err, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)) return FALSE;
    std::string u = uri ? uri : "";
    if (!x->upgradedFrom.empty() && u.compare(0, 8, "https://") == 0 && "http://" + u.substr(8) == x->upgradedFrom) {   // this site has no HTTPS: fall back once
      httpOk.insert(hostOf(u)); std::string back = x->upgradedFrom; x->upgradedFrom.clear(); webkit_web_view_load_uri(x->wv, back.c_str()); return TRUE;
    }
    webkit_web_view_load_alternate_html(x->wv, errorPage(u, err ? err->message : "The page could not be loaded.", false).c_str(), u.c_str(), nullptr);
    return TRUE;
  });
  conn<gboolean, const char*, GTlsCertificate*, GTlsCertificateFlags>(wv, "load-failed-with-tls-errors", [this, T](const char* uri, GTlsCertificate* cert, GTlsCertificateFlags fl) -> gboolean {
    Tab* x = T(); if (!x || !x->wv) return FALSE;
    std::string u = uri ? uri : "";
    if (!x->upgradedFrom.empty() && "http://" + u.substr(std::min<size_t>(8, u.size())) == x->upgradedFrom) { x->upgradedFrom.clear(); }
    if (x->badCert) g_object_unref(x->badCert);
    x->badCert = (GTlsCertificate*)g_object_ref(cert); x->badCertHost = hostOf(u); x->badUrl = u;
    std::string why = "The site's certificate can't be trusted.";
    if (fl & G_TLS_CERTIFICATE_EXPIRED) why = "The site's certificate has expired.";
    else if (fl & G_TLS_CERTIFICATE_BAD_IDENTITY) why = "The site's certificate is for a different address.";
    else if (fl & G_TLS_CERTIFICATE_UNKNOWN_CA) why = "The site's certificate was issued by an authority this computer doesn't know.";
    else if (fl & G_TLS_CERTIFICATE_NOT_ACTIVATED) why = "The site's certificate is not valid yet. Check this computer's clock.";
    webkit_web_view_load_alternate_html(x->wv, errorPage(u, why + " Someone could be intercepting your connection.", true).c_str(), u.c_str(), nullptr);
    return TRUE;
  });
  conn<WebKitWebView*, WebKitNavigationAction*>(wv, "create", [this, T](WebKitNavigationAction* a) -> WebKitWebView* {
    Tab* x = T(); if (!x) return nullptr;
    std::string uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a)) ? webkit_uri_request_get_uri(webkit_navigation_action_get_request(a)) : "";
    std::string host = siteHost(x);
    bool allowed = webkit_navigation_action_is_user_gesture(a) || Sites.str(host, "popups") == "allow";
    if (!allowed) {
      if (Sites.str(host, "popups") != "block") {
        std::string u = uri; int id2 = x->id;
        showBar("Wisdom blocked a pop-up from " + host + ".", {
          {"Open", [this, u]() { if (!u.empty()) newTab(u, true, cur && cur->priv); }},
          {"Always allow", [this, host]() { setSiteFlag(host, "popups", J("allow")); }}}, "popup");
        (void)id2;
      }
      return nullptr;
    }
    bool fg = webkit_navigation_action_get_mouse_button(a) != 2;
    Tab* n = newTab("", false, x->priv, x->space, false, true);   // not selected yet: its view must be built with its opener
    ensureView(n, x->wv);
    if (fg) selectTab(n);
    return n->wv;
  });
  // find
  WebKitFindController* fc = webkit_web_view_get_find_controller(wv);
  conn<void, guint>(fc, "counted-matches", [this, T](guint n) {
    Tab* x = T(); if (!x || x != cur || !findCount) return;
    gtk_label_set_text(GTK_LABEL(findCount), n == 0 ? "No matches" : (std::to_string(n) + (n == 1 ? " match" : " matches")).c_str());
  });
  conn<void>(fc, "failed-to-find-text", [this]() { if (findCount) gtk_label_set_text(GTK_LABEL(findCount), "No matches"); });
}

// ------------------------------------------------------------------ navigation
std::string Browser::currentUrl() { return cur ? cur->url : ""; }

static bool looksLikeHost(const std::string& s) {
  if (s.empty() || s.find(' ') != std::string::npos) return false;
  std::string h = s; size_t e = h.find_first_of("/?#"); if (e != std::string::npos) h = h.substr(0, e);
  size_t c = h.rfind(':');
  if (c != std::string::npos && h[0] != '[') { std::string port = h.substr(c + 1); if (port.empty() || port.find_first_not_of("0123456789") != std::string::npos) return false; h = h.substr(0, c); }
  if (h == "localhost" || (!h.empty() && h[0] == '[')) return true;
  if (h.find('.') == std::string::npos) return false;
  if (h.front() == '.' || h.back() == '.') return false;
  for (char ch : h) if (!(isalnum((unsigned char)ch) || ch == '.' || ch == '-' || ch == '_' || (unsigned char)ch >= 0x80)) return false;
  std::string tld = h.substr(h.rfind('.') + 1);
  bool ip = h.find_first_not_of("0123456789.") == std::string::npos;
  return ip || tld.size() >= 2;
}

std::string Browser::resolveInput(const std::string& in0, bool shift, bool& isSearch) {
  isSearch = false;
  std::string in = in0;
  while (!in.empty() && isspace((unsigned char)in.front())) in.erase(in.begin());
  while (!in.empty() && isspace((unsigned char)in.back())) in.pop_back();
  if (in.empty()) return "";
  std::string sch = schemeOf(in);
  if (!sch.empty() && in.find("://") == sch.size() + 0 + 0 + 0) {
    if (sch == "http" || sch == "https" || sch == "file" || sch == "wisdom" || sch == "ftp") return in;
  }
  if (in == "about:blank") return in;
  // site shortcuts: "yt cats"
  size_t sp = in.find(' ');
  const J& sc = S.v["siteShortcuts"];
  std::string first = sp == std::string::npos ? in : in.substr(0, sp);
  if (const J* t = sc.find(first)) {
    std::string tmpl = t->s, rest = sp == std::string::npos ? "" : in.substr(sp + 1);
    if (!rest.empty() || sp == std::string::npos) {
      if (rest.empty()) { size_t p = tmpl.find("%s"); std::string o = originOf(tmpl.substr(0, p == std::string::npos ? tmpl.size() : p)); if (!o.empty()) return o + "/"; }
      size_t p = tmpl.find("%s");
      if (p != std::string::npos) return tmpl.substr(0, p) + urlEncode(rest) + tmpl.substr(p + 2);
    }
  }
  if (in[0] == '/' || in.compare(0, 2, "~/") == 0) {
    std::string path = in[0] == '~' ? std::string(g_get_home_dir()) + in.substr(1) : in;
    if (g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) { gchar* u = g_filename_to_uri(path.c_str(), nullptr, nullptr); std::string r = u ? u : ""; g_free(u); if (!r.empty()) return r; }
  }
  if (looksLikeHost(in)) {
    std::string h = in.substr(0, in.find_first_of("/?#:")); if (!h.empty() && h[0] == '[') h = "[";
    bool local = isLocalHost(h);
    return (local || !S.on("httpsFirst") ? "http://" : "https://") + in;
  }
  isSearch = true;
  return searchUrl(shift ? S.str("shiftReturnEngine") : S.str("searchEngine"), in);
}

void Browser::navigate(Tab* t, const std::string& input, bool shift) {
  bool isSearch; std::string url = resolveInput(input, shift, isSearch);
  if (url.empty() || !t) return;
  t->upgradedFrom.clear();
  if (url.compare(0, 8, "https://") == 0 && input.find("://") == std::string::npos && !isSearch && S.on("httpsFirst"))
    t->upgradedFrom = "http://" + url.substr(8);       // typed without a scheme: try https, fall back once
  if (S.on("stripTrackers")) url = stripTrackingParams(url);
  t->url = url;
  ensureView(t);
  if (t->wv) webkit_web_view_load_uri(t->wv, url.c_str());
  if (t == cur && t->wv) gtk_widget_grab_focus(GTK_WIDGET(t->wv));
}

void Browser::go(const std::string& input, bool shift) {
  if (!cur) { newTab("wisdom://newtab"); }
  if (input.find_first_not_of(" \t\n") == std::string::npos) { shake(addr); return; }
  navigate(cur, input, shift);
}

void Browser::onUriChanged(Tab* t) {
  if (!t->wv) return;
  const char* u = webkit_web_view_get_uri(t->wv);
  std::string nu = u ? u : "";
  if (nu.empty()) return;
  t->url = nu;
  std::string h = hostOf(nu);
  if (!h.empty() && h != t->favHost) { t->favHost = h; updateRow(t); }
  if (t == cur) { updateAddrText(); updateToolbar(); updateBookmarksBar(); }
  saveSession();
}

void Browser::onLoadChanged(Tab* t, WebKitLoadEvent ev) {
  if (!t->wv) return;
  switch (ev) {
    case WEBKIT_LOAD_STARTED:
      t->loading = true; t->loginSeen = false; t->progress = 0.05; clearBar("login"); clearBar("pw"); updateRow(t); break;
    case WEBKIT_LOAD_COMMITTED: {
      const char* u = webkit_web_view_get_uri(t->wv); std::string url = u ? u : "";
      if (!t->badUrl.empty() && url != t->badUrl) { t->badUrl.clear(); t->badCertHost.clear(); }
      if (!url.empty() && t->upgradedFrom == url) t->upgradedFrom.clear();     // redirected back to http: stay there
      std::string host = hostOf(url);
      if (schemeOf(url) == "http" || schemeOf(url) == "https") {
        double z = Sites.num(host, "zoom", S.num("defaultZoom") / 100.0);
        webkit_web_view_set_zoom_level(t->wv, z > 0.1 ? z : 1.0);
      }
      if (t == cur) { showFind(false); updateBookmarksBar(); }
      break;
    }
    case WEBKIT_LOAD_FINISHED: {
      t->loading = false; t->progress = 0; updateRow(t);
      const char* u = webkit_web_view_get_uri(t->wv); const char* ti = webkit_web_view_get_title(t->wv);
      if (!t->priv && u && schemeOf(u) != "wisdom") Hist.visit(u, ti ? ti : "");
      if (t == cur) updateToolbar();
      saveSession();
      break;
    }
    default: break;
  }
  if (t == cur) updateToolbar();
}

bool Browser::onDecide(Tab* t, WebKitPolicyDecision* d, WebKitPolicyDecisionType type) {
  if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return FALSE;
  WebKitNavigationAction* a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(d));
  const char* ru = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
  std::string uri = ru ? ru : "";
  std::string sch = schemeOf(uri), host = hostOf(uri);
  bool gesture = webkit_navigation_action_is_user_gesture(a);
  WebKitNavigationType nt = webkit_navigation_action_get_navigation_type(a);
  bool reload = nt == WEBKIT_NAVIGATION_TYPE_RELOAD || nt == WEBKIT_NAVIGATION_TYPE_BACK_FORWARD;

  if (sch == "wisdom") {
    if (uri.compare(0, 16, "wisdom://proceed") == 0) {
      webkit_policy_decision_ignore(d);
      if (!t->badUrl.empty() && t->badCert && !t->badCertHost.empty()) {
        webkit_network_session_allow_tls_certificate_for_host(t->priv ? netPrivate : netNormal, t->badCert, t->badCertHost.c_str());
        std::string u = t->badUrl; t->badUrl.clear(); webkit_web_view_load_uri(t->wv, u.c_str());
      }
      return TRUE;
    }
    // only wisdom:// pages, the address bar or a deliberate click may open internal pages
    std::string from = schemeOf(t->url);
    if (from != "wisdom" && !gesture && !reload && !t->url.empty()) { webkit_policy_decision_ignore(d); return TRUE; }
    return FALSE;
  }
  if (sch == "http" || sch == "https") {
    if (sch == "http" && S.on("httpsFirst") && !reload && !isLocalHost(host) && !httpOk.count(host) && t->upgradedFrom != uri) {
      std::string https = "https://" + uri.substr(7);
      webkit_policy_decision_ignore(d);
      t->upgradedFrom = uri;
      webkit_web_view_load_uri(t->wv, https.c_str());
      return TRUE;
    }
    if (sch == "http" && t->upgradedFrom == uri) { httpOk.insert(host); t->upgradedFrom.clear(); }   // https sent us back to http
    if (S.on("stripTrackers") && uri.find('?') != std::string::npos && !reload) {
      std::string clean = stripTrackingParams(uri);
      if (clean != uri) { webkit_policy_decision_ignore(d); webkit_web_view_load_uri(t->wv, clean.c_str()); return TRUE; }
    }
    if (t->pinned && S.on("linksFromPinsNewTab") && gesture && nt == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED && !t->url.empty() && hostOf(t->url) != host) {
      webkit_policy_decision_ignore(d); newTab(uri, true, t->priv, t->space, false, true); return TRUE;
    }
    return FALSE;
  }
  if (sch == "file" || sch == "about" || sch == "data" || sch == "blob" || sch == "javascript" || sch == "ftp" || sch == "view-source") return FALSE;
  // everything else (mailto:, tel:, zoom:, magnet: ...) belongs to another app: ask first, only for a real click
  webkit_policy_decision_ignore(d);
  if (gesture) {
    std::string u = uri;
    std::string label = sch + ":";
    showBar("Open " + label + " link in another app?", {{"Open", [u]() { GError* e = nullptr; g_app_info_launch_default_for_uri(u.c_str(), nullptr, &e); if (e) g_error_free(e); }}}, "extapp");
  }
  return TRUE;
}

void Browser::onFavicon(Tab* t) {
  if (!t->wv) return;
  GdkTexture* tex = (GdkTexture*)webkit_web_view_get_favicon(t->wv);
  if (!tex) return;
  std::string host = hostOf(t->url);
  if (!t->priv) cacheFavicon(host, tex);
  else { /* private tabs keep icons in memory only */ }
  t->favHost = host;
  if (t->priv) { gtk_image_set_from_paintable(GTK_IMAGE(t->icon), GDK_PAINTABLE(tex)); gtk_image_set_pixel_size(GTK_IMAGE(t->icon), 16); }
  else updateRow(t);
}

// ------------------------------------------------------------------ messages from pages (isolated world only)
void Browser::onMessage(Tab* t, JSCValue* v) {
  char* js = jsc_value_to_json(v, 0); if (!js) return;
  bool ok; J m = J::parse(js, &ok); g_free(js);
  if (!ok || !m.isObj()) return;
  std::string type = m.str("t");
  std::string topOrigin = originOf(t->url);
  if (type == "back") { if (t->wv && webkit_web_view_can_go_back(t->wv)) webkit_web_view_go_back(t->wv); return; }
  if (type == "hide") {
    std::string host = m.str("host"), sel = m.str("selector");
    if (host.empty() || sel.empty() || host != hostOf(t->url)) return;
    J& site = Sites.edit(host); J& arr = site["hide"]; if (!arr.isArr()) arr = J::arr();
    for (auto& x : arr.a) if (x.s == sel) return;
    arr.push(J(sel)); Sites.save(); rebuildContentRules();
    toast("Hidden on " + host + ". Settings \xE2\x80\xBA Hide Elements shows it again.");
    return;
  }
  if (t->priv || !S.on("savePasswords")) return;
  std::string origin = m.str("origin");
  if (origin.empty() || (origin.compare(0, 8, "https://") != 0 && origin.compare(0, 16, "http://localhost") != 0 && origin.compare(0, 16, "http://127.0.0.1") != 0)) return;
  std::string host = hostOf(origin);
  if (Sites.boolean(host, "neverSave", false)) return;
  if (type == "login-form") {
    if (origin != topOrigin || t->loginSeen) return;
    t->loginSeen = true; askLoginFill(t); return;
  }
  if (type == "save-pw") {
    std::string user = m.str("user"), pass = m.str("pass");
    if (pass.empty()) return;
    bool same = false, sameUser = false;
    for (auto& c : vaultFor(origin)) { if (c.user == user) { sameUser = true; if (c.pass == pass) same = true; } }
    if (same) return;
    std::string what = user.empty() ? "this sign-in" : user;
    showBar(std::string(sameUser ? "Update the saved password for " : "Save the password for ") + what + " on " + host + "?", {
      {sameUser ? "Update" : "Save", [this, origin, user, pass]() { if (!vaultSave(origin, user, pass)) toast("Couldn't reach the system keyring. Is it unlocked?"); else toast("Saved to your system keyring."); clearBar("pw"); }},
      {"Never for this site", [this, host]() { setSiteFlag(host, "neverSave", J(true)); clearBar("pw"); }},
      {"Not now", [this]() { clearBar("pw"); }}}, "pw");
  }
}

void Browser::askLoginFill(Tab* t) {
  std::string origin = originOf(t->url);
  auto creds = vaultFor(origin);
  if (creds.empty()) return;
  int id = t->id;
  std::vector<std::pair<std::string, std::function<void()>>> btns;
  for (size_t i = 0; i < creds.size() && i < 3; i++) {
    Cred c = creds[i];
    btns.push_back({c.user.empty() ? "Fill saved sign-in" : "Fill " + c.user, [this, id, c, origin]() {
      Tab* x = tabById(id); if (!x || originOf(x->url) != origin) return;     // never fill a page that is no longer that site
      std::string js = "window.__wisdomFill(" + [&] { std::string s; J::esc(s, c.user); return s; }() + "," + [&] { std::string s; J::esc(s, c.pass); return s; }() + ")";
      evalUi(x, js); clearBar("login"); if (x->wv) gtk_widget_grab_focus(GTK_WIDGET(x->wv));
    }});
  }
  btns.push_back({"Not now", [this]() { clearBar("login"); }});
  showBar("Sign in to " + hostOf(origin) + " with a saved account?", btns, "login");
}

// ------------------------------------------------------------------ permissions
void Browser::onPermission(Tab* t, WebKitPermissionRequest* r) {
  std::string host = hostOf(t->url);
  std::vector<std::string> kinds; std::string what;
  if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(r)) {
    auto* u = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(r);
    if (webkit_user_media_permission_is_for_video_device(u)) kinds.push_back("camera");
    if (webkit_user_media_permission_is_for_audio_device(u)) kinds.push_back("microphone");
    if (webkit_user_media_permission_is_for_display_device(u)) kinds.push_back("screen");
  } else if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(r)) kinds.push_back("location");
  else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(r)) kinds.push_back("notifications");
  else if (WEBKIT_IS_POINTER_LOCK_PERMISSION_REQUEST(r)) { webkit_permission_request_allow(r); return; }
  else { webkit_permission_request_deny(r); return; }          // storage-access, clipboard, DRM, device enumeration: no
  if (kinds.empty()) { webkit_permission_request_deny(r); return; }
  for (size_t i = 0; i < kinds.size(); i++) what += (i ? " and " : "") + kinds[i];
  bool allow = true, block = false;
  for (auto& k : kinds) { std::string p = Sites.str(host, "perm:" + k); if (p != "allow") allow = false; if (p == "deny") block = true; }
  if (t->priv) { allow = false; block = false; }              // private tabs never remember
  if (allow) { webkit_permission_request_allow(r); return; }
  if (block || !S.on("askPermissions") || host.empty()) { webkit_permission_request_deny(r); return; }
  g_object_ref(r);
  bool priv = t->priv;
  auto decide = [this, r, host, kinds, priv](bool yes) {
    if (yes) webkit_permission_request_allow(r); else webkit_permission_request_deny(r);
    if (!priv) for (auto& k : kinds) { Sites.edit(host)["perm:" + k] = yes ? "allow" : "deny"; }
    Sites.save(); g_object_unref(r); clearBar("perm:" + host);
  };
  showBar(host + " wants to use your " + what + ".", {
    {"Allow", [decide]() { decide(true); }},
    {"Block", [decide]() { decide(false); }}}, "perm:" + host);
}

// ------------------------------------------------------------------ context menu
void Browser::onContextMenu(Tab* t, WebKitContextMenu* menu, WebKitHitTestResult* hit) {
  int id = t->id;
  auto add = [&](const char* label, std::function<void()> fn) {
    GSimpleAction* act = g_simple_action_new("wz", nullptr);
    conn<void, GVariant*>(act, "activate", [fn](GVariant*) { fn(); });
    webkit_context_menu_append(menu, webkit_context_menu_item_new_from_gaction(G_ACTION(act), label, nullptr));
    g_object_unref(act);
  };
  webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
  if (webkit_hit_test_result_context_is_link(hit)) {
    std::string link = webkit_hit_test_result_get_link_uri(hit);
    add("Open Link in Background Tab", [this, id, link]() { Tab* x = tabById(id); newTab(link, false, x && x->priv, x ? x->space : -1, false, true); });
    add("Peek at Link", [this, id, link]() { Tab* x = tabById(id); openPeek(link, x && x->priv); });
    add("Open Link in Private Tab", [this, link]() { newTab(link, true, true); });
    add("Open Link in Split View", [this, id, link]() { Tab* x = tabById(id); if (!x) return; Tab* n = newTab(link, false, x->priv, x->space, false, true); splitWith(x, n); });
    add("Copy Clean Link", [link]() { gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), stripTrackingParams(link).c_str()); });
  }
  add("Hide an Element\xE2\x80\xA6", [this, id]() { Tab* x = tabById(id); if (x) { if (cur != x) selectTab(x); pickHide(); } });
  add("Reader Mode", [this, id]() { Tab* x = tabById(id); if (x) { if (cur != x) selectTab(x); reader(); } });
}

// ------------------------------------------------------------------ downloads
std::string Browser::downloadDir() {
  std::string d = S.str("downloadDir");
  if (!d.empty() && g_file_test(d.c_str(), G_FILE_TEST_IS_DIR)) return d;
  const char* x = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
  return x ? x : g_get_home_dir();
}

static std::string uniquePath(const std::string& dir, const std::string& name) {
  std::string p = dir + "/" + name;
  if (!g_file_test(p.c_str(), G_FILE_TEST_EXISTS)) return p;
  size_t dot = name.rfind('.'); std::string stem = dot == std::string::npos || dot == 0 ? name : name.substr(0, dot), ext = dot == std::string::npos || dot == 0 ? "" : name.substr(dot);
  for (int i = 1; i < 10000; i++) { p = dir + "/" + stem + " (" + std::to_string(i) + ")" + ext; if (!g_file_test(p.c_str(), G_FILE_TEST_EXISTS)) return p; }
  return p;
}

void Browser::onDownload(WebKitDownload* d, bool priv) {
  Dl* x = new Dl; x->id = nextDl++; x->d = (WebKitDownload*)g_object_ref(d);
  WebKitURIRequest* rq = webkit_download_get_request(d);
  x->url = webkit_uri_request_get_uri(rq) ? webkit_uri_request_get_uri(rq) : ""; x->host = hostOf(x->url);
  dls.push_back(x);
  flyDownload();
  (void)priv;
  conn<gboolean, const char*>(d, "decide-destination", [this, x](const char* suggested) -> gboolean {
    std::string name = sanitizeName(suggested ? suggested : "download");
    x->name = name;
    if (S.on("askWhereToSave")) {
      pickFile("Save " + name, true, name, [x](const std::string& path) {
        if (path.empty()) { webkit_download_cancel(x->d); x->failed = true; return; }
        webkit_download_set_allow_overwrite(x->d, TRUE); webkit_download_set_destination(x->d, path.c_str());
      });
      return TRUE;
    }
    std::string path = uniquePath(downloadDir(), name);
    webkit_download_set_allow_overwrite(x->d, FALSE); webkit_download_set_destination(x->d, path.c_str());
    return TRUE;
  });
  conn<void, const char*>(d, "created-destination", [x](const char* dest) { x->path = dest ? dest : ""; char* b = g_path_get_basename(x->path.c_str()); x->name = b; g_free(b); });
  conn<void, guint64>(d, "received-data", [x](guint64) {
    x->received = (long)webkit_download_get_received_data_length(x->d);
    WebKitURIResponse* rs = webkit_download_get_response(x->d); if (rs) x->total = (long)webkit_uri_response_get_content_length(rs);
    x->progress = webkit_download_get_estimated_progress(x->d);
  });
  conn<void>(d, "finished", [this, x]() {
    if (x->failed) return;
    x->done = true; x->progress = 1; x->received = (long)webkit_download_get_received_data_length(x->d);
    std::string path = x->path, name = x->name;
    showBar("Downloaded " + name, {
      {"Open", [path]() { gchar* u = g_filename_to_uri(path.c_str(), nullptr, nullptr); if (u) { g_app_info_launch_default_for_uri(u, nullptr, nullptr); g_free(u); } }},
      {"Show in folder", [path]() { gchar* dir = g_path_get_dirname(path.c_str()); gchar* u = g_filename_to_uri(dir, nullptr, nullptr); if (u) { g_app_info_launch_default_for_uri(u, nullptr, nullptr); g_free(u); } g_free(dir); }}}, "dl");
  });
  conn<void, GError*>(d, "failed", [this, x](GError* e) {
    bool cancelled = e && g_error_matches(e, WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER);
    x->failed = true;
    if (!cancelled) toast("Download failed: " + x->name);
  });
  updateToolbar();
}

// ------------------------------------------------------------------ page tools
void Browser::pickHide() {
  if (!cur || !cur->wv || siteHost(cur).empty()) { toast("Hide Elements works on web pages."); return; }
  evalUi(cur, JS::kPicker);
  gtk_widget_grab_focus(GTK_WIDGET(cur->wv));
}

void Browser::reader() {
  if (!cur || !cur->wv || siteHost(cur).empty()) { toast("Reading mode works on web pages."); return; }
  std::string th = S.str("theme"); bool dark = S.on("readerFollowsTheme") && (th == "dark" || (th == "system" && systemDark));
  J o = J::obj(); o["dark"] = dark; o["font"] = S.str("readerFont"); o["size"] = S.num("readerSize");
  evalUi(cur, std::string(JS::kReader) + "(" + o.dump() + ")", [this](const std::string& r) { if (r != "true") toast("Couldn't find an article on this page."); });
}

void Browser::zoom(int dir) {
  if (!cur || !cur->wv) return;
  double z = webkit_web_view_get_zoom_level(cur->wv);
  double nz = dir == 0 ? S.num("defaultZoom") / 100.0 : std::max(0.3, std::min(5.0, z + (dir > 0 ? 0.1 : -0.1)));
  webkit_web_view_set_zoom_level(cur->wv, nz);
  std::string host = siteHost(cur);
  if (!host.empty()) { if (dir == 0) { if (J* s = Sites.get(host)) s->erase("zoom"); } else Sites.edit(host)["zoom"] = nz; Sites.save(); }
  toast("Zoom " + std::to_string((int)(nz * 100 + 0.5)) + "%");
}

void Browser::toggleBookmark() {
  if (!cur || siteHost(cur).empty()) return;
  if (BM.find(cur->url)) { BM.removeUrl(cur->url); toast("Bookmark removed"); }
  else { BM.add(cur->title, cur->url); toast("Bookmarked"); }
  updateToolbar(); updateBookmarksBar();
}

void Browser::toggleShield() {
  std::string host = siteHost(cur); if (host.empty()) return;
  bool on = Sites.boolean(host, "shield", true);
  setSiteFlag(host, "shield", J(!on));
  toast(on ? "Blocking is off for " + host : "Blocking is on for " + host);
}

void Browser::printPage() {
  if (!cur || !cur->wv) return;
  WebKitPrintOperation* op = webkit_print_operation_new(cur->wv);
  webkit_print_operation_run_dialog(op, parentWin());
  g_object_unref(op);
}

void Browser::savePage() {
  if (!cur || !cur->wv || siteHost(cur).empty()) return;
  int id = cur->id; std::string name = (cur->title.empty() ? "page" : sanitizeName(cur->title)) + ".mhtml";
  pickFile("Save page", true, name, [this, id](const std::string& path) {
    Tab* x = tabById(id); if (path.empty() || !x || !x->wv) return;
    GFile* f = g_file_new_for_path(path.c_str());
    webkit_web_view_save_to_file(x->wv, f, WEBKIT_SAVE_MODE_MHTML, nullptr, [](GObject* o, GAsyncResult* r, gpointer) {
      GError* e = nullptr; webkit_web_view_save_to_file_finish(WEBKIT_WEB_VIEW(o), r, &e);
      if (e) { B->toast(std::string("Couldn't save the page: ") + e->message); g_error_free(e); } else B->toast("Page saved");
    }, nullptr);
    g_object_unref(f);
  });
}

void Browser::capture(bool full) {
  if (!cur || !cur->wv) return;
  int id = cur->id;
  webkit_web_view_get_snapshot(cur->wv, full ? WEBKIT_SNAPSHOT_REGION_FULL_DOCUMENT : WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE, nullptr,
    [](GObject* o, GAsyncResult* r, gpointer) {
      GError* e = nullptr; GdkTexture* tex = (GdkTexture*)webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(o), r, &e);
      if (e) { B->toast("Couldn't capture the page"); g_error_free(e); return; }
      const char* pics = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
      std::string dir = pics ? pics : g_get_home_dir();
      GDateTime* now = g_date_time_new_now_local(); char* ts = g_date_time_format(now, "%Y-%m-%d %H.%M.%S"); g_date_time_unref(now);
      std::string path = dir + "/Wisdom " + ts + ".png"; g_free(ts);
      gdk_texture_save_to_png(tex, path.c_str());
      gdk_clipboard_set_texture(gdk_display_get_clipboard(gdk_display_get_default()), tex);
      g_object_unref(tex);
      B->toast("Captured. Saved to Pictures and copied.");
    }, nullptr);
  (void)id;
}

// floating video ------------------------------------------------------
void Browser::openFloat(const std::string& pageUrl, const std::string& src, double tm, int w, int h, bool priv) {
  GtkWidget* win2 = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(win2), "Wisdom video");
  int width = (int)S.num("floatVideoSize"); if (width < 200) width = 420;
  int height = (w > 0 && h > 0) ? width * h / w : width * 9 / 16;
  gtk_window_set_default_size(GTK_WINDOW(win2), width, height);
  gtk_window_set_transient_for(GTK_WINDOW(win2), parentWin());
  WebKitNetworkSession* net = priv ? netPrivate : netNormal;
  WebKitUserContentManager* ucm = webkit_user_content_manager_new();
  GtkWidget* v = GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", net, "user-content-manager", ucm, "settings", wset, nullptr));
  g_object_unref(ucm);
  gtk_window_set_child(GTK_WINDOW(win2), v);
  if (!src.empty()) {
    webkit_web_view_load_uri(WEBKIT_WEB_VIEW(v), ("wisdom://float?src=" + urlEncode(src) + "&t=" + std::to_string(tm)).c_str());
  } else {
    webkit_web_view_load_uri(WEBKIT_WEB_VIEW(v), pageUrl.c_str());
    double t0 = tm;
    conn<void, WebKitLoadEvent>(v, "load-changed", [v, t0](WebKitLoadEvent e) {
      if (e != WEBKIT_LOAD_FINISHED) return;
      std::string js = std::string(JS::kVideoOnly) + "(" + std::to_string(t0) + ")";
      webkit_web_view_evaluate_javascript(WEBKIT_WEB_VIEW(v), js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
    });
  }
  conn<void>(win2, "destroy", []() {});
  gtk_window_present(GTK_WINDOW(win2));
}

// peek: a link in a small window over the page; "Open as tab" keeps it ----------
void Browser::openPeek(const std::string& url, bool priv) {
  GtkWidget* win2 = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(win2), "Peek");
  gtk_window_set_default_size(GTK_WINDOW(win2), 940, 680);
  gtk_window_set_transient_for(GTK_WINDOW(win2), parentWin());
  WebKitNetworkSession* net = priv ? netPrivate : netNormal;
  WebKitUserContentManager* ucm = webkit_user_content_manager_new();
  applyContent(ucm, priv, -1);
  GtkWidget* v = GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", net, "user-content-manager", ucm, "settings", wset, nullptr));
  g_object_unref(ucm);
  gtk_widget_set_hexpand(v, TRUE); gtk_widget_set_vexpand(v, TRUE);
  GtkWidget* hb = gtk_header_bar_new();
  GtkWidget* open = gtk_button_new_with_label("Open as tab");
  GtkWidget* title = gtk_label_new("Peek"); gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END); gtk_label_set_max_width_chars(GTK_LABEL(title), 48);
  gtk_header_bar_set_title_widget(GTK_HEADER_BAR(hb), title);
  gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), open);
  gtk_window_set_titlebar(GTK_WINDOW(win2), hb);
  gtk_window_set_child(GTK_WINDOW(win2), v);
  conn<void, GParamSpec*>(v, "notify::title", [v, title](GParamSpec*) { const char* t = webkit_web_view_get_title(WEBKIT_WEB_VIEW(v)); if (t && *t) gtk_label_set_text(GTK_LABEL(title), t); });
  conn<void>(open, "clicked", [this, v, win2, priv]() {
    const char* u = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(v)); std::string s = u ? u : "";
    gtk_window_destroy(GTK_WINDOW(win2)); if (!s.empty()) newTab(s, true, priv, -1, false, true);
  });
  GtkEventController* key = gtk_event_controller_key_new();
  conn<gboolean, guint, guint, GdkModifierType>(key, "key-pressed", [win2](guint k, guint, GdkModifierType) -> gboolean {
    if (k == GDK_KEY_Escape) { gtk_window_destroy(GTK_WINDOW(win2)); return TRUE; } return FALSE; });
  gtk_widget_add_controller(win2, key);
  webkit_web_view_load_uri(WEBKIT_WEB_VIEW(v), url.c_str());
  gtk_window_present(GTK_WINDOW(win2));
}

// what's playing: tabs making sound, with go-to and mute --------------------
void Browser::showPlaying() {
  GtkWidget* win2 = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(win2), "Playing now");
  gtk_window_set_default_size(GTK_WINDOW(win2), 420, -1);
  gtk_window_set_transient_for(GTK_WINDOW(win2), parentWin());
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 14); gtk_widget_set_margin_start(box, 14); gtk_widget_set_margin_end(box, 14);
  int n = 0;
  for (Tab* t : tabs) {
    if (!t->wv || !(t->audible || t->muted)) continue;
    n++; int id = t->id;
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* l = gtk_label_new(t->title.empty() ? t->url.c_str() : t->title.c_str());
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END); gtk_widget_set_hexpand(l, TRUE); gtk_label_set_xalign(GTK_LABEL(l), 0);
    GtkWidget* go = gtk_button_new_with_label("Go to tab");
    GtkWidget* mute = gtk_button_new_with_label(t->muted ? "Unmute" : "Mute");
    conn<void>(go, "clicked", [this, id, win2]() { if (Tab* x = tabById(id)) selectTab(x); gtk_window_destroy(GTK_WINDOW(win2)); });
    conn<void>(mute, "clicked", [this, id, mute]() {
      Tab* x = tabById(id); if (!x || !x->wv) return; x->muted = !x->muted;
      webkit_web_view_set_is_muted(x->wv, x->muted); gtk_button_set_label(GTK_BUTTON(mute), x->muted ? "Unmute" : "Mute"); updateRow(x); });
    gtk_box_append(GTK_BOX(row), l); gtk_box_append(GTK_BOX(row), go); gtk_box_append(GTK_BOX(row), mute); gtk_box_append(GTK_BOX(box), row);
  }
  if (!n) { GtkWidget* l = gtk_label_new("Nothing is playing sound right now."); gtk_box_append(GTK_BOX(box), l); }
  gtk_window_set_child(GTK_WINDOW(win2), box);
  GtkEventController* key = gtk_event_controller_key_new();
  conn<gboolean, guint, guint, GdkModifierType>(key, "key-pressed", [win2](guint k, guint, GdkModifierType) -> gboolean {
    if (k == GDK_KEY_Escape) { gtk_window_destroy(GTK_WINDOW(win2)); return TRUE; } return FALSE; });
  gtk_widget_add_controller(win2, key);
  gtk_window_present(GTK_WINDOW(win2));
}

void Browser::floatVideo() {
  if (!cur || !cur->wv) return;
  int id = cur->id;
  webkit_web_view_evaluate_javascript(cur->wv, JS::kVideoInfo, -1, nullptr, nullptr, nullptr, [](GObject* o, GAsyncResult* r, gpointer d) {
    int id = GPOINTER_TO_INT(d); GError* e = nullptr; std::string out;
    JSCValue* v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, &e);
    if (e) g_error_free(e);
    if (v) { char* s = jsc_value_to_string(v); if (s) out = s; g_free(s); g_object_unref(v); }
    Tab* t = B->tabById(id); if (!t) return;
    if (out.empty()) { B->toast("No video found on this page."); return; }
    bool ok; J j = J::parse(out, &ok); if (!ok) return;
    std::string src = j.str("src"); std::string sch = schemeOf(src);
    bool direct = (sch == "http" || sch == "https") && src.find(".m3u8") == std::string::npos && src.find(".mpd") == std::string::npos;
    B->openFloat(t->url, direct ? src : "", j.num("t"), (int)j.num("w"), (int)j.num("h"), t->priv);
    webkit_web_view_evaluate_javascript(t->wv, "document.querySelectorAll('video').forEach(function(v){v.pause()})", -1, nullptr, nullptr, nullptr, nullptr, nullptr);
  }, GINT_TO_POINTER(id));
}

}  // namespace W
