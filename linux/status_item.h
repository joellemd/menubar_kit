#ifndef MENUBAR_KIT_STATUS_ITEM_H_
#define MENUBAR_KIT_STATUS_ITEM_H_

#include <flutter_linux/flutter_linux.h>
#include <gio/gio.h>

#include <string>
#include <vector>

#include "icons.h"

// Receives what happens to a status item. Called on the main thread.
class StatusItemDelegate {
 public:
  virtual ~StatusItemDelegate() = default;
  // A left (or middle) click, with the click position in screen
  // coordinates. Some trays send 0, 0.
  virtual void OnActivate(const std::string& item_id, int x, int y) = 0;
  // The menu entry that opens the item's panel was chosen.
  virtual void OnOpenPanel(const std::string& item_id) = 0;
  // A right click on an item the tray does not show a menu for.
  virtual void OnContextMenu(const std::string& item_id, int x, int y) = 0;
  virtual void OnMenuSelected(const std::string& item_id,
                              const std::string& entry_id) = 0;
  virtual void OnPaletteChanged(const std::string& item_id,
                                const std::string& palette_id,
                                const std::vector<std::string>& selected) = 0;
  virtual void OnMenuOpened(const std::string& item_id) = 0;
  virtual void OnMenuClosed(const std::string& item_id) = 0;
};

// One tray icon, published over D-Bus as a StatusNotifierItem with a
// com.canonical.dbusmenu menu: what GNOME (with the AppIndicator extension
// that Ubuntu ships), KDE Plasma, Cinnamon, XFCE and others show.
//
// Each item has a D-Bus connection of its own, so each can own its own
// org.kde.StatusNotifierItem-PID-N name and export the standard object paths.
class StatusItem {
 public:
  StatusItem(std::string id, StatusItemDelegate* delegate);
  ~StatusItem();

  StatusItem(const StatusItem&) = delete;
  StatusItem& operator=(const StatusItem&) = delete;

  // Connects to the session bus and publishes the item. Returns false, with
  // `error` set, when there is no session bus.
  bool Start(GError** error);

  // Applies a whole item config from the Dart side.
  void Update(FlValue* config);

  const std::string& left_click() const { return left_click_; }
  const std::string& right_click() const { return right_click_; }

  // D-Bus entry points; public so the static trampolines can reach them.
  void HandleItemCall(const gchar* method, GVariant* parameters,
                      GDBusMethodInvocation* invocation);
  GVariant* GetItemProperty(const gchar* name);
  void HandleMenuCall(const gchar* method, GVariant* parameters,
                      GDBusMethodInvocation* invocation);
  GVariant* GetMenuProperty(const gchar* name);
  void OnNameAcquired();
  void OnWatcherAppeared(const gchar* name);

 private:
  struct MenuNode {
    enum class Kind { kRoot, kAction, kSeparator, kHeader, kSubmenu,
                      kPalette, kOption };
    Kind kind = Kind::kRoot;
    int id = 0;
    std::string entry_id;  // Dart id of an action, submenu or palette option.
    std::string label;
    bool enabled = true;
    bool checked = false;
    IconImage icon;
    std::vector<std::string> shortcut;
    std::vector<int> children;
    // Palettes and their options.
    int palette = -1;           // For an option: its palette's node id.
    std::string selection;      // For a palette: single, multiple, momentary.
    bool selected = false;      // For an option.
  };

  void BuildMenu(FlValue* entries, int parent);
  int AddNode(MenuNode node, int parent);
  GVariant* NodeProperties(const MenuNode& node);
  GVariant* NodeLayout(int id, int depth);
  void HandleMenuEvent(int id, const gchar* event_id);
  void EmitItemSignal(const gchar* name, GVariant* parameters);
  void EmitLayoutUpdated(int parent);
  void RegisterWithWatcher();

  std::string id_;
  StatusItemDelegate* delegate_;

  GDBusConnection* connection_ = nullptr;
  std::string bus_name_;
  guint owner_id_ = 0;
  guint item_registration_ = 0;
  guint menu_registration_ = 0;
  guint watch_kde_ = 0;
  guint watch_freedesktop_ = 0;
  bool name_acquired_ = false;
  std::string watcher_name_;

  std::string label_;
  std::string title_;
  std::string tooltip_;
  IconImage icon_;
  std::string left_click_ = "menu";
  std::string right_click_ = "menu";

  std::vector<MenuNode> nodes_;
  int open_panel_node_ = -1;
  guint32 revision_ = 0;
};

#endif  // MENUBAR_KIT_STATUS_ITEM_H_
