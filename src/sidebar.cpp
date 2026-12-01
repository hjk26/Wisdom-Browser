// The tab column, drawn by hand.
//
// One drawing surface paints the "New Tab" row, the pinned tiles, the tab rows and the space switcher, and
// answers the pointer itself. Every position, size, opacity and scale is a critically damped spring, so
// rows glide when tabs open, close, reorder or scroll, the selection is one pill that travels, a pressed
// row eases to 97%, and a dragged tab lifts out of the list while the others make room.
//
// Cost: nothing runs while nothing moves. A frame callback is added when a spring is unsettled and removed
// as soon as every spring rests, so the idle CPU use stays at zero.
#include "app.h"
#include "motion.h"
#include <cairo.h>
#include <cmath>
#include <map>
#include <pango/pangocairo.h>

namespace W {

GdkTexture* sideFavFor(const std::string& host);

namespace {

// --- a critically damped spring on one number -----------------------------------------------------------
struct Sp {
  double x = 0, v = 0, t = 0; bool set = false;
  void to(double target, bool snap) { t = target; if (!set || snap) { x = target; v = 0; set = true; } }
  bool step(double dt, double k) {          // returns true while still moving
    if (std::fabs(t - x) < 0.02 && std::fabs(v) < 0.05) { x = t; v = 0; return false; }
    double c = 2 * std::sqrt(k);
    for (int i = 0; i < 2; i++) { double h = dt / 2; v += (k * (t - x) - c * v) * h; x += v * h; }
    return true;
  }
};

struct Item {
  enum Kind { NewTab, Pin, Row } kind = Row;
  int id = 0;                 // tab id (0 for the New Tab row)
  Sp x, y, w, h, a, hover, press, lift;
  bool dying = false;
  double tx = 0, ty = 0, tw = 0, th = 0;   // layout targets
};

struct Side {
  Browser* b = nullptr; GtkWidget* da = nullptr;
  std::vector<Item*> items;
  Sp pillY, pillH, pillA, scroll;
  double scrollTarget = 0, contentH = 0, viewH = 0;
  int hoverId = -1; Item* hoverItem = nullptr; bool hoverClose = false, hoverAudio = false;
  int hoverSpace = -2;                       // -1 = the "+" button, >=0 = a space
  Item* pressItem = nullptr; double pressX = 0, pressY = 0; int pressBtn = 0; int pressSpace = -2;
  Item* drag = nullptr; double dragX = 0, dragY = 0, dragOffY = 0, dragOffX = 0;
  Sp spacePill, spacePillW; std::vector<Sp> spaceHover;
  guint tick = 0; gint64 last = 0; gint64 settleAt = 0;
  std::map<std::string, cairo_surface_t*> icons;
  double W_ = 200;
  // metrics (logical pixels)
  double pad = 8, rowH = 28, gap = 2, pinH = 40, pinGap = 6, barH = 40, radius = 9;
};
Side* g = nullptr;

// --- drawing helpers ------------------------------------------------------------------------------------
void rr(cairo_t* c, double x, double y, double w, double h, double r) {
  r = std::min(r, std::min(w, h) / 2); if (w <= 0 || h <= 0) { cairo_new_path(c); return; }
  cairo_new_sub_path(c);
  cairo_arc(c, x + w - r, y + r, r, -M_PI / 2, 0); cairo_arc(c, x + w - r, y + h - r, r, 0, M_PI / 2);
  cairo_arc(c, x + r, y + h - r, r, M_PI / 2, M_PI); cairo_arc(c, x + r, y + r, r, M_PI, 3 * M_PI / 2);
  cairo_close_path(c);
}

struct Ink { double r, g, b; bool dark; };
Ink ink(GtkWidget* w) {
  GdkRGBA f; gtk_widget_get_color(w, &f);
  return {f.red, f.green, f.blue, (0.2126 * f.red + 0.7152 * f.green + 0.0722 * f.blue) > 0.5};
}

cairo_surface_t* iconFor(Side* s, Tab* t, int px) {
  auto it = s->icons.find(t->favHost);
  if (!t->favHost.empty() && it != s->icons.end()) return it->second;
  GdkTexture* tex = nullptr;
  if (!t->favHost.empty()) tex = sideFavFor(t->favHost);
  if (!tex) return nullptr;
  int w = gdk_texture_get_width(tex), h = gdk_texture_get_height(tex);
  cairo_surface_t* sf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  gdk_texture_download(tex, cairo_image_surface_get_data(sf), cairo_image_surface_get_stride(sf));
  cairo_surface_mark_dirty(sf); (void)px;
  s->icons[t->favHost] = sf;
  return sf;
}

void drawIcon(Side* s, cairo_t* c, Tab* t, double cx, double cy, double size, double alpha, const Ink& k) {
  cairo_surface_t* sf = iconFor(s, t, (int)size);
  if (sf) {
    double iw = cairo_image_surface_get_width(sf), ih = cairo_image_surface_get_height(sf);
    cairo_save(c); cairo_translate(c, cx - size / 2, cy - size / 2); cairo_scale(c, size / iw, size / ih);
    cairo_set_source_surface(c, sf, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_GOOD);
    cairo_translate(c, 0, 0); cairo_rectangle(c, 0, 0, iw, ih); cairo_clip(c);
    cairo_paint_with_alpha(c, alpha); cairo_restore(c);
    return;
  }
  // no icon yet: a quiet rounded page glyph, or a mask for private tabs
  cairo_save(c); cairo_set_source_rgba(c, k.r, k.g, k.b, 0.28 * alpha);
  rr(c, cx - size * 0.36, cy - size * 0.46, size * 0.72, size * 0.92, 3); cairo_fill(c);
  if (t->priv) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.55 * alpha); cairo_arc(c, cx, cy, size * 0.18, 0, 2 * M_PI); cairo_fill(c); }
  cairo_restore(c);
}

