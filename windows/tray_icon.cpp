#include "tray_icon.h"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cctype>
#include <variant>

#include "util.h"

namespace menubar_kit {

namespace {

constexpr wchar_t kWindowClass[] = L"MenubarKitTrayWindow";
constexpr UINT kTrayMessage = WM_APP + 1;

// Sent to every top-level window when Explorer restarts: icons must be
// added again.
UINT TaskbarCreatedMessage() {
  static UINT message = RegisterWindowMessageW(L"TaskbarCreated");
  return message;
}

void RegisterWindowClass(WNDPROC proc) {
  static bool registered = false;
  if (registered) return;
  WNDCLASSEXW window_class = {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = proc;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.lpszClassName = kWindowClass;
  RegisterClassExW(&window_class);
  registered = true;
}

// "&" marks a keyboard mnemonic in Win32 menus.
std::wstring MenuLabel(const std::string& label) {
  std::wstring wide = Widen(label);
  std::wstring escaped;
  escaped.reserve(wide.size());
  for (wchar_t c : wide) {
    escaped += c;
    if (c == L'&') escaped += L'&';
  }
  return escaped;
}

// "Ctrl+Shift+K". Shown next to the entry; tray menus have no global
// shortcuts.
std::string DecodeShortcut(const flutter::EncodableValue* shortcut) {
  const std::string* key = LookupString(shortcut, "key");
  if (key == nullptr || key->empty()) return std::string();
  std::string text;
  const flutter::EncodableValue* modifiers = Lookup(shortcut, "modifiers");
  const auto* list =
      modifiers != nullptr ? std::get_if<flutter::EncodableList>(modifiers)
                           : nullptr;
  if (list != nullptr) {
    for (const flutter::EncodableValue& value : *list) {
      const auto* modifier = std::get_if<std::string>(&value);
      if (modifier == nullptr) continue;
      // Command is the main shortcut key on macOS; Ctrl is on Windows.
      if (*modifier == "command" || *modifier == "control") {
        text += "Ctrl+";
      } else if (*modifier == "shift") {
        text += "Shift+";
      } else if (*modifier == "option") {
        text += "Alt+";
      }
    }
  }
  std::string upper = *key;
  if (upper.size() == 1) {
    upper[0] = static_cast<char>(
        std::toupper(static_cast<unsigned char>(upper[0])));
  }
  return text + upper;
}

UINT NextIconId() {
  static UINT next = 1;
  return next++;
}

int IconSize() {
  // The taskbar lives on the primary monitor.
  UINT dpi = DpiForPoint(POINT{0, 0});
  return MulDiv(GetSystemMetrics(SM_CXSMICON), static_cast<int>(dpi), 96);
}

}  // namespace

TrayIcon::TrayIcon(std::string id, TrayIconDelegate* delegate)
    : id_(std::move(id)), delegate_(delegate), uid_(NextIconId()) {
  RegisterWindowClass(WndProc);
  // A hidden top-level window (not a message-only one: those miss the
  // TaskbarCreated broadcast).
  hwnd_ = CreateWindowExW(0, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr,
                          nullptr, GetModuleHandleW(nullptr), this);
  TaskbarCreatedMessage();
}

TrayIcon::~TrayIcon() {
  *alive_ = false;
  if (added_) {
    NOTIFYICONDATAW data = BaseData();
    Shell_NotifyIconW(NIM_DELETE, &data);
  }
  if (hicon_ != nullptr) DestroyIcon(hicon_);
  if (hwnd_ != nullptr) {
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    DestroyWindow(hwnd_);
  }
}

NOTIFYICONDATAW TrayIcon::BaseData() const {
  NOTIFYICONDATAW data = {};
  data.cbSize = sizeof(data);
  data.hWnd = hwnd_;
  data.uID = uid_;
  return data;
}

void TrayIcon::Update(const flutter::EncodableValue& config) {
  std::string label = StringOr(&config, "accessibilityLabel", "");
  tooltip_ = StringOr(&config, "tooltip", label);
  left_click_ = StringOr(&config, "leftClick", "menu");
  right_click_ = StringOr(&config, "rightClick", "menu");
  icon_ = IconImage();
  icon_.Decode(Lookup(&config, "icon"));

  nodes_.clear();
  nodes_.push_back(MenuNode());
  BuildModel(Lookup(&config, "menu"), 0);
  generation_++;

  Refresh();
}

void TrayIcon::Refresh() {
  if (hwnd_ == nullptr) return;
  int size = IconSize();
  HICON icon = icon_.CreateIcon(size, TaskbarTemplateColor());
  if (icon == nullptr) icon = CreateAppIcon(size);

  NOTIFYICONDATAW data = BaseData();
  data.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP;
  data.uCallbackMessage = kTrayMessage;
  data.hIcon = icon;
  std::wstring tip = Widen(tooltip_);
  size_t length = std::min(tip.size(), static_cast<size_t>(
                                           ARRAYSIZE(data.szTip) - 1));
  std::copy(tip.begin(), tip.begin() + static_cast<ptrdiff_t>(length),
            data.szTip);
  data.szTip[length] = L'\0';

  bool ok = added_ && Shell_NotifyIconW(NIM_MODIFY, &data);
  if (!ok) {
    ok = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    if (ok) {
      // Version 4: clicks arrive as NIN_SELECT and WM_CONTEXTMENU, with the
      // anchor point in wparam.
      data.uVersion = NOTIFYICON_VERSION_4;
      Shell_NotifyIconW(NIM_SETVERSION, &data);
    }
    added_ = ok;
    Log("%s: added to the taskbar: %d", id_.c_str(), ok ? 1 : 0);
  }

  if (hicon_ != nullptr) DestroyIcon(hicon_);
  hicon_ = icon;
}

bool TrayIcon::GetIconRect(RECT* rect) const {
  if (!added_) return false;
  NOTIFYICONIDENTIFIER identifier = {};
  identifier.cbSize = sizeof(identifier);
  identifier.hWnd = hwnd_;
  identifier.uID = uid_;
  return SUCCEEDED(Shell_NotifyIconGetRect(&identifier, rect));
}

// --- Menu model ---

int TrayIcon::AddNode(MenuNode node, int parent) {
  int index = static_cast<int>(nodes_.size());
  nodes_.push_back(std::move(node));
  nodes_[static_cast<size_t>(parent)].children.push_back(index);
  return index;
}

void TrayIcon::BuildModel(const flutter::EncodableValue* entries, int parent) {
  const auto* list =
      entries != nullptr ? std::get_if<flutter::EncodableList>(entries)
                         : nullptr;
  if (list == nullptr) return;
  for (const flutter::EncodableValue& entry : *list) {
    if (std::get_if<flutter::EncodableMap>(&entry) == nullptr) continue;
    std::string type = StringOr(&entry, "type", "");

    MenuNode node;
    node.entry_id = StringOr(&entry, "id", "");
    node.label = StringOr(&entry, "title", "");
    node.icon.Decode(Lookup(&entry, "icon"));

    if (type == "separator") {
      node.kind = MenuNode::Kind::kSeparator;
      AddNode(std::move(node), parent);
    } else if (type == "header") {
      // Win32 menus have no section header: a disabled entry reads the same.
      node.kind = MenuNode::Kind::kHeader;
      node.enabled = false;
      AddNode(std::move(node), parent);
    } else if (type == "action") {
      node.kind = MenuNode::Kind::kAction;
      node.enabled = BoolOr(&entry, "enabled", true);
      node.checked = StringOr(&entry, "state", "off") == "on";
      node.shortcut = DecodeShortcut(Lookup(&entry, "shortcut"));
      AddNode(std::move(node), parent);
    } else if (type == "submenu") {
      node.kind = MenuNode::Kind::kSubmenu;
      int index = AddNode(std::move(node), parent);
      BuildModel(Lookup(&entry, "entries"), index);
    } else if (type == "palette") {
      // A row of icons on macOS 14; a submenu of choices here.
      node.kind = MenuNode::Kind::kPalette;
      node.selection = StringOr(&entry, "selection", "single");
      int palette = AddNode(std::move(node), parent);
      const flutter::EncodableValue* options = Lookup(&entry, "options");
      const auto* option_list =
          options != nullptr ? std::get_if<flutter::EncodableList>(options)
                             : nullptr;
      if (option_list == nullptr) continue;
      for (const flutter::EncodableValue& option : *option_list) {
        if (std::get_if<flutter::EncodableMap>(&option) == nullptr) continue;
        MenuNode choice;
        choice.kind = MenuNode::Kind::kOption;
        choice.entry_id = StringOr(&option, "id", "");
        choice.label = StringOr(&option, "title", "");
        choice.icon.Decode(Lookup(&option, "icon"));
        choice.selected = BoolOr(&option, "selected", false);
        choice.palette = palette;
        AddNode(std::move(choice), palette);
      }
    }
  }
}

HMENU TrayIcon::BuildMenu(int parent, int icon_size,
                          std::vector<HBITMAP>* bitmaps) {
  HMENU menu = CreatePopupMenu();
  for (int index : nodes_[static_cast<size_t>(parent)].children) {
    const MenuNode& node = nodes_[static_cast<size_t>(index)];
    if (node.kind == MenuNode::Kind::kSeparator) {
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      continue;
    }

    std::wstring text = MenuLabel(node.label);
    if (!node.shortcut.empty()) text += L"\t" + Widen(node.shortcut);

    MENUITEMINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STRING | MIIM_FTYPE | MIIM_STATE | MIIM_ID;
    info.fType = MFT_STRING;
    info.wID = static_cast<UINT>(index + 1);  // 0 means "nothing chosen".
    info.dwTypeData = &text[0];

    bool checked = false;
    bool enabled = node.enabled;
    if (node.kind == MenuNode::Kind::kAction) {
      checked = node.checked;
    } else if (node.kind == MenuNode::Kind::kOption) {
      const MenuNode& palette = nodes_[static_cast<size_t>(node.palette)];
      checked = node.selected && palette.selection != "momentary";
      if (palette.selection == "single") info.fType |= MFT_RADIOCHECK;
    } else if (node.kind == MenuNode::Kind::kSubmenu ||
               node.kind == MenuNode::Kind::kPalette) {
      info.fMask |= MIIM_SUBMENU;
      info.hSubMenu = BuildMenu(index, icon_size, bitmaps);
    }
    info.fState = (enabled ? MFS_ENABLED : MFS_DISABLED) |
                  (checked ? MFS_CHECKED : MFS_UNCHECKED);

    if (!node.icon.IsEmpty()) {
      // Menus are light: template icons are drawn black.
      HBITMAP bitmap = node.icon.CreateMenuBitmap(icon_size, RGB(0, 0, 0));
      if (bitmap != nullptr) {
        bitmaps->push_back(bitmap);
        info.fMask |= MIIM_BITMAP;
        info.hbmpItem = bitmap;
      }
    }
    InsertMenuItemW(menu, static_cast<UINT>(GetMenuItemCount(menu)), TRUE,
                    &info);
  }
  return menu;
}

void TrayIcon::ShowMenu(POINT anchor) {
  if (hwnd_ == nullptr) return;
  std::shared_ptr<bool> alive = alive_;
  int generation = generation_;
  std::vector<HBITMAP> bitmaps;
  HMENU menu = BuildMenu(0, IconSize(), &bitmaps);

  delegate_->OnMenuOpened(id_);
  // Without this the menu does not close when the user clicks elsewhere.
  SetForegroundWindow(hwnd_);
  UINT flags = TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON |
               TPM_BOTTOMALIGN |
               (GetSystemMetrics(SM_MENUDROPALIGNMENT) != 0 ? TPM_RIGHTALIGN
                                                            : TPM_LEFTALIGN);
  // Runs a modal loop: the app keeps running while the menu is open.
  UINT command = static_cast<UINT>(
      TrackPopupMenuEx(menu, flags, anchor.x, anchor.y, hwnd_, nullptr));
  DestroyMenu(menu);
  for (HBITMAP bitmap : bitmaps) DeleteObject(bitmap);
  if (!*alive) return;

  PostMessageW(hwnd_, WM_NULL, 0, 0);
  delegate_->OnMenuClosed(id_);
  if (!*alive) return;
  if (command != 0 && generation == generation_) {
    HandleCommand(static_cast<int>(command) - 1);
  }
}

void TrayIcon::HandleCommand(int index) {
  if (index <= 0 || index >= static_cast<int>(nodes_.size())) return;
  MenuNode& node = nodes_[static_cast<size_t>(index)];
  Log("%s: menu entry %d chosen", id_.c_str(), index);
  if (node.kind == MenuNode::Kind::kAction && node.enabled) {
    delegate_->OnMenuSelected(id_, node.entry_id);
    return;
  }
  if (node.kind != MenuNode::Kind::kOption) return;
  MenuNode& palette = nodes_[static_cast<size_t>(node.palette)];
  std::vector<std::string> selected;
  if (palette.selection == "momentary") {
    selected.push_back(node.entry_id);
  } else {
    for (int child : palette.children) {
      MenuNode& option = nodes_[static_cast<size_t>(child)];
      if (palette.selection == "single") {
        option.selected = child == index;
      } else if (child == index) {
        option.selected = !option.selected;
      }
      if (option.selected) selected.push_back(option.entry_id);
    }
  }
  delegate_->OnPaletteChanged(id_, palette.entry_id, selected);
}

// --- Window messages ---

LRESULT CALLBACK TrayIcon::WndProc(HWND hwnd, UINT message, WPARAM wparam,
                                   LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto* icon =
      reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (icon != nullptr && icon->hwnd_ == hwnd) {
    return icon->HandleMessage(message, wparam, lparam);
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT TrayIcon::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == kTrayMessage) {
    UINT event = LOWORD(lparam);
    POINT anchor = {GET_X_LPARAM(wparam), GET_Y_LPARAM(wparam)};
    switch (event) {
      case NIN_SELECT:
      case NIN_KEYSELECT:
        delegate_->OnClick(id_, false, anchor);
        break;
      case WM_CONTEXTMENU:
        delegate_->OnClick(id_, true, anchor);
        break;
      default:
        break;
    }
    return 0;
  }
  if (message == TaskbarCreatedMessage()) {
    // Explorer restarted and forgot every icon.
    added_ = false;
    Refresh();
    return 0;
  }
  if (message == WM_SETTINGCHANGE || message == WM_DISPLAYCHANGE) {
    // The taskbar may have turned light or dark, or changed scale.
    Refresh();
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}

}  // namespace menubar_kit
