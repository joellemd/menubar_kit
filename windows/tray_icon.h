#ifndef MENUBAR_KIT_TRAY_ICON_H_
#define MENUBAR_KIT_TRAY_ICON_H_

#include <flutter/encodable_value.h>
#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "icon_image.h"

namespace menubar_kit {

// Receives what happens to a tray icon. Called on the platform thread.
class TrayIconDelegate {
 public:
  virtual ~TrayIconDelegate() = default;
  // A left click (or Enter on the focused icon), or a right click. `anchor`
  // is the point the taskbar suggests for a menu or a panel.
  virtual void OnClick(const std::string& item_id, bool right,
                       POINT anchor) = 0;
  virtual void OnMenuSelected(const std::string& item_id,
                              const std::string& entry_id) = 0;
  virtual void OnPaletteChanged(const std::string& item_id,
                                const std::string& palette_id,
                                const std::vector<std::string>& selected) = 0;
  virtual void OnMenuOpened(const std::string& item_id) = 0;
  virtual void OnMenuClosed(const std::string& item_id) = 0;
};

// One icon in the taskbar's notification area, with a native Win32 menu.
class TrayIcon {
 public:
  TrayIcon(std::string id, TrayIconDelegate* delegate);
  ~TrayIcon();

  TrayIcon(const TrayIcon&) = delete;
  TrayIcon& operator=(const TrayIcon&) = delete;

  // Applies a whole item config from the Dart side.
  void Update(const flutter::EncodableValue& config);

  // Opens the menu with its corner at `anchor`. Returns once it closes.
  void ShowMenu(POINT anchor);

  // The icon's rectangle on screen. False when the taskbar cannot say, for
  // example while the icon sits in the hidden icons flyout.
  bool GetIconRect(RECT* rect) const;

  const std::string& left_click() const { return left_click_; }
  const std::string& right_click() const { return right_click_; }

 private:
  struct MenuNode {
    enum class Kind { kRoot, kAction, kSeparator, kHeader, kSubmenu,
                      kPalette, kOption };
    Kind kind = Kind::kRoot;
    std::string entry_id;
    std::string label;
    bool enabled = true;
    bool checked = false;
    IconImage icon;
    std::string shortcut;
    std::vector<int> children;
    int palette = -1;       // For an option: its palette's node index.
    std::string selection;  // For a palette: single, multiple, momentary.
    bool selected = false;  // For an option.
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam,
                                  LPARAM lparam);
  LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

  void BuildModel(const flutter::EncodableValue* entries, int parent);
  int AddNode(MenuNode node, int parent);
  HMENU BuildMenu(int parent, int icon_size, std::vector<HBITMAP>* bitmaps);
  void HandleCommand(int index);

  NOTIFYICONDATAW BaseData() const;
  // Sends the icon and tooltip to the taskbar, adding the icon if needed.
  void Refresh();

  std::string id_;
  TrayIconDelegate* delegate_;
  HWND hwnd_ = nullptr;
  UINT uid_ = 0;
  bool added_ = false;
  HICON hicon_ = nullptr;
  // Set to false when destroyed, so code running inside a menu's modal
  // loop can tell that the icon went away.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  std::string tooltip_;
  IconImage icon_;
  std::string left_click_ = "menu";
  std::string right_click_ = "menu";
  std::vector<MenuNode> nodes_;
  // Changes each time the menu is rebuilt, so a choice made in a menu that
  // was opened before an update is ignored.
  int generation_ = 0;
};

}  // namespace menubar_kit

#endif  // MENUBAR_KIT_TRAY_ICON_H_