void text(GtkWidget* w, cairo_t* c, const std::string& s, double x, double y, double maxw, double size, int weight,
          const Ink& k, double alpha, bool center = false) {
  PangoLayout* l = pango_cairo_create_layout(c);
  PangoFontDescription* fd = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(w)));
  pango_font_description_set_absolute_size(fd, size * PANGO_SCALE); pango_font_description_set_weight(fd, (PangoWeight)weight);
  pango_layout_set_font_description(l, fd); pango_font_description_free(fd);
  pango_layout_set_text(l, s.c_str(), -1); pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
  pango_layout_set_width(l, (int)(maxw * PANGO_SCALE));
  int tw, th; pango_layout_get_pixel_size(l, &tw, &th);
  if (center) x += (maxw - tw) / 2;
  cairo_set_source_rgba(c, k.r, k.g, k.b, alpha); cairo_move_to(c, x, y - th / 2.0); pango_cairo_show_layout(c, l);
  g_object_unref(l);
}

// --- layout: where every item wants to be -----------------------------------------------------------------
std::vector<Tab*> visible(Side* s) { return s->b->inSpace(); }

Item* find(Side* s, Item::Kind k, int id) { for (Item* i : s->items) if (i->kind == k && i->id == id && !i->dying) return i; return nullptr; }

double viewHeight(Side* s) { return std::max(40.0, gtk_widget_get_height(s->da) - s->barH); }

