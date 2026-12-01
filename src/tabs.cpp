// Wisdom browser core, part 2: tabs, sidebar, spaces, split view, sleeping, session.
#include "app.h"
#include "motion.h"
#include <glib/gstdio.h>
#include <algorithm>

namespace W {

static std::map<std::string, GdkTexture*>& favCache() { static std::map<std::string, GdkTexture*> m; return m; }

GdkTexture* sideFavFor(const std::string& host);
static GdkTexture* favFor(const std::string& host) {
  if (host.empty()) return nullptr;
  auto& c = favCache(); auto it = c.find(host);
  if (it != c.end()) return it->second;
  std::string path = cacheDir() + "/favicons/" + host + ".png";
  GdkTexture* t = nullptr;
  if (g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) { GError* e = nullptr; t = gdk_texture_new_from_filename(path.c_str(), &e); if (e) g_error_free(e); }
  c[host] = t; return t;
}
GdkTexture* sideFavFor(const std::string& host) { return favFor(host); }

void cacheFavicon(const std::string& host, GdkTexture* tex) {
  if (host.empty() || !tex) return;
  for (char ch : host) if (!(isalnum((unsigned char)ch) || ch == '.' || ch == '-')) return;   // never build a path from odd hosts
  std::string dir = cacheDir() + "/favicons"; g_mkdir_with_parents(dir.c_str(), 0700);
  std::string path = dir + "/" + host + ".png";
  if (!g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) gdk_texture_save_to_png(tex, path.c_str());
  favCache()[host] = (GdkTexture*)g_object_ref(tex);
}

Tab* Browser::tabById(int id) { for (Tab* t : tabs) if (t->id == id) return t; return nullptr; }

std::vector<Tab*> Browser::inSpace() {
  std::vector<Tab*> pins, rest;
  for (Tab* t : tabs) {
    if (t->pinned && (S.on("pinsEverySpace") || t->space == space)) pins.push_back(t);
    else if (!t->pinned && t->space == space) rest.push_back(t);
  }
  pins.insert(pins.end(), rest.begin(), rest.end());
  return pins;
}

Tab* Browser::neighbor(Tab* t, int dir) {
  auto v = inSpace(); if (v.empty()) return nullptr;
  auto it = std::find(v.begin(), v.end(), t);
  size_t i = it == v.end() ? 0 : (size_t)(it - v.begin());
  return v[(i + v.size() + dir) % v.size()];
}

Tab* Browser::splitOwnerOf(Tab* t) {
  if (!t || !t->splitWith) return nullptr;
  if (t->splitOwner) return t;
  Tab* o = tabById(t->splitWith); return o && o->splitOwner ? o : nullptr;
}

// ------------------------------------------------------------------ rows
void Browser::makeRow(Tab* t) {
  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_add_css_class(row, "tabrow");
  t->icon = gtk_image_new_from_icon_name("text-html-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(t->icon), t->pinned ? 18 : 16);
  gtk_widget_set_hexpand(t->icon, t->pinned); gtk_widget_set_halign(t->icon, t->pinned ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
  t->label = gtk_label_new("");
  gtk_label_set_ellipsize(GTK_LABEL(t->label), PANGO_ELLIPSIZE_END);
  gtk_label_set_xalign(GTK_LABEL(t->label), 0);
  gtk_widget_set_hexpand(t->label, TRUE);
  t->audio = gtk_button_new_from_icon_name("audio-volume-high-symbolic");
  gtk_widget_add_css_class(t->audio, "flat"); gtk_widget_add_css_class(t->audio, "tabclose");
  gtk_widget_set_visible(t->audio, FALSE);
  t->closeBtn = gtk_button_new_from_icon_name("window-close-symbolic");
  gtk_widget_add_css_class(t->closeBtn, "flat"); gtk_widget_add_css_class(t->closeBtn, "tabclose");
  gtk_box_append(GTK_BOX(row), t->icon); gtk_box_append(GTK_BOX(row), t->label);
  gtk_box_append(GTK_BOX(row), t->audio); gtk_box_append(GTK_BOX(row), t->closeBtn);
  t->row = row;
  t->rev = g_object_ref_sink(Motion::makeRevealer(row, false));
  int id = t->id;

  GtkGesture* g = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
  conn<void, int, double, double>(g, "pressed", [this, id, g](int, double, double) {
    Tab* tb = tabById(id); if (!tb) return;
    guint b = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (b == 1) selectTab(tb);
    else if (b == 2 && S.on("middleClickClose")) closeTab(tb);
    else if (b == 3) rowMenu(tb, tb->row);
  });
  gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(g));
  conn<void>(t->closeBtn, "clicked", [this, id]() { if (Tab* tb = tabById(id)) closeTab(tb); });
  conn<void>(t->audio, "clicked", [this, id]() {
    Tab* tb = tabById(id); if (!tb || !tb->wv) return;
    tb->muted = !tb->muted; webkit_web_view_set_is_muted(tb->wv, tb->muted); updateRow(tb);
  });

  GtkDragSource* ds = gtk_drag_source_new();
  gtk_drag_source_set_actions(ds, GDK_ACTION_MOVE);
  conn<GdkContentProvider*, double, double>(ds, "prepare", [id](double, double) { return gdk_content_provider_new_typed(G_TYPE_INT, id); });
  gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(ds));
  GtkDropTarget* dt = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
  conn<gboolean, const GValue*, double, double>(dt, "drop", [this, id](const GValue* v, double, double) -> gboolean {
    Tab* src = tabById(g_value_get_int(v)); Tab* dst = tabById(id);
    if (src && dst && src != dst) moveTabBefore(src, dst);
    return TRUE;
  });
  gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(dt));
  updateRow(t);
}

