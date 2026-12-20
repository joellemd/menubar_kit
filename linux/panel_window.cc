#include "panel_window.h"

#include "log.h"

#include <algorithm>

namespace {

// Space between the panel and the edge of the work area (the screen minus
// the top bar and docks).
constexpr int kMargin = 6;

// A focus change within this time after showing comes from the click that
// opened the panel, not from the user leaving it.
constexpr gint64 kShowGraceMicros = 300 * 1000;

// A tray click this soon after the panel closed on focus loss is the click
// that took the focus: it closes the panel and should not reopen it.
constexpr gint64 kReopenGuardMicros = 400 * 1000;

gboolean FocusOutCallback(GtkWidget*, GdkEvent*, gpointer user_data) {
  static_cast<PanelWindow*>(user_data)->OnFocusOut();
  return FALSE;
}

void FirstFrameCallback(gpointer user_data) {
  static_cast<PanelWindow*>(user_data)->OnFirstFrame();
}

gboolean DeleteEventCallback(GtkWidget*, GdkEvent*, gpointer user_data) {
  static_cast<PanelWindow*>(user_data)->OnDeleteEvent();
  // Keep the window (and the engine in it); the panel only hides.
  return TRUE;
}

}  // namespace

PanelWindow::PanelWindow(
    const std::string& entrypoint,
    const std::function<void(FlPluginRegistry*)>& register_plugins,
    VisibilityCallback on_visibility)
    : entrypoint_(entrypoint), on_visibility_(std::move(on_visibility)) {
  window_ = GTK_WINDOW(gtk_window_new(GTK_WINDOW_TOPLEVEL));
  g_object_ref_sink(window_);
  gtk_window_set_decorated(window_, FALSE);
  gtk_window_set_resizable(window_, FALSE);
  gtk_window_set_skip_taskbar_hint(window_, TRUE);
  gtk_window_set_skip_pager_hint(window_, TRUE);
  gtk_window_set_keep_above(window_, TRUE);
  gtk_window_set_type_hint(window_, GDK_WINDOW_TYPE_HINT_UTILITY);
  gtk_window_set_title(window_, "");
  gtk_window_set_default_size(window_, width_, height_);

  // With a compositor, the window is transparent so the panel's rounded
  // corners show. Without one, it gets a plain background.
  GdkScreen* screen = gtk_window_get_screen(window_);
  GdkVisual* visual = gdk_screen_get_rgba_visual(screen);
  bool transparent = visual != nullptr && gdk_screen_is_composited(screen);
  if (transparent) {
    gtk_widget_set_visual(GTK_WIDGET(window_), visual);
    gtk_widget_set_app_paintable(GTK_WIDGET(window_), TRUE);
  }

  g_autoptr(FlDartProject) project = fl_dart_project_new();
  gchar* argument = g_strdup_printf("--menubar-kit-panel=%s",
                                    entrypoint_.c_str());
  char* arguments[] = {argument, nullptr};
  fl_dart_project_set_dart_entrypoint_arguments(project, arguments);
  view_ = fl_view_new(project);
  g_free(argument);

  GdkRGBA background = {0, 0, 0, 0};
  if (!transparent) background = {0.95, 0.95, 0.95, 1};
  fl_view_set_background_color(view_, &background);

  gtk_widget_show(GTK_WIDGET(view_));
  gtk_container_add(GTK_CONTAINER(window_), GTK_WIDGET(view_));

  register_plugins(FL_PLUGIN_REGISTRY(view_));

  g_signal_connect(window_, "focus-out-event", G_CALLBACK(FocusOutCallback),
                   this);
  g_signal_connect(window_, "delete-event", G_CALLBACK(DeleteEventCallback),
                   this);
  g_signal_connect_swapped(view_, "first-frame",
                           G_CALLBACK(FirstFrameCallback), this);
}

PanelWindow::~PanelWindow() {
  g_signal_handlers_disconnect_by_data(window_, this);
  g_signal_handlers_disconnect_by_data(view_, this);
  // Destroying the window destroys the view and shuts its engine down.
  gtk_widget_destroy(GTK_WIDGET(window_));
  g_object_unref(window_);
}

void PanelWindow::Preload() {
  // The view starts its engine when it is realized; realizing does not show
  // anything on screen.
  gtk_widget_realize(GTK_WIDGET(view_));
}

void PanelWindow::OnFirstFrame() {
  MENUBAR_LOG("%s: first frame (show pending: %d)", entrypoint_.c_str(),
              show_pending_);
  has_first_frame_ = true;
  if (show_pending_) {
    show_pending_ = false;
    ShowNow(pending_x_, pending_y_);
  }
}