// Where drag would drop: index into the list of non-dragged rows
void layout(Side* s, bool snap) {
  Browser* b = s->b;
  s->W_ = std::max(100, gtk_widget_get_width(s->da));
  s->rowH = S.on("roomyTabs") ? 36 : 28;
  auto vis = visible(s);
  std::vector<Tab*> pins, rows; for (Tab* t : vis) (t->pinned ? pins : rows).push_back(t);

  // reconcile items with tabs: add new ones, retire missing ones
  auto want = [&](Item::Kind k, int id) { return find(s, k, id); };
  if (!want(Item::NewTab, 0)) { Item* i = new Item; i->kind = Item::NewTab; i->a.to(1, true); s->items.push_back(i); }
  for (Tab* t : pins) if (!want(Item::Pin, t->id)) { Item* i = new Item; i->kind = Item::Pin; i->id = t->id; s->items.push_back(i); i->a.to(0, true); i->a.t = 1; }
  for (Tab* t : rows) if (!want(Item::Row, t->id)) { Item* i = new Item; i->kind = Item::Row; i->id = t->id; s->items.push_back(i); i->a.to(0, true); i->a.t = 1; i->h.to(0, true); }
  for (Item* i : s->items) {
    if (i->kind == Item::NewTab || i->dying) continue;
    Tab* t = b->tabById(i->id);
    bool keep = t && std::find(vis.begin(), vis.end(), t) != vis.end() && (i->kind == Item::Pin ? t->pinned : !t->pinned);
    if (!keep) { i->dying = true; i->a.t = 0; i->h.t = 0; }
  }

  double W = s->W_, p = s->pad, y = 6;
  Item* nt = find(s, Item::NewTab, 0);
  nt->tx = p; nt->ty = y; nt->tw = W - 2 * p; nt->th = s->rowH; y += s->rowH + 4;

  // pinned tiles: three columns
  int cols = 3; double tileW = (W - 2 * p - (cols - 1) * s->pinGap) / cols;
  std::vector<Item*> pi, ri;
  for (Tab* t : pins) if (Item* i = find(s, Item::Pin, t->id)) pi.push_back(i);
  for (Tab* t : rows) if (Item* i = find(s, Item::Row, t->id)) ri.push_back(i);
  // while dragging, the dragged item leaves the flow and a gap opens where it would land
  int slot = -1; bool slotPin = false;
  if (s->drag) {
    double cy = s->dragY - s->scroll.x;   // y in content space
    double pinBottom = y + (pi.empty() ? 0 : std::ceil((pi.size() + (s->drag->kind == Item::Pin ? 0 : 0)) / (double)cols) * (s->pinH + s->pinGap));
    slotPin = (s->drag->kind == Item::Pin && cy < pinBottom + s->rowH * 0.5) || (cy < y + s->pinH * 0.6 && !pi.empty());
    pi.erase(std::remove(pi.begin(), pi.end(), s->drag), pi.end());
    ri.erase(std::remove(ri.begin(), ri.end(), s->drag), ri.end());
    if (slotPin) {
      int col = std::max(0, std::min(cols - 1, (int)((s->dragX - p) / (tileW + s->pinGap)))); int row = std::max(0, (int)((cy - y) / (s->pinH + s->pinGap)));
      slot = std::min((int)pi.size(), row * cols + col);
    } else {
      double ry = y + (pi.empty() && !s->drag ? 0 : (pi.size() + 1 + cols - 1) / cols * (s->pinH + s->pinGap)) + 6;
      slot = std::max(0, std::min((int)ri.size(), (int)std::lround((cy - ry) / (s->rowH + s->gap))));
    }
  }
  if (s->drag) { if (slotPin) pi.insert(pi.begin() + slot, nullptr); else ri.insert(ri.begin() + slot, nullptr); }
  int n = 0;
  for (Item* i : pi) { int col = n % cols, row = n / cols; n++;
    if (!i) continue;
    i->tx = p + col * (tileW + s->pinGap); i->ty = y + row * (s->pinH + s->pinGap); i->tw = tileW; i->th = s->pinH; }
  if (!pi.empty() || (s->drag && slotPin)) y += (pi.size() + cols - 1) / cols * (s->pinH + s->pinGap) + 2;
  if (!pi.empty() && !ri.empty()) y += 6;
  for (Item* i : ri) { if (!i) { y += s->rowH + s->gap; continue; } i->tx = p; i->ty = y; i->tw = W - 2 * p; i->th = s->rowH; y += s->rowH + s->gap; }
  s->contentH = y + 8;
  s->viewH = viewHeight(s);

  // dying items hold their place while they fade (they keep their last target)
  for (Item* i : s->items) {
    bool first = !i->x.set;
    i->x.to(i->tx, snap || first); i->y.to(i->ty, snap || first); i->w.to(i->tw, snap || first);
    if (!i->dying) i->h.to(i->th, snap || first && i->kind == Item::NewTab);
    if (first && i->kind != Item::NewTab) { i->x.to(i->tx, true); i->y.to(i->ty, true); i->w.to(i->tw, true); if (!Motion::full()) { i->h.to(i->th, true); i->a.to(1, true); } }
    if (!Motion::full()) { i->h.x = i->h.t; i->a.x = i->a.t; }
  }

  // clamp scroll
  double maxS = std::max(0.0, s->contentH - s->viewH);
  s->scrollTarget = std::max(0.0, std::min(maxS, s->scrollTarget));
  // the selection pill goes to the current tab
  Tab* cur = b->cur; Item* ci = cur && !cur->pinned ? find(s, Item::Row, cur->id) : nullptr;
  if (ci) { s->pillY.to(ci->ty, snap); s->pillH.to(ci->th, snap); s->pillA.to(1, snap); } else s->pillA.to(0, snap);
  // space switcher pill
  int cs = b->space; double sx = 0, sw = 28; (void)sx;
  (void)cs; (void)sw;
}

void drop(Side* s) {
  s->items.erase(std::remove_if(s->items.begin(), s->items.end(), [s](Item* i) {
    if (i->dying && i->a.x < 0.01 && i->h.x < 0.5) { if (s->hoverItem == i) s->hoverItem = nullptr; if (s->pressItem == i) s->pressItem = nullptr; if (s->drag == i) s->drag = nullptr; delete i; return true; } return false; }), s->items.end());
}

// --- the frame loop ---------------------------------------------------------------------------------------
void kick(Side* s);

