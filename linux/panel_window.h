#ifndef MENUBAR_KIT_PANEL_WINDOW_H_
#define MENUBAR_KIT_PANEL_WINDOW_H_

#include <flutter_linux/flutter_linux.h>
#include <gtk/gtk.h>

#include <functional>
#include <string>

// A panel on Linux: a borderless window near the tray icon, holding a Flutter
// view with an engine of its own.
//
// Linux has no popover like macOS. On X11 the window opens right under (or
// above) the icon. On Wayland apps cannot place their own windows, so the
// compositor decides where it goes.
class PanelWindow {
 public:
  enum class Behavior { kTransient, kSemitransient, kApplicationDefined };

  // Called once the window has been shown (true) or hidden (false).
  using VisibilityCallback = std::function<void(bool visible)>;

  // Creates the window and its engine. The engine starts at the app's
  // main(), with `--menubar-kit-panel=<entrypoint>` as an argument so
  // startMenubarPanel() can hand it to the panel's function.
  // `register_plugins` registers plugins on the new view.
  PanelWindow(const std::string& entrypoint,
              const std::function<void(FlPluginRegistry*)>& register_plugins,
              VisibilityCallback on_visibility);
  ~PanelWindow();

  PanelWindow(const PanelWindow&) = delete;
  PanelWindow& operator=(const PanelWindow&) = delete;

  // Starts the engine without showing the window.
  void Preload();

  // Shows the panel near the click at (x, y), in screen coordinates. (0, 0)
  // means the tray did not say, and the pointer position is used.
  void Show(int x, int y);
  void Hide();
  bool IsVisible() const;

  void SetSize(int width, int height);
  void SetBehavior(Behavior behavior) { behavior_ = behavior; }

  // True right after the panel closed because focus moved away. A click on
  // the tray icon takes the focus first, so that click should not reopen it.
  bool JustClosedByFocusLoss() const;

  const std::string& entrypoint() const { return entrypoint_; }

  // GTK signal handlers; public so the C callbacks can reach them.
  void OnFocusOut();
  void OnDeleteEvent();
  void OnFirstFrame();

 private:
  void Place(int x, int y);
  void ShowNow(int x, int y);

  std::string entrypoint_;
  VisibilityCallback on_visibility_;
  GtkWindow* window_ = nullptr;
  FlView* view_ = nullptr;
  int width_ = 360;
  int height_ = 480;
  Behavior behavior_ = Behavior::kTransient;
  gint64 shown_at_ = 0;
  gint64 closed_by_focus_at_ = 0;

  // Like Flutter's own Linux runner, the window is only shown once the view
  // has drawn its first frame. Shown earlier, the view gets no OpenGL
  // context and stays empty.
  bool has_first_frame_ = false;
  bool show_pending_ = false;
  int pending_x_ = 0;
  int pending_y_ = 0;
};

#endif  // MENUBAR_KIT_PANEL_WINDOW_H_
