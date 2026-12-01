// Wisdom browser core, part 4: window, layout, address bar, find, switcher, bars, shortcuts.
#include "app.h"
#include "motion.h"
#include <libsoup/soup.h>
#include <glib/gstdio.h>
#include <algorithm>
#include <cstring>

namespace W {

static std::map<std::string, GtkWidget*>& bars() { static std::map<std::string, GtkWidget*> m; return m; }
static unsigned toastGen = 0;

// ------------------------------------------------------------------ notification bars
void Browser::clearBar(const std::string& key) {
  auto& m = bars(); auto it = m.find(key);
  if (it == m.end()) return;
  GtkWidget* rev = it->second; GtkWidget* bx = barBox; m.erase(it);
  Motion::leave(rev, [rev, bx]() { if (gtk_widget_get_parent(rev) == bx) gtk_box_remove(GTK_BOX(bx), rev); g_object_unref(rev); });
}

void Browser::showBar(const std::string& msg, const std::vector<std::pair<std::string, std::function<void()>>>& buttons, const std::string& key) {
  if (!barBox) return;
  if (!key.empty()) clearBar(key);
  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_add_css_class(row, "wz-bar");
  GtkWidget* rev = Motion::makeRevealer(row, false);
  GtkWidget* l = gtk_label_new(msg.c_str());
  gtk_label_set_xalign(GTK_LABEL(l), 0); gtk_widget_set_hexpand(l, TRUE); gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
  gtk_box_append(GTK_BOX(row), l);
  for (auto& b : buttons) {
    GtkWidget* btn = gtk_button_new_with_label(b.first.c_str());
    auto fn = b.second;
    conn<void>(btn, "clicked", [fn]() { fn(); });
    gtk_box_append(GTK_BOX(row), btn);
  }
  if (key != "toast") {
    GtkWidget* x = gtk_button_new_from_icon_name("window-close-symbolic"); gtk_widget_add_css_class(x, "flat");
    std::string k = key;
    conn<void>(x, "clicked", [this, k, rev]() { if (k.empty()) { GtkWidget* bx = barBox; g_object_ref(rev); Motion::leave(rev, [rev, bx]() { if (gtk_widget_get_parent(rev) == bx) gtk_box_remove(GTK_BOX(bx), rev); g_object_unref(rev); }); } else clearBar(k); });
    gtk_box_append(GTK_BOX(row), x);
  }
  gtk_box_append(GTK_BOX(barBox), rev); Motion::enter(rev);
  if (!key.empty()) bars()[key] = g_object_ref(rev);
  if (key == "toast") {
    unsigned my = ++toastGen;
    g_timeout_add_seconds(4, [](gpointer p) -> gboolean { if (B && toastGen == GPOINTER_TO_UINT(p)) B->clearBar("toast"); return G_SOURCE_REMOVE; }, GUINT_TO_POINTER(my));
  }
}

// ------------------------------------------------------------------ toolbar state
void Browser::updateToolbar() {
  if (!btnBack) return;
  bool hasWv = cur && cur->wv;
  gtk_widget_set_sensitive(btnBack, hasWv && webkit_web_view_can_go_back(cur->wv));
  gtk_widget_set_sensitive(btnFwd, hasWv && webkit_web_view_can_go_forward(cur->wv));
  bool loading = cur && cur->loading;
  gtk_button_set_icon_name(GTK_BUTTON(btnReload), loading ? "process-stop-symbolic" : "view-refresh-symbolic");
  gtk_widget_set_tooltip_text(btnReload, loading ? "Stop" : "Reload");
  gtk_entry_set_progress_fraction(GTK_ENTRY(addr), loading ? std::max(0.05, cur->progress) : 0.0);
  std::string host = siteHost(cur);
  bool web = !host.empty();
  gtk_widget_set_visible(btnStar, web); gtk_widget_set_visible(btnShield, web);
  if (web) {
    bool marked = BM.find(cur->url) != nullptr;
    gtk_button_set_icon_name(GTK_BUTTON(btnStar), marked ? "starred-symbolic" : "non-starred-symbolic");
    gtk_widget_set_tooltip_text(btnStar, marked ? "Remove bookmark" : "Bookmark this page");
    bool on = S.on("shield") && Sites.boolean(host, "shield", true);
    if (on) gtk_widget_remove_css_class(btnShield, "wz-shieldoff"); else gtk_widget_add_css_class(btnShield, "wz-shieldoff");
    gtk_widget_set_tooltip_text(btnShield, on ? ("Ads and trackers are blocked on " + host + "\nClick to allow them here").c_str() : ("Blocking is off on " + host + "\nClick to turn it on").c_str());
  }
  bool active = false; int n = 0;
  for (Dl* d : dls) if (!d->done && !d->failed) { active = true; n++; }
  gtk_widget_set_visible(btnDl, S.on("downloadsButton") || active);
  gtk_widget_set_tooltip_text(btnDl, active ? (std::to_string(n) + " download" + (n > 1 ? "s" : "") + " in progress").c_str() : "Downloads");
}

void Browser::updateAddrText() {
  if (!addr) return;
  std::string show;
  if (cur) { show = cur->url; if (show == "wisdom://newtab") show = ""; }
  suppressAddr = true; gtk_editable_set_text(GTK_EDITABLE(addr), show.c_str()); suppressAddr = false;
  lastAddrText = show;
}

// ------------------------------------------------------------------ bookmarks bar
void Browser::updateBookmarksBar() {
  if (!bmBar) return;
  bool show = S.on("showBookmarksBar");
  if (show && S.on("bookmarksBarOnlyNewTab")) show = !cur || cur->url.empty() || cur->url == "wisdom://newtab";
  gtk_widget_set_visible(barScroll, show);
  if (!show) return;
  while (GtkWidget* c = gtk_widget_get_first_child(bmBar)) gtk_box_remove(GTK_BOX(bmBar), c);
  auto mk = [&](const Bookmark& b) {
    std::string t = b.title; if (t.size() > 28) t = t.substr(0, 27) + "\xE2\x80\xA6";
    GtkWidget* btn = gtk_button_new_with_label(t.c_str());
    gtk_widget_add_css_class(btn, "flat"); gtk_widget_add_css_class(btn, "wz-bm"); gtk_widget_set_tooltip_text(btn, b.url.c_str());
    std::string u = b.url;
    conn<void>(btn, "clicked", [this, u]() { go(u); });
    return btn;
  };
  for (auto& f : BM.folders) {
    GtkWidget* mb = gtk_menu_button_new(); gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), f.c_str());
    gtk_widget_add_css_class(mb, "flat"); gtk_widget_add_css_class(mb, "wz-bm");
    GtkWidget* pop = gtk_popover_new(); GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    bool any = false;
    for (auto& b : BM.items) if (b.folder == f) { GtkWidget* x = mk(b); gtk_box_append(GTK_BOX(box), x); any = true; }
    if (!any) gtk_box_append(GTK_BOX(box), gtk_label_new("Empty"));
    gtk_popover_set_child(GTK_POPOVER(pop), box); gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_box_append(GTK_BOX(bmBar), mb);
  }
  for (auto& b : BM.items) if (b.folder.empty()) gtk_box_append(GTK_BOX(bmBar), mk(b));
  if (!gtk_widget_get_first_child(bmBar)) { GtkWidget* l = gtk_label_new("Press Ctrl+D to bookmark a page"); gtk_widget_add_css_class(l, "dim-label"); gtk_box_append(GTK_BOX(bmBar), l); }
}