gboolean onTick(GtkWidget*, GdkFrameClock*, gpointer) {
  Side* s = g; gint64 now = g_get_monotonic_time();
  double dt = s->last ? std::min(0.032, (now - s->last) / 1e6) : 0.016; s->last = now;
  bool moving = false; const double K = 360;
  if (s->drag) layout(s, false);
  for (Item* i : s->items) {
    bool dragged = i == s->drag;
    moving |= i->x.step(dt, K); moving |= i->y.step(dt, K); moving |= i->w.step(dt, K); moving |= i->h.step(dt, K); moving |= i->a.step(dt, 300);
    bool hot = i == s->hoverItem && !s->drag;
    i->hover.to(hot ? 1 : 0, !Motion::full()); moving |= i->hover.step(dt, 700);
    i->press.to(s->pressItem == i && s->pressBtn == 1 && !s->drag ? 1 : 0, !Motion::full()); moving |= i->press.step(dt, 900);
    i->lift.to(dragged ? 1 : 0, !Motion::full()); moving |= i->lift.step(dt, 500);
  }
  moving |= s->pillY.step(dt, 520); moving |= s->pillH.step(dt, 520); moving |= s->pillA.step(dt, 400);
  s->scroll.to(s->scrollTarget, !Motion::full()); moving |= s->scroll.step(dt, 300);
  if (s->spaceHover.size()) for (Sp& h : s->spaceHover) moving |= h.step(dt, 700);
  moving |= s->spacePill.step(dt, 520); moving |= s->spacePillW.step(dt, 520);
  drop(s);
  gtk_widget_queue_draw(s->da);
  if (moving || s->drag) { s->settleAt = now + 120000; return G_SOURCE_CONTINUE; }
  if (now < s->settleAt) return G_SOURCE_CONTINUE;
  s->tick = 0; return G_SOURCE_REMOVE;
}

void kick(Side* s) {
  s->settleAt = g_get_monotonic_time() + 200000;
  if (!s->tick) { s->last = 0; s->tick = gtk_widget_add_tick_callback(s->da, onTick, nullptr, nullptr); }
  gtk_widget_queue_draw(s->da);
}

// --- hit testing --------------------------------------------------------------------------------------------
struct Hit { Item* item = nullptr; bool close = false, audio = false; int space = -2; };

// Space switcher geometry is computed the same way for drawing and hit testing.
struct SpaceBtn { double x, w; int idx; };
std::vector<SpaceBtn> spaceButtons(Side* s) {
  std::vector<SpaceBtn> v; int n = (int)S.v["spaces"].a.size(); double bw = 30, gap = 2;
  double total = (n + 1) * bw + n * gap, x0 = (s->W_ - total) / 2;
  for (int i = 0; i < n; i++) v.push_back({x0 + i * (bw + gap), bw, i});
  v.push_back({x0 + n * (bw + gap), bw, -1});
  return v;
}

Hit hit(Side* s, double px, double py) {
  Hit h; double vh = s->viewH;
  if (py >= gtk_widget_get_height(s->da) - s->barH) {
    for (auto& sb : spaceButtons(s)) if (px >= sb.x && px < sb.x + sb.w) h.space = sb.idx;
    return h;
  }
  if (py > vh + 0) return h;
  double cy = py + s->scroll.x;
  for (auto it = s->items.rbegin(); it != s->items.rend(); ++it) {
    Item* i = *it; if (i->dying || i == s->drag) continue;
    if (px >= i->x.x && px < i->x.x + i->w.x && cy >= i->y.x && cy < i->y.x + i->h.x) {
      h.item = i;
      if (i->kind == Item::Row) {
        h.close = px > i->x.x + i->w.x - 26; Tab* t = s->b->tabById(i->id);
        if (t && t->wv && (t->audible || t->muted) && !h.close) h.audio = px > i->x.x + i->w.x - 48;
      }
      return h;
    }
  }
  return h;
}