void PanelWindow::Show(int x, int y) {
  MENUBAR_LOG("%s: show at %d,%d (visible flag %d, mapped %d, first frame %d)",
              entrypoint_.c_str(), x, y,
              gtk_widget_get_visible(GTK_WIDGET(window_)),
              gtk_widget_get_mapped(GTK_WIDGET(window_)), has_first_frame_);
  if (IsVisible()) {
    gtk_window_present(window_);
    return;
  }
  // The desktop can unmap the window behind our back (minimize, close
  // shortcut, workspace switch). Reset it so showing works again.
  if (gtk_widget_get_visible(GTK_WIDGET(window_))) {
    gtk_widget_hide(GTK_WIDGET(window_));
  }
  if (!has_first_frame_) {
    // Start the engine hidden; the window shows with its first frame.
    show_pending_ = true;
    pending_x_ = x;
    pending_y_ = y;
    Preload();
    return;
  }
  ShowNow(x, y);
}

void PanelWindow::ShowNow(int x, int y) {
  gtk_window_resize(window_, width_, height_);
  Place(x, y);
  gtk_widget_show(GTK_WIDGET(window_));
  gtk_window_deiconify(window_);
  gtk_window_present(window_);
  // A view that was hidden keeps no picture: ask for a new one, or the
  // transparent window shows nothing.
  gtk_widget_queue_draw(GTK_WIDGET(view_));
  shown_at_ = g_get_monotonic_time();
  on_visibility_(true);
}

void PanelWindow::Hide() {
  MENUBAR_LOG("%s: hide (mapped %d)", entrypoint_.c_str(), IsVisible());
  show_pending_ = false;
  if (!gtk_widget_get_visible(GTK_WIDGET(window_))) return;
  gtk_widget_hide(GTK_WIDGET(window_));
  on_visibility_(false);
}

bool PanelWindow::IsVisible() const {
  // Visible to the user, not just flagged visible: on screen and not
  // minimized.
  GtkWidget* widget = GTK_WIDGET(window_);
  if (!gtk_widget_get_mapped(widget)) return false;
  GdkWindow* gdk_window = gtk_widget_get_window(widget);
  return gdk_window == nullptr ||
         (gdk_window_get_state(gdk_window) & GDK_WINDOW_STATE_ICONIFIED) == 0;
}

void PanelWindow::SetSize(int width, int height) {
  width_ = width;
  height_ = height;
  gtk_window_resize(window_, width_, height_);
}

bool PanelWindow::JustClosedByFocusLoss() const {
  return closed_by_focus_at_ != 0 &&
         g_get_monotonic_time() - closed_by_focus_at_ < kReopenGuardMicros;
}

void PanelWindow::OnFocusOut() {
  MENUBAR_LOG("%s: focus out after %lld ms", entrypoint_.c_str(),
              static_cast<long long>(
                  (g_get_monotonic_time() - shown_at_) / 1000));
  if (behavior_ == Behavior::kApplicationDefined || !IsVisible()) return;
  if (g_get_monotonic_time() - shown_at_ < kShowGraceMicros) return;
  closed_by_focus_at_ = g_get_monotonic_time();
  Hide();
}

void PanelWindow::OnDeleteEvent() { Hide(); }

void PanelWindow::Place(int x, int y) {
  GdkDisplay* display = gdk_display_get_default();
  if (display == nullptr) return;

  if (x == 0 && y == 0) {
    GdkSeat* seat = gdk_display_get_default_seat(display);
    GdkDevice* pointer = seat ? gdk_seat_get_pointer(seat) : nullptr;
    if (pointer != nullptr) gdk_device_get_position(pointer, nullptr, &x, &y);
  }

  GdkMonitor* monitor = gdk_display_get_monitor_at_point(display, x, y);
  if (monitor == nullptr) return;
  GdkRectangle area;
  gdk_monitor_get_workarea(monitor, &area);

  // Centered under the click, kept inside the work area. A click in the
  // bottom half (a panel at the bottom) opens the window above it instead.
  int left = x - width_ / 2;
  left = std::max(area.x + kMargin,
                  std::min(left, area.x + area.width - width_ - kMargin));
  int top;
  if (y > area.y + area.height / 2) {
    top = area.y + area.height - height_ - kMargin;
  } else {
    top = area.y + kMargin;
  }
  // Ignored on Wayland, where the compositor places windows.
  gtk_window_move(window_, left, top);
}