// ------------------------------------------------------------------ find
void Browser::showFind(bool show) {
  if (!findBar) return;
  bool was = gtk_revealer_get_reveal_child(GTK_REVEALER(findRev));
  gtk_revealer_set_reveal_child(GTK_REVEALER(findRev), show);
  if (show) { gtk_widget_grab_focus(findEntry); gtk_editable_select_region(GTK_EDITABLE(findEntry), 0, -1); }
  else if (was) {
    if (cur && cur->wv) { webkit_find_controller_search_finish(webkit_web_view_get_find_controller(cur->wv)); gtk_widget_grab_focus(GTK_WIDGET(cur->wv)); }
  }
}

void Browser::findNext(bool fwd) {
  if (!cur || !cur->wv) return;
  WebKitFindController* fc = webkit_web_view_get_find_controller(cur->wv);
  if (!gtk_revealer_get_reveal_child(GTK_REVEALER(findRev))) { showFind(true); return; }
  if (fwd) webkit_find_controller_search_next(fc); else webkit_find_controller_search_previous(fc);
}

// ------------------------------------------------------------------ switcher (Ctrl+K)
void Browser::updateSwitcher() {
  while (GtkWidget* c = gtk_widget_get_first_child(switcherList)) gtk_list_box_remove(GTK_LIST_BOX(switcherList), c);
  std::string q = gtk_editable_get_text(GTK_EDITABLE(switcherEntry));
  for (auto& ch : q) ch = (char)tolower((unsigned char)ch);
  std::vector<Tab*> order;
  for (auto it = mru.rbegin(); it != mru.rend(); ++it) if (Tab* t = tabById(*it)) order.push_back(t);
  for (Tab* t : tabs) if (std::find(order.begin(), order.end(), t) == order.end()) order.push_back(t);
  int n = 0;
  for (Tab* t : order) {
    std::string title = t->title.empty() ? t->url : t->title, hay = title + " " + t->url;
    for (auto& ch : hay) ch = (char)tolower((unsigned char)ch);
    if (!q.empty() && hay.find(q) == std::string::npos) continue;
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_add_css_class(row, "wz-sug");
    GtkWidget* a = gtk_label_new(title.c_str()); gtk_label_set_xalign(GTK_LABEL(a), 0); gtk_label_set_ellipsize(GTK_LABEL(a), PANGO_ELLIPSIZE_END);
    std::string where = hostOf(t->url); if (where.empty()) where = t->url;
    if (t->priv) where = "Private \xC2\xB7 " + where;
    GtkWidget* b = gtk_label_new(where.c_str());
    gtk_label_set_xalign(GTK_LABEL(b), 0); gtk_widget_add_css_class(b, "dim-label");
    gtk_box_append(GTK_BOX(row), a); gtk_box_append(GTK_BOX(row), b);
    GtkWidget* r = gtk_list_box_row_new(); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(r), row);
    g_object_set_data(G_OBJECT(r), "tab", GINT_TO_POINTER(t->id));
    gtk_list_box_append(GTK_LIST_BOX(switcherList), r);
    if (++n >= 12) break;
  }
  if (GtkListBoxRow* f = gtk_list_box_get_row_at_index(GTK_LIST_BOX(switcherList), 0)) gtk_list_box_select_row(GTK_LIST_BOX(switcherList), f);
}

void Browser::openSwitcher() {
  gtk_editable_set_text(GTK_EDITABLE(switcherEntry), "");
  updateSwitcher();
  gtk_popover_popup(GTK_POPOVER(switcher));
  gtk_widget_grab_focus(switcherEntry);
}

// ------------------------------------------------------------------ address bar & suggestions
void Browser::hideSuggestions() {
  if (sugPop && gtk_widget_get_visible(sugPop)) gtk_popover_popdown(GTK_POPOVER(sugPop));
  sugSel = -1; sugUrls.clear();
}

static void addSugRow(Browser* b, const std::string& title, const std::string& sub, const std::string& target, const char* icon) {
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  GtkWidget* ic = gtk_image_new_from_icon_name(icon); gtk_box_append(GTK_BOX(box), ic);
  GtkWidget* col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_hexpand(col, TRUE);
  GtkWidget* a = gtk_label_new(title.c_str()); gtk_label_set_xalign(GTK_LABEL(a), 0); gtk_label_set_ellipsize(GTK_LABEL(a), PANGO_ELLIPSIZE_END);
  gtk_box_append(GTK_BOX(col), a);
  if (!sub.empty()) { GtkWidget* s = gtk_label_new(sub.c_str()); gtk_label_set_xalign(GTK_LABEL(s), 0); gtk_label_set_ellipsize(GTK_LABEL(s), PANGO_ELLIPSIZE_END); gtk_widget_add_css_class(s, "dim-label"); gtk_box_append(GTK_BOX(col), s); }
  gtk_box_append(GTK_BOX(box), col);
  GtkWidget* r = gtk_list_box_row_new(); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(r), box);
  gtk_list_box_append(GTK_LIST_BOX(b->sugList), r);
  b->sugUrls.push_back(target);
}

