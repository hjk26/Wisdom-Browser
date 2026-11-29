// Wisdom motion: small, cheap animations.
// Rules: only opacity/transform/revealer animations; nothing runs when idle; every motion is short and
// interruptible; a governor drops the heavy ones if frames come late (slow GPU or software rendering).
#pragma once
#include <gtk/gtk.h>
#include <functional>

namespace W::Motion {
bool full();                         // animations allowed at all (user setting + system setting)
bool heavy();                        // web-content transitions allowed (cross-fades of page textures)
void apply();                        // call when settings change: syncs gtk-enable-animations
void markReady();                    // end of start-up: from now on motion plays
// Show a page in the tab stack with the right transition (cross-fade / slide), watched by the governor.
void showPage(GtkWidget* stack, const char* name, int slideDir);   // slideDir: 0 fade, -1 slide left, +1 slide right
// A revealer-wrapped row: enter after it is added, collapse before it is removed.
GtkWidget* makeRevealer(GtkWidget* child, bool horizontal);
void enter(GtkWidget* revealer);
void leave(GtkWidget* revealer, std::function<void()> removeNow);   // removeNow is called after the motion (or at once)
}