void Browser::updateRow(Tab* t) {
  if (sideCustom) sideInvalidate();
  if (!t->row) return;
  std::string title = t->title.empty() ? (t->url.empty() || t->url == "wisdom://newtab" ? "New Tab" : t->url) : t->title;
  gtk_label_set_text(GTK_LABEL(t->label), title.c_str());
  gtk_widget_set_tooltip_text(t->row, (title + (t->url.empty() ? "" : "\n" + t->url)).c_str());
  auto cls = [&](const char* c, bool on) { if (on) gtk_widget_add_css_class(t->row, c); else gtk_widget_remove_css_class(t->row, c); };
  cls("active", t == cur); cls("asleep", t->asleep && S.on("dimSleeping")); cls("loading", t->loading); cls("pinned", t->pinned);
  bool compact = t->pinned || S.on("iconsOnly");
  gtk_widget_set_visible(t->label, !compact);
  gtk_widget_set_visible(t->closeBtn, !t->pinned && !S.on("iconsOnly"));
  gtk_widget_set_visible(t->audio, !compact && t->wv && (t->audible || t->muted));
  gtk_button_set_icon_name(GTK_BUTTON(t->audio), t->muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
  GdkTexture* f = favFor(t->favHost);
  if (f) gtk_image_set_from_paintable(GTK_IMAGE(t->icon), GDK_PAINTABLE(f));
  else gtk_image_set_from_icon_name(GTK_IMAGE(t->icon), t->priv ? "view-private-symbolic" : "text-html-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(t->icon), 16);
  if (S.on("highContrastTabs")) gtk_widget_add_css_class(win, "hc"); else gtk_widget_remove_css_class(win, "hc");
}

// The selected tab's highlight is one pill that glides to wherever the tab is, on a critically damped
// spring, rather than one row going dark while another goes light. It only runs while something moves.
namespace {
struct Pill { double a = 0, s = 0, va = 0, vs = 0; bool shown = false; guint tick = 0; gint64 until = 0, last = 0; };
Pill g_pill;
}

void Browser::pillKick() {
  if (!pill || !tabsOv) return;
  g_pill.until = g_get_monotonic_time() + 450000;
  if (g_pill.tick) return;
  g_pill.last = 0;
  g_pill.tick = gtk_widget_add_tick_callback(tabsOv, [](GtkWidget*, GdkFrameClock*, gpointer) -> gboolean {
    Browser* b = B; Pill& p = g_pill;
    gint64 now = g_get_monotonic_time(); double dt = p.last ? std::min(0.032, (now - p.last) / 1e6) : 0.016; p.last = now;
    bool horiz = gtk_orientable_get_orientation(GTK_ORIENTABLE(b->tabsBox)) == GTK_ORIENTATION_HORIZONTAL;
    Tab* t = b->cur; graphene_rect_t r;
    bool ok = t && !t->pinned && t->row && gtk_widget_get_parent(t->rev) == b->tabsBox && gtk_widget_get_mapped(t->row) &&
              gtk_widget_compute_bounds(t->row, b->tabsBox, &r) && r.size.height > 4;
    if (!ok) { gtk_widget_set_visible(b->pill, FALSE); p.shown = false; p.tick = 0; return G_SOURCE_REMOVE; }
    double ta = horiz ? r.origin.x : r.origin.y, ts = horiz ? r.size.width : r.size.height;
    double cross0 = horiz ? r.origin.y : r.origin.x, cross = horiz ? r.size.height : r.size.width;
    if (!p.shown || !Motion::full()) { p.a = ta; p.s = ts; p.va = p.vs = 0; p.shown = true; }
    else {
      const double k = 520, c = 2 * std::sqrt(k);
      for (int i = 0; i < 2; i++) {   // two half steps: steadier on a slow frame
        double h = dt / 2;
        p.va += (k * (ta - p.a) - c * p.va) * h; p.a += p.va * h;
        p.vs += (k * (ts - p.s) - c * p.vs) * h; p.s += p.vs * h;
      }
    }
    gtk_widget_set_visible(b->pill, TRUE);
    if (horiz) { gtk_widget_set_margin_start(b->pill, (int)std::lround(p.a)); gtk_widget_set_size_request(b->pill, std::max(1, (int)std::lround(p.s)), (int)cross); gtk_widget_set_margin_top(b->pill, (int)cross0); gtk_widget_set_margin_bottom(b->pill, 0); }
    else { gtk_widget_set_margin_top(b->pill, (int)std::lround(p.a)); gtk_widget_set_size_request(b->pill, (int)cross, std::max(1, (int)std::lround(p.s))); gtk_widget_set_margin_start(b->pill, (int)cross0); gtk_widget_set_margin_end(b->pill, 0); }
    bool settled = std::fabs(ta - p.a) < 0.4 && std::fabs(ts - p.s) < 0.4 && std::fabs(p.va) < 4 && std::fabs(p.vs) < 4;
    if (settled && now > p.until) { p.tick = 0; return G_SOURCE_REMOVE; }
    return G_SOURCE_CONTINUE;
  }, nullptr, nullptr);
}

void Browser::refreshSidebar() {
  if (!tabsBox || !pinnedFlow) return;
  auto vis = inSpace();
  auto wantFlow = [&](Tab* t) { return std::find(vis.begin(), vis.end(), t) != vis.end() && t->pinned; };
  auto wantBox = [&](Tab* t) { return std::find(vis.begin(), vis.end(), t) != vis.end() && !t->pinned; };
  // take out rows that are in the wrong place
  for (Tab* t : tabs) {
    if (!t->rev || !gtk_widget_get_parent(t->rev)) continue;
    if (t->inFlow ? !wantFlow(t) : !wantBox(t)) {
      if (t->inFlow) gtk_flow_box_remove(GTK_FLOW_BOX(pinnedFlow), t->rev); else gtk_box_remove(GTK_BOX(tabsBox), t->rev);
      t->inFlow = false;
    }
  }
  // pinned: icons in a flow box (rebuilt only when the order differs)
  std::vector<Tab*> pins; for (Tab* t : vis) if (t->pinned) pins.push_back(t);
  bool same = true; { size_t i = 0; for (GtkWidget* c = gtk_widget_get_first_child(pinnedFlow); c; c = gtk_widget_get_next_sibling(c)) {
      GtkWidget* in = gtk_flow_box_child_get_child(GTK_FLOW_BOX_CHILD(c)); if (i >= pins.size() || pins[i]->rev != in) { same = false; break; } i++; }
    if (i != pins.size()) same = false; }
  if (!same) {
    for (Tab* t : tabs) if (t->inFlow && t->rev && gtk_widget_get_parent(t->rev)) { gtk_flow_box_remove(GTK_FLOW_BOX(pinnedFlow), t->rev); t->inFlow = false; }
    for (Tab* t : pins) { gtk_flow_box_append(GTK_FLOW_BOX(pinnedFlow), t->rev); t->inFlow = true; }
  }
  // normal tabs: add what is missing, reorder only when the order differs (keeps rows that are animating out in place)
  GtkWidget* prev = nullptr;
  for (Tab* t : vis) {
    if (t->pinned) continue;
    if (!gtk_widget_get_parent(t->rev)) { gtk_box_append(GTK_BOX(tabsBox), t->rev); t->inFlow = false; }
    prev = t->rev;
  }
  std::vector<GtkWidget*> actual; for (GtkWidget* c = gtk_widget_get_first_child(tabsBox); c; c = gtk_widget_get_next_sibling(c)) for (Tab* t : vis) if (!t->pinned && t->rev == c) actual.push_back(c);
  std::vector<GtkWidget*> wanted; for (Tab* t : vis) if (!t->pinned) wanted.push_back(t->rev);
  if (actual != wanted) { GtkWidget* p = nullptr; for (GtkWidget* w : wanted) { gtk_box_reorder_child_after(GTK_BOX(tabsBox), w, p); p = w; } }
  (void)prev;
  gtk_widget_set_visible(pinnedFlow, !sideCustom && !pins.empty());
  for (Tab* t : tabs) updateRow(t);
  pillKick();
  if (sideCustom) sideSync();
}

void Browser::refreshSpaces() {
  if (!spaceBar) return;
  while (GtkWidget* c = gtk_widget_get_first_child(spaceBar)) gtk_box_remove(GTK_BOX(spaceBar), c);
  const J& sp = S.v["spaces"];
  for (size_t i = 0; i < sp.a.size(); i++) {
    GtkWidget* b = gtk_button_new();
    { std::string nm = sp.a[i].str("name", "Space"); const char* e = nm.empty() ? "S" : g_utf8_offset_to_pointer(nm.c_str(), 1);
      std::string first = nm.empty() ? "S" : nm.substr(0, e - nm.c_str()); gchar* up = g_utf8_strup(first.c_str(), -1);
      gtk_button_set_child(GTK_BUTTON(b), gtk_label_new(up)); g_free(up); }
    gtk_widget_add_css_class(b, "spacebtn"); gtk_widget_add_css_class(b, ("spc" + std::to_string(i)).c_str());
    if ((int)i == space) gtk_widget_add_css_class(b, "cur");
    gtk_widget_set_tooltip_text(b, sp.a[i].str("name", "Space").c_str());
    conn<void>(b, "clicked", [this, i]() { switchSpace((int)i); });
    gtk_box_append(GTK_BOX(spaceBar), b);
  }
  GtkWidget* add = gtk_button_new_from_icon_name("list-add-symbolic");
  gtk_widget_add_css_class(add, "flat"); gtk_widget_set_tooltip_text(add, "New space");
  conn<void>(add, "clicked", [this]() {
    J sp = S.v["spaces"]; J o = J::obj(); static const char* cols[] = {"#e5534b", "#3fb950", "#d29922", "#a371f7", "#39c5cf", "#f778ba"};
    o["name"] = "Space " + std::to_string(sp.a.size() + 1); o["color"] = cols[sp.a.size() % 6]; sp.push(o);
    S.set("spaces", sp); applyCss(); switchSpace((int)sp.a.size() - 1);
  });
  gtk_box_append(GTK_BOX(spaceBar), add);
  applyTint();
  if (sideCustom) sideSync();
}

void Browser::switchSpace(int i, int dir) {
  const J& sp = S.v["spaces"];
  if (i < 0 || i >= (int)sp.a.size()) return;
  if (!dir && i != space) dir = i > space ? 1 : -1;
  space = i; refreshSpaces(); refreshSidebar();
  if (dir && Motion::full() && tabsBox) {   // the rows slide in from the side the space lies on
    for (GtkWidget* w : {tabsBox, pinnedFlow}) { const char* a = "wz-slide-r"; const char* b = "wz-slide-l";
      gtk_widget_remove_css_class(w, a); gtk_widget_remove_css_class(w, b);
      g_object_ref(w);
      gtk_widget_add_css_class(w, dir > 0 ? a : b);
      g_timeout_add(260, [](gpointer p) -> gboolean { GtkWidget* x = GTK_WIDGET(p); gtk_widget_remove_css_class(x, "wz-slide-r"); gtk_widget_remove_css_class(x, "wz-slide-l"); g_object_unref(x); return G_SOURCE_REMOVE; }, w); }
  }
  if ((int)lastInSpace.size() <= i) lastInSpace.resize(i + 1, 0);
  Tab* pick = tabById(lastInSpace[i]);
  if (pick && !(pick->space == i || (pick->pinned && S.on("pinsEverySpace")))) pick = nullptr;
  if (!pick) { auto v = inSpace(); if (!v.empty()) pick = v.front(); }
  if (!pick) pick = newTab("wisdom://newtab", false, false, i);
  selectTab(pick);
}

// ------------------------------------------------------------------ lifecycle of a tab
Tab* Browser::newTab(const std::string& url, bool select, bool priv, int sp, bool pinned, bool afterCurrent) {
  Tab* t = new Tab; t->id = nextTab++; t->url = url; t->priv = priv; t->pinned = pinned;
  t->space = sp < 0 ? space : sp; t->lastActive = time(nullptr);
  t->favHost = hostOf(url);
  t->page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(t->page, TRUE); gtk_widget_set_vexpand(t->page, TRUE);
  gtk_stack_add_named(GTK_STACK(stack), t->page, ("t" + std::to_string(t->id)).c_str());
  makeRow(t);
  if (afterCurrent && cur) {
    auto it = std::find(tabs.begin(), tabs.end(), cur);
    tabs.insert(it == tabs.end() ? tabs.end() : it + 1, t);
  } else tabs.push_back(t);
  refreshSidebar();
  if (t->rev && gtk_widget_get_parent(t->rev) && !t->inFlow) Motion::enter(t->rev);
  if (select) selectTab(t);
  saveSession();
  return t;
}

static void destroyView(Tab* t) {
  if (t->wv) {
    g_signal_handlers_destroy(t->wv);
    if (GtkWidget* p = gtk_widget_get_parent(GTK_WIDGET(t->wv))) {
      if (GTK_IS_BOX(p)) gtk_box_remove(GTK_BOX(p), GTK_WIDGET(t->wv));
      else if (GTK_IS_PANED(p)) {
        if (gtk_paned_get_start_child(GTK_PANED(p)) == GTK_WIDGET(t->wv)) gtk_paned_set_start_child(GTK_PANED(p), nullptr);
        else gtk_paned_set_end_child(GTK_PANED(p), nullptr);
      }
    }
    t->wv = nullptr;
  }
  if (t->ucm) { g_object_unref(t->ucm); t->ucm = nullptr; }
}

void Browser::closeTab(Tab* t, bool remember) {
  if (!t) return;
  if (t->splitWith) unsplit(t);
  if (remember && !t->priv && !t->url.empty() && t->url != "wisdom://newtab" && schemeOf(t->url) != "wisdom") {
    closed.push_back({t->url, t->title, t->space, t->pinned});
    if (closed.size() > 50) closed.erase(closed.begin());
  }
  bool wasCur = t == cur;
  Tab* next = nullptr;
  if (wasCur) {
    if (S.on("closeGoesBack")) {
      for (auto it = mru.rbegin(); it != mru.rend(); ++it) { Tab* c = tabById(*it); if (c && c != t) { auto v = inSpace(); if (std::find(v.begin(), v.end(), c) != v.end()) { next = c; break; } } }
    }
    if (!next) {
      auto v = inSpace(); auto it = std::find(v.begin(), v.end(), t);
      if (it != v.end()) { if (it + 1 != v.end()) next = *(it + 1); else if (it != v.begin()) next = *(it - 1); }
    }
  }
  mru.erase(std::remove(mru.begin(), mru.end(), t->id), mru.end());
  bool wasPriv = t->priv;
  destroyView(t);
  if (t->rev) {
    GtkWidget* rev = t->rev; bool flow = t->inFlow; GtkWidget* fl = pinnedFlow; GtkWidget* bx = tabsBox;
    Motion::leave(rev, [rev, flow, fl, bx]() {
      if (gtk_widget_get_parent(rev)) { if (flow) gtk_flow_box_remove(GTK_FLOW_BOX(fl), rev); else gtk_box_remove(GTK_BOX(bx), rev); }
      g_object_unref(rev);
    });
    t->rev = nullptr; t->row = nullptr;
  }
  if (t->page) gtk_stack_remove(GTK_STACK(stack), t->page);
  if (t->state) g_bytes_unref(t->state);
  if (t->badCert) g_object_unref(t->badCert);
  tabs.erase(std::remove(tabs.begin(), tabs.end(), t), tabs.end());
  if (cur == t) cur = nullptr;
  delete t;
  if (wasPriv && std::none_of(tabs.begin(), tabs.end(), [](Tab* x) { return x->priv; })) resetPrivate();
  refreshSidebar();
  if (wasCur) {
    if (!next) {
      auto v = inSpace();
      if (!v.empty()) next = v.front();
      else if (tabs.empty() && !S.on("keepWindowOnLastClose") && !shuttingDown) { quit(); return; }
      else next = newTab("wisdom://newtab", false);
    }
    selectTab(next);
  }
  saveSession();
}

void Browser::selectTab(Tab* t) {
  if (!t) return;
  if (cur && cur != t) cur->lastActive = time(nullptr);
  if (t->space != space && !(t->pinned && S.on("pinsEverySpace"))) { space = t->space; refreshSpaces(); refreshSidebar(); }
  if ((int)lastInSpace.size() <= t->space) lastInSpace.resize(t->space + 1, 0);
  lastInSpace[t->space] = t->id;
  mru.erase(std::remove(mru.begin(), mru.end(), t->id), mru.end()); mru.push_back(t->id);
  if (mru.size() > 200) mru.erase(mru.begin());
  Tab* old = cur; cur = t; t->lastActive = time(nullptr);
  ensureView(t);
  Tab* owner = splitOwnerOf(t);
  Tab* shown = owner ? owner : t;
  if (shown != t) ensureView(shown);
  Motion::showPage(stack, ("t" + std::to_string(shown->id)).c_str(), old && old->space != t->space ? (t->space > old->space ? -1 : 1) : 0);
  if (old && old != t) updateRow(old);
  updateRow(t);
  pillKick();
  if (sideCustom) sideSync();
  showFind(false);
  updateToolbar(); updateAddrText(); updateBookmarksBar();
  std::string title = t->title.empty() ? "Wisdom" : t->title + " \xE2\x80\x94 Wisdom";
  gtk_window_set_title(GTK_WINDOW(win), title.c_str());
  bool blank = t->url.empty() || t->url == "wisdom://newtab";
  if (blank) { gtk_widget_grab_focus(addr); gtk_editable_select_region(GTK_EDITABLE(addr), 0, -1); }
  else if (t->wv) gtk_widget_grab_focus(GTK_WIDGET(t->wv));
  saveSession();
}

void Browser::ensureView(Tab* t, WebKitWebView* related) {
  if (t->wv) return;
  if (S.on("shield") && !filterReady) {      // never load a page before the blocker is ready
    int id = t->id;
    afterFilter.push_back([this, id]() { Tab* x = tabById(id); if (x && !x->wv) ensureView(x); });
    return;
  }
  t->wv = makeView(t, related);
  gtk_box_append(GTK_BOX(t->page), GTK_WIDGET(t->wv));
  bool wasAsleep = t->asleep; t->asleep = false;
  if (t->state && wasAsleep) {
    WebKitWebViewSessionState* st = webkit_web_view_session_state_new(t->state);
    g_bytes_unref(t->state); t->state = nullptr;
    if (st) {
      webkit_web_view_restore_session_state(t->wv, st);
      webkit_web_view_session_state_unref(st);
      WebKitBackForwardList* l = webkit_web_view_get_back_forward_list(t->wv);
      WebKitBackForwardListItem* it = webkit_back_forward_list_get_current_item(l);
      if (it) { webkit_web_view_go_to_back_forward_list_item(t->wv, it); updateRow(t); return; }
    }
  }
  if (!related) {
    std::string u = t->url.empty() ? "wisdom://newtab" : t->url;
    webkit_web_view_load_uri(t->wv, u.c_str());
  }
  updateRow(t);
}

void Browser::sleepTab(Tab* t) {
  if (!t->wv || t == cur || t->keepAwake || t->audible || t->loading || t->splitWith) return;
  if (!t->priv && Sites.boolean(siteHost(t), "keepAwake", false)) return;
  WebKitWebViewSessionState* st = webkit_web_view_get_session_state(t->wv);
  if (t->state) g_bytes_unref(t->state);
  t->state = st ? webkit_web_view_session_state_serialize(st) : nullptr;
  if (st) webkit_web_view_session_state_unref(st);
  destroyView(t);
  t->asleep = true; t->audible = false; t->progress = 0;
  updateRow(t);
}

void Browser::tickSleep() {
  if (sleepTimer) { g_source_remove(sleepTimer); sleepTimer = 0; }
  sleepTimer = g_timeout_add_seconds(60, [](gpointer) -> gboolean { B->tickSleep(); return G_SOURCE_REMOVE; }, nullptr);
  time_t now = time(nullptr);
  if (S.on("sleepTabs")) {
    long lim = (long)(S.num("sleepMinutes") < 1 ? 1 : S.num("sleepMinutes")) * 60;
    for (Tab* t : std::vector<Tab*>(tabs)) if (t->wv && now - t->lastActive > lim) sleepTab(t);
  }
  double hrs = S.num("closeIdleHours");
  if (hrs > 0) {
    for (Tab* t : std::vector<Tab*>(tabs))
      if (t != cur && !t->pinned && !t->keepAwake && !t->audible && !t->splitWith && now - t->lastActive > (long)(hrs * 3600)) closeTab(t, true);
  }
}

void Browser::moveTabBefore(Tab* t, Tab* before) {
  tabs.erase(std::remove(tabs.begin(), tabs.end(), t), tabs.end());
  if (before) {
    t->pinned = before->pinned;
    if (!t->pinned) t->space = before->space;
    auto it = std::find(tabs.begin(), tabs.end(), before); tabs.insert(it, t);
  } else tabs.push_back(t);
  refreshSidebar(); saveSession();
}

void Browser::setPinned(Tab* t, bool p) { t->pinned = p; refreshSidebar(); saveSession(); }

void Browser::duplicate(Tab* t) { newTab(t->url, true, t->priv, t->space, false, true); }

void Browser::reopenClosed() {
  if (closed.empty()) { toast("No closed tabs to reopen"); return; }
  Closed c = closed.back(); closed.pop_back();
  newTab(c.url, true, false, c.space < (int)S.v["spaces"].a.size() ? c.space : space, c.pinned);
}

// ------------------------------------------------------------------ split view
void Browser::splitWith(Tab* a, Tab* b) {
  if (!a || !b || a == b || a->splitWith || b->splitWith) { toast("These tabs can't be split"); return; }
  ensureView(a); ensureView(b);
  if (!a->wv || !b->wv) return;
  g_object_ref(a->wv); g_object_ref(b->wv);
  gtk_box_remove(GTK_BOX(a->page), GTK_WIDGET(a->wv));
  gtk_box_remove(GTK_BOX(b->page), GTK_WIDGET(b->wv));
  GtkWidget* pn = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_hexpand(pn, TRUE); gtk_widget_set_vexpand(pn, TRUE);
  gtk_paned_set_start_child(GTK_PANED(pn), GTK_WIDGET(a->wv)); gtk_paned_set_end_child(GTK_PANED(pn), GTK_WIDGET(b->wv));
  gtk_paned_set_resize_start_child(GTK_PANED(pn), TRUE); gtk_paned_set_resize_end_child(GTK_PANED(pn), TRUE);
  gtk_paned_set_shrink_start_child(GTK_PANED(pn), FALSE); gtk_paned_set_shrink_end_child(GTK_PANED(pn), FALSE);
  gtk_box_append(GTK_BOX(a->page), pn);
  g_object_unref(a->wv); g_object_unref(b->wv);
  a->paned = pn; a->splitOwner = true; a->splitWith = b->id; b->splitWith = a->id;
  updateRow(a); updateRow(b);
  selectTab(b);
}

void Browser::unsplit(Tab* t) {
  Tab* o = splitOwnerOf(t); if (!o) return;
  Tab* p = tabById(o->splitWith);
  if (p && o->wv && p->wv && o->paned) {
    g_object_ref(o->wv); g_object_ref(p->wv);
    gtk_paned_set_start_child(GTK_PANED(o->paned), nullptr); gtk_paned_set_end_child(GTK_PANED(o->paned), nullptr);
    gtk_box_remove(GTK_BOX(o->page), o->paned);
    gtk_box_append(GTK_BOX(o->page), GTK_WIDGET(o->wv)); gtk_box_append(GTK_BOX(p->page), GTK_WIDGET(p->wv));
    g_object_unref(o->wv); g_object_unref(p->wv);
  }
  o->paned = nullptr; o->splitOwner = false; o->splitWith = 0;
  if (p) { p->splitWith = 0; updateRow(p); }
  updateRow(o);
  if (cur) { Tab* c = cur; gtk_stack_set_visible_child_name(GTK_STACK(stack), ("t" + std::to_string(c->id)).c_str()); }
}

// ------------------------------------------------------------------ row menu
void Browser::rowMenu(Tab* t, GtkWidget* at) {
  GtkWidget* pop = gtk_popover_new();
  gtk_widget_set_parent(pop, at);
  gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
  if (menuRectSet) gtk_popover_set_pointing_to(GTK_POPOVER(pop), &menuRect);
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_popover_set_child(GTK_POPOVER(pop), box);
  int id = t->id;
  auto item = [&](const std::string& label, std::function<void(Tab*)> fn) {
    GtkWidget* b = gtk_button_new_with_label(label.c_str());
    gtk_widget_add_css_class(b, "flat");
    GtkWidget* l = gtk_button_get_child(GTK_BUTTON(b)); gtk_label_set_xalign(GTK_LABEL(l), 0);
    conn<void>(b, "clicked", [this, id, pop, fn]() { gtk_popover_popdown(GTK_POPOVER(pop)); if (Tab* tb = tabById(id)) fn(tb); });
    gtk_box_append(GTK_BOX(box), b);
  };
  item("Reload", [this](Tab* x) { ensureView(x); if (x->wv) webkit_web_view_reload(x->wv); });
  item("Duplicate", [this](Tab* x) { duplicate(x); });
  item(t->pinned ? "Unpin" : "Pin", [this](Tab* x) { setPinned(x, !x->pinned); });
  if (t->wv) item(t->muted ? "Unmute" : "Mute", [this](Tab* x) { x->muted = !x->muted; webkit_web_view_set_is_muted(x->wv, x->muted); updateRow(x); });
  if (!t->priv) {
    std::string host = siteHost(t);
    bool keep = Sites.boolean(host, "keepAwake", false);
    if (!host.empty()) item(keep ? "Let this site sleep" : "Keep this site awake", [this, host, keep](Tab*) { setSiteFlag(host, "keepAwake", J(!keep)); });
  }
  if (t->wv && t != cur && !t->splitWith) item("Sleep now", [this](Tab* x) { sleepTab(x); });
  if (cur && cur != t && !t->splitWith && !cur->splitWith) item("Split with current tab", [this](Tab* x) { splitWith(cur, x); });
  if (t->splitWith) item("Separate split tabs", [this](Tab* x) { unsplit(x); });
  const J& sp = S.v["spaces"];
  if (sp.a.size() > 1) for (size_t i = 0; i < sp.a.size(); i++) if ((int)i != t->space)
    item("Move to " + sp.a[i].str("name", "space"), [this, i](Tab* x) { x->space = (int)i; x->pinned = false; refreshSidebar(); saveSession(); });
  item("Copy link", [this](Tab* x) { gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), x->url.c_str()); });
  item("Close other tabs", [this](Tab* x) { for (Tab* o : inSpace()) if (o != x && !o->pinned) closeTab(o); });
  item("Close tabs below", [this](Tab* x) {
    auto v = inSpace(); auto it = std::find(v.begin(), v.end(), x);
    if (it != v.end()) for (auto j = it + 1; j != v.end(); ++j) if (!(*j)->pinned) closeTab(*j);
  });
  item("Close", [this](Tab* x) { closeTab(x); });
  conn<void>(pop, "closed", [pop]() { g_idle_add([](gpointer p) -> gboolean { gtk_widget_unparent(GTK_WIDGET(p)); return G_SOURCE_REMOVE; }, pop); });
  gtk_popover_popup(GTK_POPOVER(pop));
}