// --- painting -------------------------------------------------------------------------------------------------
void drawRow(Side* s, cairo_t* c, Item* i, const Ink& k) {
  Browser* b = s->b; Tab* t = i->kind == Item::NewTab ? nullptr : b->tabById(i->id);
  if (i->kind != Item::NewTab && !t) return;
  double x = i->x.x, y = i->y.x - s->scroll.x, w = i->w.x, h = i->h.x;
  double a = std::max(0.0, std::min(1.0, i->a.x));
  if (h < 1 || a < 0.01) return;
  bool selected = t && t == b->cur;
  double pr = i->press.x, lf = i->lift.x;
  double sc = 1 - 0.03 * pr + 0.025 * lf;
  double cx = x + w / 2, cyy = y + h / 2;
  if (i == s->drag) { cx = s->dragX - s->dragOffX + w / 2; cyy = s->dragY - s->dragOffY + h / 2 - s->scroll.x; }
  cairo_save(c);
  cairo_translate(c, cx, cyy); cairo_scale(c, sc, sc); cairo_translate(c, -w / 2, -h / 2);
  if (lf > 0.01) {     // a soft shadow under a lifted tab
    for (int n = 0; n < 4; n++) { cairo_set_source_rgba(c, 0, 0, 0, 0.05 * lf); rr(c, -n, 2 + n, w + 2 * n, h + n, s->radius + n); cairo_fill(c); }
    cairo_set_source_rgba(c, k.dark ? 0.2 : 1, k.dark ? 0.2 : 1, k.dark ? 0.22 : 1, 0.92 * lf); rr(c, 0, 0, w, h, s->radius); cairo_fill(c);
  }
  double dim = (t && t->asleep && S.on("dimSleeping")) ? 0.55 : 1.0;
  double al = a * dim;
  if (i->kind == Item::Pin) {
    double base = 0.05 + 0.05 * i->hover.x + (selected ? 0.08 : 0);
    cairo_set_source_rgba(c, k.r, k.g, k.b, base * al); rr(c, 0, 0, w, h, 12); cairo_fill(c);
    drawIcon(s, c, t, w / 2, h / 2, 18, al, k);
    if (t->loading) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.5 * al); rr(c, w * 0.3, h - 5, w * 0.4 * std::max(0.05, t->progress), 2, 1); cairo_fill(c); }
    if (t->audible && !t->muted) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.6 * al); cairo_arc(c, w - 8, 8, 2.5, 0, 2 * M_PI); cairo_fill(c); }
  } else if (i->kind == Item::NewTab) {
    cairo_set_source_rgba(c, k.r, k.g, k.b, 0.045 * i->hover.x * al); rr(c, 0, 0, w, h, s->radius); cairo_fill(c);
    double ia = (0.40 + 0.35 * i->hover.x) * al;
    cairo_set_source_rgba(c, k.r, k.g, k.b, ia); cairo_set_line_width(c, 1.4); cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(c, 18, h / 2 - 5); cairo_line_to(c, 18, h / 2 + 5); cairo_move_to(c, 13, h / 2); cairo_line_to(c, 23, h / 2); cairo_stroke(c);
    text(s->da, c, "New Tab", 34, h / 2, w - 44, 12, 500, k, ia);
  } else {
    if (!selected) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.045 * i->hover.x * al); rr(c, 0, 0, w, h, s->radius); cairo_fill(c); }
    drawIcon(s, c, t, 18, h / 2, 16, al, k);
    std::string title = t->title.empty() ? (t->url.empty() || t->url == "wisdom://newtab" ? "New Tab" : t->url) : t->title;
    double reserve = 12 + (i->hover.x > 0.01 || selected ? 22 * std::max(i->hover.x, selected ? 0.0 : 0.0) + 0 : 0);
    bool showClose = i->hover.x > 0.02 && !S.on("iconsOnly");
    bool audio = t->wv && (t->audible || t->muted);
    double right = w - 10 - (showClose ? 20 : 0) - (audio ? 20 : 0);
    double ta = selected ? 0.95 : 0.60 + 0.28 * i->hover.x; (void)reserve;
    if (S.on("highContrastTabs")) ta = selected ? 1.0 : 0.85;
    text(s->da, c, title, 34, h / 2, right - 34, 12, selected ? 600 : 500, k, ta * al);
    double rx = w - 10;
    if (showClose) {
      bool hc = s->hoverItem == i && s->hoverClose;
      cairo_set_source_rgba(c, k.r, k.g, k.b, (hc ? 0.12 : 0.0) * i->hover.x * al); cairo_arc(c, rx - 8, h / 2, 9, 0, 2 * M_PI); cairo_fill(c);
      cairo_set_source_rgba(c, k.r, k.g, k.b, (hc ? 0.9 : 0.5) * i->hover.x * al); cairo_set_line_width(c, 1.3); cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
      cairo_move_to(c, rx - 11, h / 2 - 3); cairo_line_to(c, rx - 5, h / 2 + 3); cairo_move_to(c, rx - 5, h / 2 - 3); cairo_line_to(c, rx - 11, h / 2 + 3); cairo_stroke(c);
      rx -= 20;
    }
    if (audio) {    // a small speaker, struck through when muted
      cairo_set_source_rgba(c, k.r, k.g, k.b, 0.7 * al);
      cairo_move_to(c, rx - 14, h / 2 - 2); cairo_line_to(c, rx - 11, h / 2 - 2); cairo_line_to(c, rx - 7, h / 2 - 5); cairo_line_to(c, rx - 7, h / 2 + 5);
      cairo_line_to(c, rx - 11, h / 2 + 2); cairo_line_to(c, rx - 14, h / 2 + 2); cairo_close_path(c); cairo_fill(c);
      cairo_set_line_width(c, 1.2);
      if (t->muted) { cairo_move_to(c, rx - 5, h / 2 - 3); cairo_line_to(c, rx - 1, h / 2 + 3); cairo_move_to(c, rx - 1, h / 2 - 3); cairo_line_to(c, rx - 5, h / 2 + 3); cairo_stroke(c); }
      else { cairo_arc(c, rx - 7, h / 2, 4, -0.9, 0.9); cairo_stroke(c); }
    }
    if (t->loading) {   // a hairline of progress under the row
      cairo_set_source_rgba(c, k.r, k.g, k.b, 0.35 * al);
      rr(c, 10, h - 2.5, (w - 20) * std::max(0.06, t->progress), 1.6, 0.8); cairo_fill(c);
    }
  }
  cairo_restore(c);
}