static void fetchSuggestions(Browser* b, const std::string& text, unsigned gen) {
  const Engine* eng = nullptr; for (auto& e : engines()) if (e.key == S.str("searchEngine")) eng = &e;
  if (!eng || eng->suggest.empty()) return;
  if (S.str("proxyType") != "none") return;        // typed text must never leave outside the user's proxy
  size_t p = eng->suggest.find("%s"); if (p == std::string::npos) return;
  std::string url = eng->suggest.substr(0, p) + urlEncode(text) + eng->suggest.substr(p + 2);
  static SoupSession* sess = nullptr;
  if (!sess) { sess = soup_session_new(); soup_session_set_user_agent(sess, "Mozilla/5.0"); soup_session_set_timeout(sess, 3); }
  SoupMessage* m = soup_message_new("GET", url.c_str()); if (!m) return;
  struct C { Browser* b; unsigned gen; std::string text; };
  C* c = new C{b, gen, text};
  soup_session_send_and_read_async(sess, m, G_PRIORITY_DEFAULT, nullptr, [](GObject* o, GAsyncResult* r, gpointer d) {
    C* c = (C*)d; GError* e = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(o), r, &e);
    if (e) g_error_free(e);
    if (bytes && c->gen == c->b->sugGen && gtk_widget_get_visible(c->b->sugPop)) {
      gsize n; const char* raw = (const char*)g_bytes_get_data(bytes, &n);
      bool ok; J j = J::parse(std::string(raw, std::min<gsize>(n, 20000)), &ok);
      if (ok && j.isArr() && j.a.size() >= 2 && j.a[1].isArr()) {
        int cnt = 0;
        for (auto& s : j.a[1].a) {
          if (!s.isStr() || s.s.empty() || cnt >= 4) continue;
          std::string t = s.s; bool dup = false;
          for (auto& u : c->b->sugUrls) if (u == "q:" + t) dup = true;
          if (!dup) { addSugRow(c->b, t, "", "q:" + t, "system-search-symbolic"); cnt++; }
        }
      }
    }
    if (bytes) g_bytes_unref(bytes);
    delete c;
  }, c);
  g_object_unref(m);
}

void Browser::suggest(const std::string& text) {
  if (text.empty()) { hideSuggestions(); return; }
  while (GtkWidget* c = gtk_widget_get_first_child(sugList)) gtk_list_box_remove(GTK_LIST_BOX(sugList), c);
  sugUrls.clear(); sugSel = -1;
  bool isSearch; std::string direct = resolveInput(text, false, isSearch);
  std::string engName = S.str("searchEngine"); for (auto& e : engines()) if (e.key == engName) engName = e.name;
  if (!direct.empty()) addSugRow(this, isSearch ? "Search " + engName + " for \xE2\x80\x9C" + text + "\xE2\x80\x9D" : "Go to " + text, isSearch ? "" : direct, "q:" + text, isSearch ? "system-search-symbolic" : "web-browser-symbolic");
  std::vector<std::string> seen;
  auto seenIt = [&](const std::string& u) { if (std::find(seen.begin(), seen.end(), u) != seen.end()) return true; seen.push_back(u); return false; };
  std::string ql = text; for (auto& c : ql) c = (char)tolower((unsigned char)c);
  int n = 0;
  for (Tab* t : tabs) {
    if (n >= 3 || t == cur) continue;
    std::string hay = t->title + " " + t->url; for (auto& c : hay) c = (char)tolower((unsigned char)c);
    if (hay.find(ql) != std::string::npos && !seenIt(t->url)) { addSugRow(this, t->title.empty() ? t->url : t->title, "Switch to this tab \xC2\xB7 " + hostOf(t->url), "tab:" + std::to_string(t->id), "go-jump-symbolic"); n++; }
  }
  n = 0;
  for (auto& b : BM.items) {
    if (n >= 3) break;
    std::string hay = b.title + " " + b.url; for (auto& c : hay) c = (char)tolower((unsigned char)c);
    if (hay.find(ql) != std::string::npos && !seenIt(b.url)) { addSugRow(this, b.title, b.url, b.url, "starred-symbolic"); n++; }
  }
  for (auto* h : Hist.search(text, 12)) {
    if (n >= 8) break;
    if (!seenIt(h->url)) { addSugRow(this, h->title.empty() ? h->url : h->title, h->url, h->url, "document-open-recent-symbolic"); n++; }
  }
  int w = gtk_widget_get_width(addr); gtk_widget_set_size_request(sugList, w > 100 ? w - 12 : 400, -1);
  if (!gtk_widget_get_visible(sugPop)) gtk_popover_popup(GTK_POPOVER(sugPop));
  if (S.on("returnTakesTop") && sugUrls.size() > 1) { sugSel = 1; gtk_list_box_select_row(GTK_LIST_BOX(sugList), gtk_list_box_get_row_at_index(GTK_LIST_BOX(sugList), 1)); }
  if (S.on("searchSuggestions") && text.size() >= 2 && isSearch) {
    unsigned gen = ++sugGen; std::string t = text;
    if (sugTimer) g_source_remove(sugTimer);
    struct D { Browser* b; std::string t; unsigned gen; };
    sugTimer = g_timeout_add(180, [](gpointer p) -> gboolean { D* d = (D*)p; d->b->sugTimer = 0; if (d->gen == d->b->sugGen) fetchSuggestions(d->b, d->t, d->gen); delete d; return G_SOURCE_REMOVE; }, new D{this, t, gen});
  }
}

void Browser::pickSuggestion(size_t i, bool inNewTab) {
  if (i >= sugUrls.size()) return;
  std::string t = sugUrls[i]; hideSuggestions();
  if (t.compare(0, 4, "tab:") == 0) { if (Tab* x = tabById(atoi(t.c_str() + 4))) selectTab(x); return; }
  if (t.compare(0, 2, "q:") == 0) t = t.substr(2);
  if (inNewTab) { bool s; std::string u = resolveInput(t, false, s); if (!u.empty()) newTab(u, true, cur && cur->priv, -1, false, true); }
  else go(t);
}