// ------------------------------------------------------------------ session
void Browser::saveSession() {
  saveLater("session", [this]() {
    J j = J::obj(); J arr = J::arr(); int curIdx = -1, n = 0;
    for (Tab* t : tabs) {
      if (t->priv || t->url.empty()) continue;
      J o = J::obj(); o["url"] = t->url; o["title"] = t->title; o["pinned"] = t->pinned; o["space"] = t->space; o["keep"] = t->keepAwake;
      arr.push(o); if (t == cur) curIdx = n; n++;
    }
    j["tabs"] = arr; j["cur"] = curIdx; j["space"] = space;
    J cl = J::arr(); size_t from = closed.size() > 30 ? closed.size() - 30 : 0;
    for (size_t i = from; i < closed.size(); i++) { J o = J::obj(); o["url"] = closed[i].url; o["title"] = closed[i].title; o["space"] = closed[i].space; o["pinned"] = closed[i].pinned; cl.push(o); }
    j["closed"] = cl;
    writeFileAtomic(dataDir() + "/session.json", j.dump(1));
  }, 1200);
}

void Browser::loadSession() {
  std::string raw; if (!readFile(dataDir() + "/session.json", raw)) return;
  bool ok; J j = J::parse(raw, &ok); if (!ok || !j.isObj()) return;
  size_t nsp = S.v["spaces"].a.size();
  space = std::min((int)j.num("space"), (int)nsp - 1); if (space < 0) space = 0;
  const J* arr = j.find("tabs"); std::vector<Tab*> made;
  if (arr) for (auto& o : arr->a) {
    int sp = std::min((int)o.num("space"), (int)nsp - 1); if (sp < 0) sp = 0;
    Tab* t = newTab(o.str("url"), false, false, sp, o.boolean("pinned"));
    t->title = o.str("title"); t->keepAwake = o.boolean("keep"); t->asleep = true;   // lazy: costs nothing until clicked
    updateRow(t); made.push_back(t);
  }
  if (const J* cl = j.find("closed")) for (auto& o : cl->a) closed.push_back({o.str("url"), o.str("title"), (int)o.num("space"), o.boolean("pinned")});
  int ci = (int)j.num("cur", -1);
  if (ci >= 0 && ci < (int)made.size()) selectTab(made[ci]);
  else if (!made.empty()) selectTab(made.front());
}

}  // namespace W