void snapshotDraw(GtkDrawingArea*, cairo_t* c, int W, int H, gpointer) {
  Side* s = g; Ink k = ink(s->da);
  if (!s->W_ || s->W_ != W) s->W_ = W;
  // content, clipped above the switcher
  cairo_save(c); cairo_rectangle(c, 0, 0, W, H - s->barH); cairo_clip(c);
  // the selection pill
  if (s->pillA.x > 0.01 && s->pillH.x > 1) {
    double y = s->pillY.x - s->scroll.x;
    cairo_set_source_rgba(c, k.r, k.g, k.b, 0.075 * std::min(1.0, s->pillA.x));
    rr(c, s->pad, y, W - 2 * s->pad, s->pillH.x, s->radius); cairo_fill(c);
  }
  // draw in y order so lifted tabs sit on top
  std::vector<Item*> order = s->items; std::stable_sort(order.begin(), order.end(), [](Item* a, Item* b) { return a->lift.x < b->lift.x; });
  for (Item* i : order) drawRow(s, c, i, k);
  cairo_restore(c);
  // soft edges where the list scrolls under the top or bottom
  // (a hairline above the space switcher while the list is longer than the view)
  if (s->contentH > s->viewH + 1) {
    cairo_set_source_rgba(c, k.r, k.g, k.b, 0.06); cairo_rectangle(c, 12, H - s->barH, W - 24, 1); cairo_fill(c);
  }
  // space switcher
  auto sp = s->b->S_spaces();
  auto btns = spaceButtons(s);
  if (s->spaceHover.size() < btns.size()) s->spaceHover.resize(btns.size());
  for (auto& sb : btns) {
    double y = H - s->barH + (s->barH - 26) / 2; double hv = s->spaceHover[sb.idx < 0 ? btns.size() - 1 : sb.idx].x;
    bool cur = sb.idx == s->b->space;
    if (sb.idx == s->b->space) { s->spacePill.to(sb.x, !Motion::full() || !s->spacePill.set); s->spacePillW.to(sb.w, true); }
    if (!cur) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.06 * hv); rr(c, sb.x, y, sb.w, 26, 9); cairo_fill(c); }
    if (sb.idx < 0) {
      cairo_set_source_rgba(c, k.r, k.g, k.b, 0.40 + 0.3 * hv); cairo_set_line_width(c, 1.4); cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
      cairo_move_to(c, sb.x + sb.w / 2, y + 8); cairo_line_to(c, sb.x + sb.w / 2, y + 18); cairo_move_to(c, sb.x + sb.w / 2 - 5, y + 13); cairo_line_to(c, sb.x + sb.w / 2 + 5, y + 13); cairo_stroke(c);
    }
  }
  if (s->spacePill.set) { cairo_set_source_rgba(c, k.r, k.g, k.b, 0.10); rr(c, s->spacePill.x, H - s->barH + (s->barH - 26) / 2, s->spacePillW.x, 26, 9); cairo_fill(c); }
  for (auto& sb : btns) {
    if (sb.idx < 0) continue;
    double y = H - s->barH + s->barH / 2; bool cur = sb.idx == s->b->space;
    std::string nm = sp[sb.idx].first; const char* e = nm.empty() ? "" : g_utf8_offset_to_pointer(nm.c_str(), 1);
    std::string first = nm.empty() ? "S" : nm.substr(0, e - nm.c_str()); gchar* up = g_utf8_strup(first.c_str(), -1);
    Ink col = k; if (cur) { GdkRGBA rc; if (gdk_rgba_parse(&rc, sp[sb.idx].second.c_str())) { col = {rc.red, rc.green, rc.blue, k.dark}; } }
    text(s->da, c, up, sb.x, y, sb.w, 12, 700, col, cur ? 1.0 : 0.55, true); g_free(up);
  }
}

}  // namespace

// ================================================================== public side ==================================
GdkTexture* sideFavFor(const std::string& host);

std::vector<std::pair<std::string, std::string>> Browser::S_spaces() {
  std::vector<std::pair<std::string, std::string>> v; const J& sp = S.v["spaces"];
  for (size_t i = 0; i < sp.a.size(); i++) v.push_back({sp.a[i].str("name", "Space"), sp.a[i].str("color", "#4f7cff")});
  return v;
}

