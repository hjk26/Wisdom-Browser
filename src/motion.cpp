#include "motion.h"
#include "app.h"
#include <cstring>

namespace W::Motion {
static bool g_ready = false;
static bool g_slow = false;          // governor tripped: no page transitions for the rest of the session
static int g_slowRuns = 0;
static const int kPageMs = 110, kRowMs = 150;

bool full() {
  if (S.on("reduceMotion")) return false;
  gboolean on = TRUE; g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &on, nullptr);
  return on && g_ready;
}
bool heavy() { return full() && !g_slow; }
void apply() { g_object_set(gtk_settings_get_default(), "gtk-enable-animations", !S.on("reduceMotion"), nullptr); }
void markReady() { g_ready = true; }

// ---- governor: watches frame spacing during one page transition
struct Watch { gint64 last = 0; int late = 0, frames = 0; gint64 start = 0; };
static gboolean tick(GtkWidget*, GdkFrameClock* fc, gpointer d) {
  Watch* w = (Watch*)d; gint64 now = gdk_frame_clock_get_frame_time(fc);
  if (!w->start) w->start = now;
  if (w->last && ++w->frames > 2 && now - w->last > 45000) w->late++;      // frames longer than 45 ms = under about 22 fps
  w->last = now;
  if (now - w->start > (gint64)(kPageMs + 90) * 1000) {
    if (getenv("WISDOM_DEBUG")) fprintf(stderr, "motion: transition frames=%d late=%d slowRuns=%d\n", w->frames, w->late, g_slowRuns);
    if (w->late >= 2) { if (++g_slowRuns >= 2 && !g_slow) { g_slow = true; if (B) B->toast("Page animations were turned off to keep things smooth on this computer."); } }
    else if (g_slowRuns > 0 && w->late == 0) g_slowRuns--;
    return G_SOURCE_REMOVE;
  }
  return G_SOURCE_CONTINUE;
}

// Tab switch: the new page fades up (one texture, one pass). Space switch: the stack slides. Nothing runs when idle.
static void clearIn(GtkWidget* w) { gtk_widget_remove_css_class(w, "wz-in"); g_object_unref(w); }
void showPage(GtkWidget* stack, const char* name, int slideDir) {
  GtkStack* s = GTK_STACK(stack);
  const char* cur = gtk_stack_get_visible_child_name(s);
  if (cur && !strcmp(cur, name)) return;
  if (!heavy()) { gtk_stack_set_visible_child_full(s, name, GTK_STACK_TRANSITION_TYPE_NONE); return; }
  GtkWidget* page = gtk_stack_get_child_by_name(s, name);
  if (slideDir != 0) { gtk_stack_set_transition_duration(s, kPageMs + 30); gtk_stack_set_visible_child_full(s, name, slideDir < 0 ? GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT : GTK_STACK_TRANSITION_TYPE_SLIDE_RIGHT); }
  else {
    gtk_stack_set_visible_child_full(s, name, GTK_STACK_TRANSITION_TYPE_NONE);
    if (page) { gtk_widget_add_css_class(page, "wz-in"); g_object_ref(page); g_timeout_add(kPageMs + 40, [](gpointer p) -> gboolean { clearIn((GtkWidget*)p); return G_SOURCE_REMOVE; }, page); }
  }
  gtk_widget_add_tick_callback(stack, tick, new Watch, [](gpointer p) { delete (Watch*)p; });
}

GtkWidget* makeRevealer(GtkWidget* child, bool horizontal) {
  GtkWidget* r = gtk_revealer_new();
  gtk_revealer_set_transition_type(GTK_REVEALER(r), horizontal ? GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT : GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
  gtk_revealer_set_transition_duration(GTK_REVEALER(r), kRowMs);
  gtk_revealer_set_child(GTK_REVEALER(r), child);
  gtk_revealer_set_reveal_child(GTK_REVEALER(r), TRUE);      // shown at once; enter() animates new ones
  return r;
}
void enter(GtkWidget* r) {
  if (!full()) return;
  gtk_revealer_set_reveal_child(GTK_REVEALER(r), FALSE);
  g_object_ref(r);
  g_idle_add([](gpointer p) -> gboolean { GtkWidget* r = (GtkWidget*)p; gtk_revealer_set_reveal_child(GTK_REVEALER(r), TRUE); g_object_unref(r); return G_SOURCE_REMOVE; }, r);
}
struct Leave { GtkWidget* r; std::function<void()> fn; };
void leave(GtkWidget* r, std::function<void()> removeNow) {
  if (!full() || !gtk_widget_get_mapped(r)) { removeNow(); return; }
  gtk_revealer_set_reveal_child(GTK_REVEALER(r), FALSE);
  g_timeout_add(kRowMs + 30, [](gpointer p) -> gboolean { Leave* l = (Leave*)p; l->fn(); delete l; return G_SOURCE_REMOVE; }, new Leave{r, removeNow});
}
}  // namespace W::Motion