// ------------------------------------------------------------------ layout
static void detachFrom(GtkWidget* w) {
  GtkWidget* p = gtk_widget_get_parent(w); if (!p) return;
  if (GTK_IS_BOX(p)) gtk_box_remove(GTK_BOX(p), w);
  else if (GTK_IS_REVEALER(p)) gtk_revealer_set_child(GTK_REVEALER(p), nullptr);
  else if (GTK_IS_OVERLAY(p)) { if (gtk_overlay_get_child(GTK_OVERLAY(p)) == w) gtk_overlay_set_child(GTK_OVERLAY(p), nullptr); else gtk_overlay_remove_overlay(GTK_OVERLAY(p), w); }
}

void Browser::rebuildLayout() {
  if (!root) return;
  if (layoutBuilt) {
    g_object_ref(sideFrame); g_object_ref(content);
    detachFrom(sideFrame); detachFrom(content);
    if (layoutRoot) { gtk_box_remove(GTK_BOX(root), layoutRoot); layoutRoot = nullptr; }
    g_object_unref(sideFrame); g_object_unref(content);
  }
  std::string lay = S.str("tabLayout");
  bool top = lay == "top", right = lay == "right";
  bool autoHide = S.on("sidebarAutoHide") && !top;
  bool icons = S.on("iconsOnly") && !top;
  int w = icons ? 56 : std::max(160, std::min(420, (int)S.num("sidebarWidth")));
  sideRev = nullptr;

  // inner orientation of the tab strip
  gtk_orientable_set_orientation(GTK_ORIENTABLE(sidebar), top ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(tabsBox), top ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(tabsScroll), top ? GTK_POLICY_AUTOMATIC : GTK_POLICY_NEVER, top ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC);
  gtk_widget_set_hexpand(tabsScroll, top); gtk_widget_set_vexpand(tabsScroll, !top);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(spaceBar), GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_size_request(sideFrame, top ? -1 : w, top ? 44 : -1);
  gtk_widget_set_halign(spaceBar, top ? GTK_ALIGN_END : GTK_ALIGN_CENTER);
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(pinnedFlow), top ? 30 : (icons ? 1 : 3));
  gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(pinnedFlow), top ? 1 : (icons ? 1 : 3));
  gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(pinnedFlow), !top);
  gtk_widget_set_hexpand(pinnedFlow, FALSE); gtk_widget_set_halign(pinnedFlow, GTK_ALIGN_FILL);
  gtk_widget_set_vexpand(pinnedFlow, FALSE);
  sideCustom = !top && !icons;
  for (GtkWidget* o : {newTabBtn, pinnedFlow, tabsScroll, spaceBar}) if (sideCustom) gtk_widget_set_visible(o, FALSE);
  gtk_widget_set_visible(sideView, sideCustom);
  if (sideCustom) sideSync();
  if (!sideCustom) {
  gtk_widget_set_visible(newTabBtn, TRUE);
  if (top) { gtk_widget_set_hexpand(newTabBtn, FALSE); }
  gtk_widget_set_visible(spaceBar, S.v["spaces"].a.size() > 1 || !icons);
  }
  if (S.on("pageCard")) { gtk_widget_add_css_class(pageOverlay, "wz-card"); gtk_widget_set_overflow(pageOverlay, GTK_OVERFLOW_HIDDEN); }
  else { gtk_widget_remove_css_class(pageOverlay, "wz-card"); gtk_widget_set_overflow(pageOverlay, GTK_OVERFLOW_VISIBLE); }

  GtkWidget* lr;
  if (top) {
    lr = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(lr), sideFrame); gtk_box_append(GTK_BOX(lr), content);
  } else if (autoHide) {
    GtkWidget* ov = gtk_overlay_new(); lr = ov;
    gtk_overlay_set_child(GTK_OVERLAY(ov), content);
    GtkWidget* rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(rev), right ? GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT : GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(rev), 110);
    gtk_revealer_set_child(GTK_REVEALER(rev), sideFrame); gtk_revealer_set_reveal_child(GTK_REVEALER(rev), FALSE);
    gtk_widget_set_halign(rev, right ? GTK_ALIGN_END : GTK_ALIGN_START);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), rev); sideRev = rev;
    GtkWidget* strip = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_size_request(strip, 6, -1);
    gtk_widget_set_halign(strip, right ? GTK_ALIGN_END : GTK_ALIGN_START); gtk_widget_add_css_class(strip, "wz-hover");
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), strip); hoverStrip = strip;
    GtkEventController* m1 = gtk_event_controller_motion_new();
    conn<void, double, double>(m1, "enter", [rev](double, double) { gtk_revealer_set_transition_duration(GTK_REVEALER(rev), 110); gtk_revealer_set_reveal_child(GTK_REVEALER(rev), TRUE); });
    gtk_widget_add_controller(strip, m1);
    GtkEventController* m2 = gtk_event_controller_motion_new();
    conn<void>(m2, "leave", [rev]() { g_timeout_add(350, [](gpointer p) -> gboolean { gtk_revealer_set_transition_duration(GTK_REVEALER(p), 90); gtk_revealer_set_reveal_child(GTK_REVEALER(p), FALSE); return G_SOURCE_REMOVE; }, rev); });
    gtk_widget_add_controller(sideFrame, m2);
  } else {
    lr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    if (right) { gtk_box_append(GTK_BOX(lr), content); gtk_box_append(GTK_BOX(lr), sideFrame); }
    else { gtk_box_append(GTK_BOX(lr), sideFrame); gtk_box_append(GTK_BOX(lr), content); }
  }
  gtk_widget_set_hexpand(lr, TRUE); gtk_widget_set_vexpand(lr, TRUE);
  gtk_box_append(GTK_BOX(root), lr); layoutRoot = lr;
  gtk_widget_set_visible(sideFrame, !sideFolded || autoHide);
  gtk_widget_set_visible(btnSide, !autoHide);
  layoutBuilt = true;
  refreshSidebar(); refreshSpaces();
  gtk_widget_set_visible(statusLbl, FALSE);
  updateBookmarksBar();
}

