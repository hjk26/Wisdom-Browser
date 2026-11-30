// Small touches that make the browser feel alive, all of them short and all of them off with
// "Reduce animations": a hint pill that teaches a shortcut, a shake for a refused entry, a dot that
// flies to Downloads, and a sideways swipe between spaces.
#include "app.h"
#include "motion.h"
#include <cmath>

namespace W {

void Browser::hint(const std::string& text) {
  if (!pageOverlay || text.empty() || !Motion::full()) return;
  static guint timer = 0;
  if (!hintLbl) {
    hintLbl = gtk_label_new(""); gtk_widget_add_css_class(hintLbl, "wz-hint");
    gtk_widget_set_halign(hintLbl, GTK_ALIGN_CENTER); gtk_widget_set_valign(hintLbl, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(hintLbl, 26); gtk_widget_set_can_target(hintLbl, FALSE); gtk_widget_set_visible(hintLbl, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(pageOverlay), hintLbl);
  }
  if (timer) { g_source_remove(timer); timer = 0; }
  gtk_widget_remove_css_class(hintLbl, "show");
  gtk_label_set_text(GTK_LABEL(hintLbl), text.c_str()); gtk_widget_set_visible(hintLbl, TRUE);
  gtk_widget_add_css_class(hintLbl, "show");
  timer = g_timeout_add(1500, [](gpointer p) -> gboolean { GtkWidget* l = GTK_WIDGET(p); gtk_widget_remove_css_class(l, "show"); gtk_widget_set_visible(l, FALSE); timer = 0; return G_SOURCE_REMOVE; }, hintLbl);
}

void Browser::shake(GtkWidget* w) {
  if (!w || !Motion::full()) return;
  gtk_widget_remove_css_class(w, "wz-shake"); gtk_widget_add_css_class(w, "wz-shake");
  g_timeout_add(520, [](gpointer p) -> gboolean { if (GTK_IS_WIDGET(p)) gtk_widget_remove_css_class(GTK_WIDGET(p), "wz-shake"); return G_SOURCE_REMOVE; }, w);
}

// A dot leaves the middle of the page and goes up to the Downloads button, which then pulses.
void Browser::flyDownload() {
  if (!Motion::full() || !pageOverlay || !btnDl || !gtk_widget_get_mapped(pageOverlay)) return;
  graphene_point_t in = GRAPHENE_POINT_INIT(gtk_widget_get_width(btnDl) / 2.0f, gtk_widget_get_height(btnDl) / 2.0f), to;
  if (!gtk_widget_compute_point(btnDl, pageOverlay, &in, &to)) return;
  struct Fly { GtkWidget* dot; double x0, y0, x1, y1; gint64 t0; GtkWidget* target; GtkWidget* ov; };
  GtkWidget* dot = gtk_image_new_from_icon_name("folder-download-symbolic"); gtk_widget_add_css_class(dot, "wz-fly");
  gtk_image_set_pixel_size(GTK_IMAGE(dot), 16);
  gtk_widget_set_halign(dot, GTK_ALIGN_START); gtk_widget_set_valign(dot, GTK_ALIGN_START); gtk_widget_set_can_target(dot, FALSE);
  double w = gtk_widget_get_width(pageOverlay), h = gtk_widget_get_height(pageOverlay);
  Fly* f = new Fly{dot, w / 2, h * 0.55, (double)to.x, (double)to.y - 40, g_get_monotonic_time(), btnDl, pageOverlay};
  gtk_overlay_add_overlay(GTK_OVERLAY(pageOverlay), dot);
  gtk_widget_add_tick_callback(pageOverlay, [](GtkWidget*, GdkFrameClock*, gpointer p) -> gboolean {
    Fly* f = (Fly*)p; double t = (g_get_monotonic_time() - f->t0) / 600000.0;
    if (t >= 1) {
      gtk_overlay_remove_overlay(GTK_OVERLAY(f->ov), f->dot);
      gtk_widget_add_css_class(f->target, "wz-pulse"); GtkWidget* tg = f->target;
      g_timeout_add(420, [](gpointer q) -> gboolean { gtk_widget_remove_css_class(GTK_WIDGET(q), "wz-pulse"); return G_SOURCE_REMOVE; }, tg);
      delete f; return G_SOURCE_REMOVE;
    }
    double e = t < 0.5 ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2;           // ease in and out
    double x = f->x0 + (f->x1 - f->x0) * e, y = f->y0 + (f->y1 - f->y0) * e - std::sin(M_PI * e) * 60;   // a small arc
    gtk_widget_set_margin_start(f->dot, (int)x - 8); gtk_widget_set_margin_top(f->dot, (int)y - 8);
    gtk_widget_set_opacity(f->dot, t > 0.85 ? (1 - t) / 0.15 : 1);
    return G_SOURCE_CONTINUE;
  }, f, nullptr);
}

// Two fingers sideways over the column go to the next space or the one before, as in Arc and Search.
void Browser::installSpaceSwipe(GtkWidget* w) {
  GtkEventController* sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_HORIZONTAL);
  static double sum = 0; static gint64 rest = 0;
  conn<gboolean, double, double>(sc, "scroll", [this, sc](double dx, double) -> gboolean {
    gint64 now = g_get_monotonic_time(); if (now < rest) return TRUE;
    sum += gtk_event_controller_scroll_get_unit(GTK_EVENT_CONTROLLER_SCROLL(sc)) == GDK_SCROLL_UNIT_WHEEL ? dx * 40 : dx;   // a wheel notch is a whole step
    if (std::fabs(sum) > 70) {
      int n = (int)S.v["spaces"].a.size(); int d = sum > 0 ? 1 : -1; int to = space + d; sum = 0;
      if (to >= 0 && to < n) { rest = now + 450000; switchSpace(to, d); }
    }
    return TRUE;
  });
  conn<void>(sc, "scroll-end", []() { sum = 0; });
  gtk_widget_add_controller(w, sc);
}

}  // namespace W