GtkWidget* Browser::sideInit() {
  g = new Side; g->b = this;
  GtkWidget* da = gtk_drawing_area_new(); g->da = da;
  gtk_widget_set_vexpand(da, TRUE); gtk_widget_set_hexpand(da, FALSE); gtk_widget_set_halign(da, GTK_ALIGN_FILL); gtk_widget_set_has_tooltip(da, TRUE); gtk_widget_set_focusable(da, TRUE);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), snapshotDraw, nullptr, nullptr);
  gtk_accessible_update_property(GTK_ACCESSIBLE(da), GTK_ACCESSIBLE_PROPERTY_LABEL, "Tabs", -1);

  GtkEventController* mo = gtk_event_controller_motion_new();
  conn<void, double, double>(mo, "motion", [this](double x, double y) {
    Side* s = g; if (s->drag) return;
    Hit h = hit(s, x, y);
    bool changed = h.item != s->hoverItem || h.close != s->hoverClose || h.space != s->hoverSpace;
    s->hoverItem = h.item; s->hoverClose = h.close; s->hoverAudio = h.audio;
    if (h.space != s->hoverSpace) {
      auto btns = spaceButtons(s); if (s->spaceHover.size() < btns.size()) s->spaceHover.resize(btns.size());
      for (size_t n = 0; n < s->spaceHover.size(); n++) { int idx = n + 1 == btns.size() ? -1 : (int)n; s->spaceHover[n].to(idx == h.space ? 1 : 0, !Motion::full()); }
      s->hoverSpace = h.space;
    }
    if (changed) kick(s);
  });
  conn<void>(mo, "leave", [this]() { Side* s = g; s->hoverItem = nullptr; s->hoverClose = false; s->hoverSpace = -2;
    for (Sp& h : s->spaceHover) h.to(0, !Motion::full()); kick(s); });
  gtk_widget_add_controller(da, mo);

  GtkGesture* cl = gtk_gesture_click_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(cl), 0);
  conn<void, int, double, double>(cl, "pressed", [this, cl](int, double x, double y) {
    Side* s = g; guint btn = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(cl));
    Hit h = hit(s, x, y); s->pressItem = h.item; s->pressBtn = btn; s->pressX = x; s->pressY = y; s->pressSpace = h.space;
    if (btn == 3 && h.item && h.item->kind != Item::NewTab) {
      if (Tab* t = tabById(h.item->id)) {
        GdkRectangle r = {(int)x, (int)y, 1, 1}; menuRect = r; menuRectSet = true; rowMenu(t, g->da); menuRectSet = false;
      }
      s->pressItem = nullptr;
    }
    if (btn == 2 && h.item && h.item->kind != Item::NewTab && S.on("middleClickClose")) { if (Tab* t = tabById(h.item->id)) closeTab(t); s->pressItem = nullptr; }
    kick(s);
  });
  conn<void, int, double, double>(cl, "released", [this, cl](int, double x, double y) {
    Side* s = g; guint btn = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(cl));
    Item* it = s->pressItem; int psp = s->pressSpace; s->pressItem = nullptr; s->pressSpace = -2;
    if (s->drag) { kick(s); return; }
    if (btn == 1) {
      Hit h = hit(s, x, y);
      if (psp != -2 && h.space == psp) {
        if (psp >= 0) switchSpace(psp);
        else { J sp = S.v["spaces"]; J o = J::obj(); static const char* cols[] = {"#e5534b", "#3fb950", "#d29922", "#a371f7", "#39c5cf", "#f778ba"};
          o["name"] = "Space " + std::to_string(sp.a.size() + 1); o["color"] = cols[sp.a.size() % 6]; sp.push(o);
          S.set("spaces", sp); applyCss(); switchSpace((int)sp.a.size() - 1); }
      } else if (it && h.item == it) {
        if (it->kind == Item::NewTab) newTab("wisdom://newtab", true, false, -1, false, S.str("newTabPosition") == "after");
        else if (Tab* t = tabById(it->id)) {
          if (h.close && it->kind == Item::Row) closeTab(t);
          else if (h.audio && t->wv) { t->muted = !t->muted; webkit_web_view_set_is_muted(t->wv, t->muted); updateRow(t); }
          else selectTab(t);
        }
      }
    }
    kick(s);
  });
  gtk_widget_add_controller(da, GTK_EVENT_CONTROLLER(cl));

  // drag to reorder, pin or unpin
  GtkGesture* dr = gtk_gesture_drag_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(dr), 1);
  conn<void, double, double>(dr, "drag-update", [this, dr](double ox, double oy) {
    Side* s = g; double bx, by; gtk_gesture_drag_get_start_point(GTK_GESTURE_DRAG(dr), &bx, &by);
    if (!s->drag) {
      if (!s->pressItem || s->pressItem->kind == Item::NewTab || std::hypot(ox, oy) < 7) return;
      s->drag = s->pressItem; s->dragOffX = bx - s->drag->x.x; s->dragOffY = by + s->scroll.x - s->drag->y.x;
      s->hoverItem = nullptr;
    }
    s->dragX = bx + ox; s->dragY = by + oy;
    // scroll the list when held near an edge
    if (s->dragY < 26) s->scrollTarget -= 14; else if (s->dragY > s->viewH - 26) s->scrollTarget += 14;
    layout(s, false); kick(s);
  });
  conn<void, double, double>(dr, "drag-end", [this](double, double) {
    Side* s = g; if (!s->drag) return;
    Item* d = s->drag; s->drag = nullptr; s->pressItem = nullptr;
    Tab* t = tabById(d->id); if (!t) { layout(s, false); kick(s); return; }
    // find the tab whose slot the item now occupies: the first item (in order) that lies below the dropped position
    double cy = s->dragY - s->dragOffY + d->h.x / 2; double cx = s->dragX;
    std::vector<Item*> flow; for (Item* i : s->items) if (!i->dying && i != d && i->kind != Item::NewTab) flow.push_back(i);
    std::sort(flow.begin(), flow.end(), [](Item* a, Item* b) { return a->kind != b->kind ? a->kind == Item::Pin : (a->ty != b->ty ? a->ty < b->ty : a->tx < b->tx); });
    Tab* before = nullptr;
    for (Item* i : flow) {
      bool after = i->kind == Item::Pin ? (cy < i->ty + i->th && cx < i->tx + i->tw * 0.5) || cy < i->ty : cy < i->ty + i->th * 0.5;
      if (d->kind == Item::Row && i->kind == Item::Pin) after = false;   // a row never lands before a pin unless it is over the pins
      if (d->kind == Item::Row && i->kind == Item::Pin && cy < i->ty + i->th) after = true;
      if (after) { before = tabById(i->id); break; }
    }
    // dropped onto the last pin line: keep order; below everything: to the end of this space's normal tabs
    if (!before && d->kind == Item::Pin) { t->pinned = true; }
    moveTabBefore(t, before);
    if (!before && d->kind == Item::Row) { t->pinned = false; t->space = space; refreshSidebar(); }
    layout(g, false); kick(g);
  });
  gtk_widget_add_controller(da, GTK_EVENT_CONTROLLER(dr));

  // scrolling with a little momentum, and the sideways swipe between spaces
  GtkEventController* sc = gtk_event_controller_scroll_new((GtkEventControllerScrollFlags)(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL));
  conn<gboolean, double, double>(sc, "scroll", [sc](double, double dy) -> gboolean {
    Side* s = g; bool wheel = gtk_event_controller_scroll_get_unit(GTK_EVENT_CONTROLLER_SCROLL(sc)) == GDK_SCROLL_UNIT_WHEEL;
    s->scrollTarget = std::max(0.0, std::min(std::max(0.0, s->contentH - s->viewH), s->scrollTarget + dy * (wheel ? 54 : 1.0)));
    kick(s); return TRUE;
  });
  gtk_widget_add_controller(da, sc);
  installSpaceSwipe(da);

  conn<gboolean, int, int, gboolean, GtkTooltip*>(da, "query-tooltip", [this](int x, int y, gboolean, GtkTooltip* tt) -> gboolean {
    Side* s = g; if (s->drag) return FALSE; Hit h = hit(s, x, y);
    if (h.space >= 0) { auto sp = S_spaces(); if (h.space < (int)sp.size()) { gtk_tooltip_set_text(tt, sp[h.space].first.c_str()); return TRUE; } }
    if (h.space == -1) { gtk_tooltip_set_text(tt, "New space"); return TRUE; }
    if (!h.item || h.item->kind == Item::NewTab) return FALSE;
    Tab* t = tabById(h.item->id); if (!t) return FALSE;
    std::string title = t->title.empty() ? t->url : t->title;
    if (h.close) { gtk_tooltip_set_text(tt, "Close tab"); return TRUE; }
    if (h.audio) { gtk_tooltip_set_text(tt, t->muted ? "Unmute" : "Mute"); return TRUE; }
    gtk_tooltip_set_text(tt, (title + (t->url.empty() ? "" : "\n" + t->url)).c_str()); return TRUE;
  });
  conn<void, int, int>(da, "resize", [](int, int) { layout(g, true); kick(g); });
  return da;
}

void Browser::sideSync() {
  if (!g) return;
  layout(g, !gtk_widget_get_mapped(g->da)); kick(g);
}

void Browser::sideRedraw() { if (g) { g->icons.clear(); gtk_widget_queue_draw(g->da); } }
void Browser::sideInvalidate() { if (g) { gtk_widget_queue_draw(g->da); } }

}  // namespace W