void Browser::toggleSidebar() {
  if (S.on("sidebarAutoHide")) { if (sideRev) gtk_revealer_set_reveal_child(GTK_REVEALER(sideRev), !gtk_revealer_get_reveal_child(GTK_REVEALER(sideRev))); return; }
  sideFolded = !sideFolded; gtk_widget_set_visible(sideFrame, !sideFolded);
}

void Browser::cycleLayout() {
  std::string l = S.str("tabLayout");
  S.set("tabLayout", l == "left" ? "right" : l == "right" ? "top" : "left");
}

// ------------------------------------------------------------------ window
void Browser::buildWindow() {
  win = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(win), "Wisdom");
  gtk_window_set_default_size(GTK_WINDOW(win), (int)(S.num("winW") > 400 ? S.num("winW") : 1240), (int)(S.num("winH") > 300 ? S.num("winH") : 800));
  if (S.on("winMax")) gtk_window_maximize(GTK_WINDOW(win));
  gtk_window_set_icon_name(GTK_WINDOW(win), "app.wisdom.Browser");
  { GtkEventController* lk = gtk_event_controller_key_new(); gtk_event_controller_set_propagation_phase(lk, GTK_PHASE_CAPTURE);
    conn<gboolean, guint, guint, GdkModifierType>(lk, "key-pressed", [this](guint, guint, GdkModifierType) -> gboolean { lastKey = g_get_monotonic_time(); return FALSE; });
    gtk_widget_add_controller(win, lk); }

  // header bar
  header = gtk_header_bar_new();
  btnSide = gtk_button_new_from_icon_name("sidebar-show-symbolic"); gtk_widget_set_tooltip_text(btnSide, "Show or hide the tabs");
  btnBack = gtk_button_new_from_icon_name("go-previous-symbolic"); gtk_widget_set_tooltip_text(btnBack, "Back");
  btnFwd = gtk_button_new_from_icon_name("go-next-symbolic"); gtk_widget_set_tooltip_text(btnFwd, "Forward");
  btnReload = gtk_button_new_from_icon_name("view-refresh-symbolic");
  for (GtkWidget* b : {btnSide, btnBack, btnFwd, btnReload}) { gtk_widget_add_css_class(b, "flat"); gtk_header_bar_pack_start(GTK_HEADER_BAR(header), b); }
  conn<void>(btnSide, "clicked", [this]() { toggleSidebar(); });
  conn<void>(btnBack, "clicked", [this]() { if (cur && cur->wv) webkit_web_view_go_back(cur->wv); });
  conn<void>(btnFwd, "clicked", [this]() { if (cur && cur->wv) webkit_web_view_go_forward(cur->wv); });
  conn<void>(btnReload, "clicked", [this]() { if (!cur) return; if (cur->loading && cur->wv) webkit_web_view_stop_loading(cur->wv); else { ensureView(cur); if (cur->wv) webkit_web_view_reload(cur->wv); } });

  addr = gtk_entry_new(); gtk_widget_set_hexpand(addr, TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(addr), "Search or enter address");
  gtk_widget_set_size_request(addr, 480, -1);
  gtk_entry_set_input_purpose(GTK_ENTRY(addr), GTK_INPUT_PURPOSE_URL);
  gtk_entry_set_input_hints(GTK_ENTRY(addr), GTK_INPUT_HINT_NO_SPELLCHECK);
  gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), addr);

  btnMenu = gtk_menu_button_new(); gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btnMenu), "open-menu-symbolic"); gtk_widget_add_css_class(btnMenu, "flat");
  btnDl = gtk_button_new_from_icon_name("folder-download-symbolic"); gtk_widget_add_css_class(btnDl, "flat");
  btnShield = gtk_button_new_from_icon_name("security-high-symbolic"); gtk_widget_add_css_class(btnShield, "flat");
  btnStar = gtk_button_new_from_icon_name("non-starred-symbolic"); gtk_widget_add_css_class(btnStar, "flat");
  gtk_header_bar_pack_end(GTK_HEADER_BAR(header), btnMenu); gtk_header_bar_pack_end(GTK_HEADER_BAR(header), btnDl);
  gtk_header_bar_pack_end(GTK_HEADER_BAR(header), btnShield); gtk_header_bar_pack_end(GTK_HEADER_BAR(header), btnStar);
  conn<void>(btnStar, "clicked", [this]() { toggleBookmark(); });
  conn<void>(btnShield, "clicked", [this]() { toggleShield(); });
  conn<void>(btnDl, "clicked", [this]() { newTab("wisdom://downloads", true, false, -1, false, true); });
  gtk_window_set_titlebar(GTK_WINDOW(win), header);
  buildMenu();

  // suggestions popover
  sugPop = gtk_popover_new(); gtk_widget_set_parent(sugPop, addr);
  gtk_popover_set_has_arrow(GTK_POPOVER(sugPop), FALSE); gtk_popover_set_autohide(GTK_POPOVER(sugPop), FALSE);
  gtk_widget_set_halign(sugPop, GTK_ALIGN_START); gtk_popover_set_position(GTK_POPOVER(sugPop), GTK_POS_BOTTOM);
  sugList = gtk_list_box_new(); gtk_widget_add_css_class(sugList, "wz-sug"); gtk_list_box_set_selection_mode(GTK_LIST_BOX(sugList), GTK_SELECTION_SINGLE);
  gtk_popover_set_child(GTK_POPOVER(sugPop), sugList);
  conn<void, GtkListBoxRow*>(sugList, "row-activated", [this](GtkListBoxRow* r) { pickSuggestion((size_t)gtk_list_box_row_get_index(r), false); });

  conn<void>(addr, "changed", [this]() {
    if (suppressAddr) return;
    std::string t = gtk_editable_get_text(GTK_EDITABLE(addr));
    bool forward = t.size() > lastAddrText.size();
    lastAddrText = t;
    if (S.on("inlinePredictions") && forward && !t.empty() && t.find(' ') == std::string::npos && t.find("://") == std::string::npos) {
      std::string comp = Hist.complete(t);
      if (!comp.empty() && comp.size() > t.size()) {
        std::string full = t + comp.substr(t.size());
        suppressAddr = true; gtk_editable_set_text(GTK_EDITABLE(addr), full.c_str()); gtk_editable_select_region(GTK_EDITABLE(addr), (int)t.size(), -1); suppressAddr = false;
      }
    }
    suggest(t);
  });
  GtkEventController* kc = gtk_event_controller_key_new();
  gtk_event_controller_set_propagation_phase(kc, GTK_PHASE_CAPTURE);
  conn<gboolean, guint, guint, GdkModifierType>(kc, "key-pressed", [this](guint key, guint, GdkModifierType st) -> gboolean {
    bool vis = gtk_widget_get_visible(sugPop); int n = (int)sugUrls.size();
    if ((key == GDK_KEY_Down || key == GDK_KEY_Up) && vis && n > 0) {
      sugSel = key == GDK_KEY_Down ? std::min(n - 1, sugSel + 1) : std::max(-1, sugSel - 1);
      if (sugSel < 0) gtk_list_box_unselect_all(GTK_LIST_BOX(sugList)); else gtk_list_box_select_row(GTK_LIST_BOX(sugList), gtk_list_box_get_row_at_index(GTK_LIST_BOX(sugList), sugSel));
      return TRUE;
    }
    if (key == GDK_KEY_Escape) {
      hideSuggestions(); updateAddrText();
      if (cur && cur->wv) gtk_widget_grab_focus(GTK_WIDGET(cur->wv));
      return TRUE;
    }
    if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) {
      std::string t = gtk_editable_get_text(GTK_EDITABLE(addr));
      bool shift = st & GDK_SHIFT_MASK, alt = st & GDK_ALT_MASK;
      if (sugSel >= 0 && vis) { pickSuggestion((size_t)sugSel, alt); return TRUE; }
      hideSuggestions();
      if (alt) { bool s; std::string u = resolveInput(t, shift, s); if (!u.empty()) newTab(u, true, cur && cur->priv, -1, false, true); }
      else go(t, shift);
      return TRUE;
    }
    return FALSE;
  });
  gtk_widget_add_controller(addr, kc);
  GtkEventController* fc = gtk_event_controller_focus_new();
  conn<void>(fc, "enter", [this]() { addrEditing = true; g_idle_add([](gpointer) -> gboolean { if (B && B->addrEditing) gtk_editable_select_region(GTK_EDITABLE(B->addr), 0, -1); return G_SOURCE_REMOVE; }, nullptr); });
  conn<void>(fc, "leave", [this]() { addrEditing = false; hideSuggestions(); updateAddrText(); });
  gtk_widget_add_controller(addr, fc);

  // persistent sidebar widgets
  pinnedFlow = gtk_flow_box_new(); gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(pinnedFlow), GTK_SELECTION_NONE);
  gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(pinnedFlow), FALSE); gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(pinnedFlow), 0); gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(pinnedFlow), 0);
  gtk_widget_set_margin_start(pinnedFlow, 4); gtk_widget_set_margin_end(pinnedFlow, 4); gtk_widget_set_margin_top(pinnedFlow, 6);
  tabsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  tabsScroll = gtk_scrolled_window_new(); tabsOv = gtk_overlay_new(); gtk_overlay_set_child(GTK_OVERLAY(tabsOv), tabsBox);
  pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_add_css_class(pill, "wz-pill"); gtk_widget_set_can_target(pill, FALSE); gtk_widget_set_visible(pill, FALSE);
  gtk_widget_set_halign(pill, GTK_ALIGN_START); gtk_widget_set_valign(pill, GTK_ALIGN_START);
  gtk_overlay_add_overlay(GTK_OVERLAY(tabsOv), pill);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(tabsScroll), tabsOv);
  newTabBtn = gtk_button_new(); { GtkWidget* b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_box_append(GTK_BOX(b), gtk_image_new_from_icon_name("list-add-symbolic")); GtkWidget* l = gtk_label_new("New Tab"); gtk_box_append(GTK_BOX(b), l); gtk_button_set_child(GTK_BUTTON(newTabBtn), b); }
  gtk_widget_add_css_class(newTabBtn, "flat"); gtk_widget_set_margin_start(newTabBtn, 6); gtk_widget_set_margin_end(newTabBtn, 6); gtk_widget_set_margin_top(newTabBtn, 6);
  conn<void>(newTabBtn, "clicked", [this]() { newTab("wisdom://newtab", true, false, -1, false, S.str("newTabPosition") == "after"); });
  spaceBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_set_margin_bottom(spaceBar, 4); gtk_widget_set_margin_top(spaceBar, 4);
  sideFrame = g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0)); gtk_widget_add_css_class(sideFrame, "wz-sidebar");
  installSpaceSwipe(sideFrame);
  sidebar = sideFrame;      // the frame is the strip: its orientation is switched by the layout
  gtk_box_append(GTK_BOX(sidebar), newTabBtn); gtk_box_append(GTK_BOX(sidebar), pinnedFlow); gtk_box_append(GTK_BOX(sidebar), tabsScroll); gtk_box_append(GTK_BOX(sidebar), spaceBar);
  sideView = sideInit(); gtk_box_append(GTK_BOX(sidebar), sideView);
  // drop onto the empty list: unpin and move to the end; onto the pinned area: pin
  GtkDropTarget* dtList = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
  conn<gboolean, const GValue*, double, double>(dtList, "drop", [this](const GValue* v, double, double) -> gboolean { Tab* s = tabById(g_value_get_int(v)); if (s) { s->pinned = false; moveTabBefore(s, nullptr); } return TRUE; });
  gtk_widget_add_controller(tabsScroll, GTK_EVENT_CONTROLLER(dtList));
  GtkDropTarget* dtPin = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
  conn<gboolean, const GValue*, double, double>(dtPin, "drop", [this](const GValue* v, double, double) -> gboolean { Tab* s = tabById(g_value_get_int(v)); if (s) setPinned(s, true); return TRUE; });
  gtk_widget_add_controller(pinnedFlow, GTK_EVENT_CONTROLLER(dtPin));

  // content: bars, bookmarks bar, page, find bar
  content = g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0)); gtk_widget_set_hexpand(content, TRUE); gtk_widget_set_vexpand(content, TRUE);
  barBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  bmBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_add_css_class(bmBar, "wz-bmbar");
  barScroll = gtk_scrolled_window_new(); gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(barScroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(barScroll), bmBar); gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(barScroll), TRUE);
  stack = gtk_stack_new(); gtk_widget_set_hexpand(stack, TRUE); gtk_widget_set_vexpand(stack, TRUE);
  gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_NONE);
  pageOverlay = gtk_overlay_new(); gtk_overlay_set_child(GTK_OVERLAY(pageOverlay), stack);
  gtk_widget_set_hexpand(pageOverlay, TRUE); gtk_widget_set_vexpand(pageOverlay, TRUE);
  statusLbl = gtk_label_new(""); gtk_widget_add_css_class(statusLbl, "osd"); gtk_widget_add_css_class(statusLbl, "wz-status");
  gtk_widget_set_halign(statusLbl, GTK_ALIGN_START); gtk_widget_set_valign(statusLbl, GTK_ALIGN_END); gtk_label_set_ellipsize(GTK_LABEL(statusLbl), PANGO_ELLIPSIZE_MIDDLE);
  gtk_widget_set_can_target(statusLbl, FALSE);
  gtk_overlay_add_overlay(GTK_OVERLAY(pageOverlay), statusLbl);
  findBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6); gtk_widget_add_css_class(findBar, "wz-find");
  findEntry = gtk_search_entry_new(); gtk_widget_set_hexpand(findEntry, TRUE); gtk_editable_set_width_chars(GTK_EDITABLE(findEntry), 28);
  GtkWidget* fPrev = gtk_button_new_from_icon_name("go-up-symbolic"); GtkWidget* fNext = gtk_button_new_from_icon_name("go-down-symbolic");
  findCount = gtk_label_new(""); gtk_widget_add_css_class(findCount, "dim-label");
  GtkWidget* fClose = gtk_button_new_from_icon_name("window-close-symbolic");
  for (GtkWidget* b : {fPrev, fNext, fClose}) gtk_widget_add_css_class(b, "flat");
  gtk_box_append(GTK_BOX(findBar), findEntry); gtk_box_append(GTK_BOX(findBar), fPrev); gtk_box_append(GTK_BOX(findBar), fNext); gtk_box_append(GTK_BOX(findBar), findCount); gtk_box_append(GTK_BOX(findBar), fClose);
  findRev = Motion::makeRevealer(findBar, false); gtk_revealer_set_reveal_child(GTK_REVEALER(findRev), FALSE);
  conn<void>(findEntry, "search-changed", [this]() {
    if (!cur || !cur->wv) return;
    const char* t = gtk_editable_get_text(GTK_EDITABLE(findEntry));
    WebKitFindController* fc = webkit_web_view_get_find_controller(cur->wv);
    if (!t || !*t) { webkit_find_controller_search_finish(fc); gtk_label_set_text(GTK_LABEL(findCount), ""); return; }
    webkit_find_controller_search(fc, t, (guint)(WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND), 2000);
  });
  conn<void>(findEntry, "activate", [this]() { findNext(true); });
  conn<void>(findEntry, "stop-search", [this]() { showFind(false); });
  conn<void>(fPrev, "clicked", [this]() { findNext(false); });
  conn<void>(fNext, "clicked", [this]() { findNext(true); });
  conn<void>(fClose, "clicked", [this]() { showFind(false); });
  gtk_box_append(GTK_BOX(content), barBox); gtk_box_append(GTK_BOX(content), barScroll); gtk_box_append(GTK_BOX(content), pageOverlay); gtk_box_append(GTK_BOX(content), findRev);

  // switcher popover
  switcher = gtk_popover_new(); gtk_widget_set_parent(switcher, content);
  gtk_popover_set_has_arrow(GTK_POPOVER(switcher), FALSE); gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER); gtk_widget_set_valign(switcher, GTK_ALIGN_START);
  GtkWidget* sb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_widget_add_css_class(sb, "wz-switch"); gtk_widget_set_size_request(sb, 520, -1);
  switcherEntry = gtk_search_entry_new(); gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(switcherEntry), "Go to a tab");
  switcherList = gtk_list_box_new(); gtk_list_box_set_selection_mode(GTK_LIST_BOX(switcherList), GTK_SELECTION_SINGLE);
  gtk_box_append(GTK_BOX(sb), switcherEntry); gtk_box_append(GTK_BOX(sb), switcherList); gtk_popover_set_child(GTK_POPOVER(switcher), sb);
  conn<void>(switcherEntry, "search-changed", [this]() { updateSwitcher(); });
  auto chooseRow = [this](GtkListBoxRow* r) {
    if (!r) return;
    int id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "tab"));
    gtk_popover_popdown(GTK_POPOVER(switcher));
    if (Tab* t = tabById(id)) selectTab(t);
  };
  conn<void, GtkListBoxRow*>(switcherList, "row-activated", [chooseRow](GtkListBoxRow* r) { chooseRow(r); });
  conn<void>(switcherEntry, "activate", [this, chooseRow]() { chooseRow(gtk_list_box_get_selected_row(GTK_LIST_BOX(switcherList))); });
  GtkEventController* sk = gtk_event_controller_key_new(); gtk_event_controller_set_propagation_phase(sk, GTK_PHASE_CAPTURE);
  conn<gboolean, guint, guint, GdkModifierType>(sk, "key-pressed", [this](guint key, guint, GdkModifierType) -> gboolean {
    if (key != GDK_KEY_Down && key != GDK_KEY_Up) return FALSE;
    GtkListBoxRow* r = gtk_list_box_get_selected_row(GTK_LIST_BOX(switcherList)); int i = r ? gtk_list_box_row_get_index(r) : -1;
    GtkListBoxRow* n = gtk_list_box_get_row_at_index(GTK_LIST_BOX(switcherList), key == GDK_KEY_Down ? i + 1 : std::max(0, i - 1));
    if (n) gtk_list_box_select_row(GTK_LIST_BOX(switcherList), n);
    return TRUE;
  });
  gtk_widget_add_controller(switcherEntry, sk);

  // root + mouse buttons + close
  root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_window_set_child(GTK_WINDOW(win), root);
  GtkGesture* mg = gtk_gesture_click_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(mg), 0);
  gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(mg), GTK_PHASE_CAPTURE);
  conn<void, int, double, double>(mg, "pressed", [this, mg](int, double, double) {
    guint b = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(mg));
    if (b == 8 && cur && cur->wv) webkit_web_view_go_back(cur->wv); else if (b == 9 && cur && cur->wv) webkit_web_view_go_forward(cur->wv);
  });
  gtk_widget_add_controller(win, GTK_EVENT_CONTROLLER(mg));
  conn<gboolean>(win, "close-request", [this]() -> gboolean {
    if (shuttingDown) return FALSE;
    if (S.on("confirmQuit")) { confirmQuit(); return TRUE; }
    quit(); return TRUE;
  });
  rebuildLayout();
  refreshSidebar(); refreshSpaces();
  gtk_widget_set_visible(statusLbl, FALSE);
  updateToolbar();
}

