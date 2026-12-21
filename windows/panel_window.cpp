#include "panel_window.h"

#include <dwmapi.h>
#include <flutter/dart_project.h>
#include <flutter_windows.h>

#include <algorithm>

#include "util.h"

namespace menubar_kit {

namespace {

constexpr wchar_t kWindowClass[] = L"MenubarKitPanelWindow";
constexpr UINT_PTR kFirstFrameTimer = 1;
// Shows a panel that has not drawn yet anyway after this long, so a panel
// can never stay closed for want of a first frame.
constexpr UINT kFirstFrameTimeoutMs = 700;
// A tray click right after the panel lost focus is the click that closed
// it, not a request to reopen it.
constexpr ULONGLONG kFocusLossGraceMs = 400;
// Distance between the panel and the taskbar, in logical pixels.
constexpr int kGap = 12;

// From dwmapi.h on Windows 11 SDKs; spelled out for older SDKs.
constexpr DWORD kWindowCornerPreference = 33;
constexpr int kCornerRound = 2;

void RegisterWindowClass(WNDPROC proc) {
  static bool registered = false;
  if (registered) return;
  WNDCLASSEXW window_class = {};
  window_class.cbSize = sizeof(window_class);
  window_class.style = CS_DROPSHADOW;
  window_class.lpfnWndProc = proc;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.lpszClassName = kWindowClass;
  RegisterClassExW(&window_class);
  registered = true;
}

}  // namespace

PanelWindow::PanelWindow(std::string entrypoint,
                         RegisterPlugins register_plugins,
                         VisibilityCallback on_visibility)
    : entrypoint_(std::move(entrypoint)),
      register_plugins_(std::move(register_plugins)),
      on_visibility_(std::move(on_visibility)) {}

PanelWindow::~PanelWindow() {
  *alive_ = false;
  // The engine's view is a child of the popup: shut the engine down first.
  controller_.reset();
  if (hwnd_ != nullptr) {
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    DestroyWindow(hwnd_);
  }
}

bool PanelWindow::EnsureEngine() {
  if (controller_ != nullptr) return true;

  if (hwnd_ == nullptr) {
    RegisterWindowClass(WndProc);
    UINT dpi = DpiForPoint(POINT{0, 0});
    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kWindowClass, L"", WS_POPUP, 0, 0,
        MulDiv(width_, static_cast<int>(dpi), 96),
        MulDiv(height_, static_cast<int>(dpi), 96), nullptr, nullptr,
        GetModuleHandleW(nullptr), this);
    if (hwnd_ == nullptr) return false;
    // Rounded corners on Windows 11; ignored on Windows 10.
    DwmSetWindowAttribute(hwnd_, kWindowCornerPreference, &kCornerRound,
                          sizeof(kCornerRound));
  }

  RECT client = {};
  GetClientRect(hwnd_, &client);
  flutter::DartProject project(L"data");
  project.set_dart_entrypoint(entrypoint_);
  controller_ = std::make_unique<flutter::FlutterViewController>(
      client.right - client.left, client.bottom - client.top, project);
  if (controller_->engine() == nullptr || controller_->view() == nullptr) {
    Log("could not start the engine for panel %s", entrypoint_.c_str());
    controller_.reset();
    return false;
  }
  register_plugins_(controller_->engine());

  HWND child = controller_->view()->GetNativeWindow();
  SetParent(child, hwnd_);
  FitChild();

  std::shared_ptr<bool> alive = alive_;
  controller_->engine()->SetNextFrameCallback([this, alive]() {
    if (*alive) OnFirstFrame();
  });
  Log("panel %s: engine started", entrypoint_.c_str());
  return true;
}

void PanelWindow::Preload() { EnsureEngine(); }

void PanelWindow::OnFirstFrame() {
  Log("panel %s: first frame", entrypoint_.c_str());
  has_first_frame_ = true;
  if (show_pending_) ShowNow();
}

void PanelWindow::Show(const RECT* anchor) {
  if (!EnsureEngine()) return;
  has_anchor_ = anchor != nullptr;
  if (anchor != nullptr) anchor_ = *anchor;

  if (visible_) {
    Place();
    SetForegroundWindow(hwnd_);
    return;
  }
  if (!has_first_frame_) {
    // Wait for the panel to draw, so it never flashes empty.
    show_pending_ = true;
    SetTimer(hwnd_, kFirstFrameTimer, kFirstFrameTimeoutMs, nullptr);
    return;
  }
  ShowNow();
}

void PanelWindow::ShowNow() {
  KillTimer(hwnd_, kFirstFrameTimer);
  show_pending_ = false;
  Place();
  ShowWindow(hwnd_, SW_SHOW);
  // Taking the focus is what lets a click elsewhere close the panel.
  SetForegroundWindow(hwnd_);
  if (controller_ != nullptr) {
    SetFocus(controller_->view()->GetNativeWindow());
    controller_->ForceRedraw();
  }
  Log("panel %s: shown", entrypoint_.c_str());
  if (!visible_) {
    visible_ = true;
    on_visibility_(true);
  }
}

