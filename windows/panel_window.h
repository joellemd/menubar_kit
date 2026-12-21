#ifndef MENUBAR_KIT_PANEL_WINDOW_H_
#define MENUBAR_KIT_PANEL_WINDOW_H_

#include <flutter/flutter_view_controller.h>
#include <flutter/plugin_registry.h>
#include <windows.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace menubar_kit {

// A borderless popup window next to the tray icon, showing a Flutter panel
// that runs in an engine of its own.
class PanelWindow {
 public:
  enum class Behavior { kTransient, kSemitransient, kApplicationDefined };

  using RegisterPlugins = std::function<void(flutter::PluginRegistry*)>;
  using VisibilityCallback = std::function<void(bool visible)>;

  // `entrypoint` is the panel's Dart function, marked
  // @pragma('vm:entry-point') in lib/main.dart.
  PanelWindow(std::string entrypoint, RegisterPlugins register_plugins,
              VisibilityCallback on_visibility);
  ~PanelWindow();

  PanelWindow(const PanelWindow&) = delete;
  PanelWindow& operator=(const PanelWindow&) = delete;

  // Starts the engine without showing the window.
  void Preload();

  // Shows the panel next to `anchor` (the tray icon's rectangle), or next
  // to the mouse pointer when `anchor` is null.
  void Show(const RECT* anchor);
  void Hide();

  bool IsVisible() const { return visible_; }

  // True right after the panel closed because another window took the
  // focus: a click on the tray icon itself does that, and must not reopen
  // the panel it just closed.
  bool JustClosedByFocusLoss() const;

  // Size in logical pixels.
  void SetSize(int width, int height);
  void SetBehavior(Behavior behavior) { behavior_ = behavior; }

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam,
                                  LPARAM lparam);
  LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

  bool EnsureEngine();
  void OnFirstFrame();
  void ShowNow();
  void Place();
  void FitChild();

  std::string entrypoint_;
  RegisterPlugins register_plugins_;
  VisibilityCallback on_visibility_;

  HWND hwnd_ = nullptr;
  std::unique_ptr<flutter::FlutterViewController> controller_;
  int width_ = 360;
  int height_ = 480;
  Behavior behavior_ = Behavior::kTransient;

  bool visible_ = false;
  bool has_first_frame_ = false;
  bool show_pending_ = false;
  bool has_anchor_ = false;
  RECT anchor_ = {};
  ULONGLONG closed_by_focus_at_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace menubar_kit

#endif  // MENUBAR_KIT_PANEL_WINDOW_H_