void Browser::confirmQuit() {
  GtkAlertDialog* d = gtk_alert_dialog_new("Quit Wisdom?");
  const char* btns[] = {"Cancel", "Quit", nullptr}; gtk_alert_dialog_set_buttons(d, btns); gtk_alert_dialog_set_cancel_button(d, 0); gtk_alert_dialog_set_default_button(d, 1);
  gtk_alert_dialog_choose(d, GTK_WINDOW(win), nullptr, [](GObject* o, GAsyncResult* r, gpointer) {
    GError* e = nullptr; int i = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(o), r, &e); if (e) g_error_free(e);
    if (i == 1) B->quit();
  }, nullptr);
  g_object_unref(d);
}

// ------------------------------------------------------------------ files, data, quit
void Browser::pickFile(const std::string& title, bool save, const std::string& name, std::function<void(const std::string&)> cb) {
  GtkFileDialog* d = gtk_file_dialog_new(); gtk_file_dialog_set_title(d, title.c_str());
  struct C { std::function<void(const std::string&)> cb; bool save; };
  C* c = new C{cb, save};
  auto fin = [](GObject* o, GAsyncResult* r, gpointer p) {
    C* c = (C*)p; GError* e = nullptr;
    GFile* f = c->save ? gtk_file_dialog_save_finish(GTK_FILE_DIALOG(o), r, &e) : gtk_file_dialog_open_finish(GTK_FILE_DIALOG(o), r, &e);
    if (e) g_error_free(e);
    std::string path; if (f) { char* s = g_file_get_path(f); if (s) path = s; g_free(s); g_object_unref(f); }
    c->cb(path); delete c;
  };
  if (save) { gtk_file_dialog_set_initial_name(d, name.c_str()); gtk_file_dialog_save(d, GTK_WINDOW(win), nullptr, fin, c); }
  else gtk_file_dialog_open(d, GTK_WINDOW(win), nullptr, fin, c);
  g_object_unref(d);
}