void PanelWindow::Hide() {
  show_pending_ = false;
  if (hwnd_ != nullptr) KillTimer(hwnd_, kFirstFrameTimer);
  if (!visible_) return;
  visible_ = false;
  ShowWindow(hwnd_, SW_HIDE);
  Log("panel %s: hidden", entrypoint_.c_str());
  on_visibility_(false);
}

bool PanelWindow::JustClosedByFocusLoss() const {
  return closed_by_focus_at_ != 0 &&
         GetTickCount64() - closed_by_focus_at_ < kFocusLossGraceMs;
}

void PanelWindow::SetSize(int width, int height) {
  width_ = width;
  height_ = height;
  if (visible_) Place();
}

void PanelWindow::Place() {
  RECT anchor = anchor_;
  if (!has_anchor_) {
    POINT cursor = {};
    GetCursorPos(&cursor);
    anchor = RECT{cursor.x, cursor.y, cursor.x, cursor.y};
  }
  HMONITOR monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info = {};
  info.cbSize = sizeof(info);
  GetMonitorInfoW(monitor, &info);
  UINT monitor_dpi = FlutterDesktopGetDpiForMonitor(monitor);
  int dpi = static_cast<int>(monitor_dpi != 0 ? monitor_dpi : 96);

  int width = MulDiv(width_, dpi, 96);
  int height = MulDiv(height_, dpi, 96);
  int gap = MulDiv(kGap, dpi, 96);
  const RECT& work = info.rcWork;
  const RECT& screen = info.rcMonitor;
  int center_x = (anchor.left + anchor.right) / 2;
  int center_y = (anchor.top + anchor.bottom) / 2;

  // Open from whichever edge the taskbar is on.
  int x = center_x - width / 2;
  int y = 0;
  if (work.bottom < screen.bottom) {
    y = work.bottom - height - gap;
  } else if (work.top > screen.top) {
    y = work.top + gap;
  } else if (work.left > screen.left) {
    x = work.left + gap;
    y = center_y - height / 2;
  } else if (work.right < screen.right) {
    x = work.right - width - gap;
    y = center_y - height / 2;
  } else {
    // An auto-hiding taskbar: open above or below the anchor.
    bool lower_half = center_y > (screen.top + screen.bottom) / 2;
    y = lower_half ? anchor.top - height - gap : anchor.bottom + gap;
  }
  x = std::max(static_cast<int>(work.left) + gap,
               std::min(x, static_cast<int>(work.right) - width - gap));
  y = std::max(static_cast<int>(work.top) + gap,
               std::min(y, static_cast<int>(work.bottom) - height - gap));

  SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
}

void PanelWindow::FitChild() {
  if (controller_ == nullptr || hwnd_ == nullptr) return;
  RECT client = {};
  GetClientRect(hwnd_, &client);
  MoveWindow(controller_->view()->GetNativeWindow(), 0, 0,
             client.right - client.left, client.bottom - client.top, TRUE);
}

LRESULT CALLBACK PanelWindow::WndProc(HWND hwnd, UINT message, WPARAM wparam,
                                      LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto* panel =
      reinterpret_cast<PanelWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (panel != nullptr && panel->hwnd_ == hwnd) {
    return panel->HandleMessage(message, wparam, lparam);
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT PanelWindow::HandleMessage(UINT message, WPARAM wparam,
                                   LPARAM lparam) {
  if (controller_ != nullptr) {
    // Font, theme and scale changes for the panel's engine.
    std::optional<LRESULT> result =
        controller_->HandleTopLevelWindowProc(hwnd_, message, wparam, lparam);
    if (result) return *result;
  }

  switch (message) {
    case WM_SIZE:
      FitChild();
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(wparam) == WA_INACTIVE && visible_ &&
          behavior_ != Behavior::kApplicationDefined) {
        closed_by_focus_at_ = GetTickCount64();
        Hide();
      }
      return 0;
    case WM_SETFOCUS:
      if (controller_ != nullptr) {
        SetFocus(controller_->view()->GetNativeWindow());
      }
      return 0;
    case WM_CLOSE:
      Hide();
      return 0;
    case WM_TIMER:
      if (wparam == kFirstFrameTimer) {
        KillTimer(hwnd_, kFirstFrameTimer);
        if (show_pending_) {
          Log("panel %s: no first frame yet, showing anyway",
              entrypoint_.c_str());
          ShowNow();
        }
        return 0;
      }
      break;
    case WM_DPICHANGED:
      // Moved to a monitor with another scale: size it for that monitor.
      if (visible_) Place();
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}

}  // namespace menubar_kit