void Browser::clearData(const std::string& what, std::function<void()> done) {
  if (what == "history" || what == "all") { Hist.clear(); closed.clear(); }
  int types = 0;
  if (what == "cookies") types = WEBKIT_WEBSITE_DATA_COOKIES | WEBKIT_WEBSITE_DATA_LOCAL_STORAGE | WEBKIT_WEBSITE_DATA_SESSION_STORAGE | WEBKIT_WEBSITE_DATA_INDEXEDDB_DATABASES | WEBKIT_WEBSITE_DATA_SERVICE_WORKER_REGISTRATIONS | WEBKIT_WEBSITE_DATA_DOM_CACHE;
  else if (what == "cache") types = WEBKIT_WEBSITE_DATA_MEMORY_CACHE | WEBKIT_WEBSITE_DATA_DISK_CACHE | WEBKIT_WEBSITE_DATA_OFFLINE_APPLICATION_CACHE;
  else if (what == "all") types = WEBKIT_WEBSITE_DATA_ALL;
  if (!types) { if (done) done(); return; }
  struct C { std::function<void()> done; };
  webkit_website_data_manager_clear(webkit_network_session_get_website_data_manager(netNormal), (WebKitWebsiteDataTypes)types, 0, nullptr, [](GObject* o, GAsyncResult* r, gpointer p) {
    GError* e = nullptr; webkit_website_data_manager_clear_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, &e); if (e) g_error_free(e);
    C* c = (C*)p; if (c->done) c->done(); delete c;
  }, new C{done});
}

void Browser::quit() {
  if (shuttingDown) return;
  shuttingDown = true;
  int w = gtk_widget_get_width(win), h = gtk_widget_get_height(win);
  bool max = gtk_window_is_maximized(GTK_WINDOW(win));
  if (!max && w > 400 && h > 300) { S.v["winW"] = w; S.v["winH"] = h; }
  S.v["winMax"] = max;
  if (!S.on("clearOnExit") && !S.on("clearCookiesOnExit")) { saveSession(); flushSaves(); S.save(); flushSaves(); g_application_quit(G_APPLICATION(app)); return; }
  saveSession(); flushSaves();
  // clear-on-exit: wait (briefly) for WebKit to finish before the process ends
  gtk_widget_set_visible(win, FALSE);
  GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
  int pending = 0;
  auto fin = [loop, &pending]() { if (--pending <= 0) g_main_loop_quit(loop); };
  if (S.on("clearCookiesOnExit")) { pending++; clearData("cookies", fin); }
  if (S.on("clearOnExit")) { pending++; clearData("cache", fin); Hist.clear(); closed.clear(); saveSession(); flushSaves(); }
  if (pending > 0) {
    g_timeout_add_seconds(4, [](gpointer l) -> gboolean { g_main_loop_quit((GMainLoop*)l); return G_SOURCE_REMOVE; }, loop);
    g_main_loop_run(loop);
  }
  g_main_loop_unref(loop);
  S.save(); flushSaves();
  g_application_quit(G_APPLICATION(app));
}

}  // namespace W
