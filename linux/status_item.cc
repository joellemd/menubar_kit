#include "status_item.h"

#include "log.h"

#include <unistd.h>

#include <cstring>

namespace {

constexpr char kItemPath[] = "/StatusNotifierItem";
constexpr char kMenuPath[] = "/MenuBar";
constexpr char kItemInterface[] = "org.kde.StatusNotifierItem";
constexpr char kMenuInterface[] = "com.canonical.dbusmenu";

// Tray icons are drawn in white: the panels of GNOME (Ubuntu), Cinnamon and
// most others are dark.
constexpr guint32 kTrayTemplateColor = 0xffffff;

constexpr char kItemXml[] = R"XML(
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="WindowId" type="i" access="read"/>
    <property name="IconThemePath" type="s" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconPixmap" type="a(iiay)" access="read"/>
    <property name="OverlayIconName" type="s" access="read"/>
    <property name="OverlayIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionIconName" type="s" access="read"/>
    <property name="AttentionIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionMovieName" type="s" access="read"/>
    <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
    <property name="XAyatanaLabel" type="s" access="read"/>
    <property name="XAyatanaLabelGuide" type="s" access="read"/>
    <property name="XAyatanaOrderingIndex" type="u" access="read"/>
    <method name="ContextMenu">
      <arg name="x" type="i" direction="in"/>
      <arg name="y" type="i" direction="in"/>
    </method>
    <method name="Activate">
      <arg name="x" type="i" direction="in"/>
      <arg name="y" type="i" direction="in"/>
    </method>
    <method name="SecondaryActivate">
      <arg name="x" type="i" direction="in"/>
      <arg name="y" type="i" direction="in"/>
    </method>
    <method name="Scroll">
      <arg name="delta" type="i" direction="in"/>
      <arg name="orientation" type="s" direction="in"/>
    </method>
    <method name="ProvideXdgActivationToken">
      <arg name="token" type="s" direction="in"/>
    </method>
    <signal name="NewTitle"/>
    <signal name="NewIcon"/>
    <signal name="NewAttentionIcon"/>
    <signal name="NewOverlayIcon"/>
    <signal name="NewToolTip"/>
    <signal name="NewStatus"><arg name="status" type="s"/></signal>
    <signal name="XAyatanaNewLabel">
      <arg name="label" type="s"/>
      <arg name="guide" type="s"/>
    </signal>
  </interface>
</node>)XML";

constexpr char kMenuXml[] = R"XML(
<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="TextDirection" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconThemePath" type="as" access="read"/>
    <method name="GetLayout">
      <arg type="i" name="parentId" direction="in"/>
      <arg type="i" name="recursionDepth" direction="in"/>
      <arg type="as" name="propertyNames" direction="in"/>
      <arg type="u" name="revision" direction="out"/>
      <arg type="(ia{sv}av)" name="layout" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg type="ai" name="ids" direction="in"/>
      <arg type="as" name="propertyNames" direction="in"/>
      <arg type="a(ia{sv})" name="properties" direction="out"/>
    </method>
    <method name="GetProperty">
      <arg type="i" name="id" direction="in"/>
      <arg type="s" name="name" direction="in"/>
      <arg type="v" name="value" direction="out"/>
    </method>
    <method name="Event">
      <arg type="i" name="id" direction="in"/>
      <arg type="s" name="eventId" direction="in"/>
      <arg type="v" name="data" direction="in"/>
      <arg type="u" name="timestamp" direction="in"/>
    </method>
    <method name="EventGroup">
      <arg type="a(isvu)" name="events" direction="in"/>
      <arg type="ai" name="idErrors" direction="out"/>
    </method>
    <method name="AboutToShow">
      <arg type="i" name="id" direction="in"/>
      <arg type="b" name="needUpdate" direction="out"/>
    </method>
    <method name="AboutToShowGroup">
      <arg type="ai" name="ids" direction="in"/>
      <arg type="ai" name="updatesNeeded" direction="out"/>
      <arg type="ai" name="idErrors" direction="out"/>
    </method>
    <signal name="ItemsPropertiesUpdated">
      <arg type="a(ia{sv})" name="updatedProps"/>
      <arg type="a(ias)" name="removedProps"/>
    </signal>
    <signal name="LayoutUpdated">
      <arg type="u" name="revision"/>
      <arg type="i" name="parent"/>
    </signal>
    <signal name="ItemActivationRequested">
      <arg type="i" name="id"/>
      <arg type="u" name="timestamp"/>
    </signal>
  </interface>
</node>)XML";

GDBusInterfaceInfo* ItemInterfaceInfo() {
  static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kItemXml, nullptr);
  return info->interfaces[0];
}

GDBusInterfaceInfo* MenuInterfaceInfo() {
  static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kMenuXml, nullptr);
  return info->interfaces[0];
}

int next_item_number = 0;

// D-Bus trampolines.

void ItemMethodCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                    const gchar* method, GVariant* parameters,
                    GDBusMethodInvocation* invocation, gpointer user_data) {
  static_cast<StatusItem*>(user_data)->HandleItemCall(method, parameters,
                                                      invocation);
}

GVariant* ItemGetProperty(GDBusConnection*, const gchar*, const gchar*,
                          const gchar*, const gchar* name, GError**,
                          gpointer user_data) {
  return static_cast<StatusItem*>(user_data)->GetItemProperty(name);
}

void MenuMethodCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                    const gchar* method, GVariant* parameters,
                    GDBusMethodInvocation* invocation, gpointer user_data) {
  static_cast<StatusItem*>(user_data)->HandleMenuCall(method, parameters,
                                                      invocation);
}

GVariant* MenuGetProperty(GDBusConnection*, const gchar*, const gchar*,
                          const gchar*, const gchar* name, GError**,
                          gpointer user_data) {
  return static_cast<StatusItem*>(user_data)->GetMenuProperty(name);
}

const GDBusInterfaceVTable kItemVTable = {ItemMethodCall, ItemGetProperty,
                                          nullptr, {nullptr}};
const GDBusInterfaceVTable kMenuVTable = {MenuMethodCall, MenuGetProperty,
                                          nullptr, {nullptr}};

void NameAcquired(GDBusConnection*, const gchar*, gpointer user_data) {
  static_cast<StatusItem*>(user_data)->OnNameAcquired();
}

void WatcherAppeared(GDBusConnection*, const gchar* name, const gchar*,
                     gpointer user_data) {
  static_cast<StatusItem*>(user_data)->OnWatcherAppeared(name);
}

// FlValue helpers.

const char* LookupString(FlValue* map, const char* key) {
  FlValue* value = fl_value_lookup_string(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_STRING) {
    return nullptr;
  }
  return fl_value_get_string(value);
}

std::string StringOr(FlValue* map, const char* key, const char* fallback) {
  const char* value = LookupString(map, key);
  return value != nullptr ? value : fallback;
}

bool BoolOr(FlValue* map, const char* key, bool fallback) {
  FlValue* value = fl_value_lookup_string(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_BOOL) {
    return fallback;
  }
  return fl_value_get_bool(value);
}

// "_" marks a mnemonic in dbusmenu labels; a literal one is written "__".
std::string EscapeLabel(const std::string& label) {
  std::string escaped;
  for (char c : label) {
    escaped += c;
    if (c == '_') escaped += '_';
  }
  return escaped;
}

std::vector<std::string> DecodeShortcut(FlValue* shortcut) {
  std::vector<std::string> keys;
  if (shortcut == nullptr || fl_value_get_type(shortcut) != FL_VALUE_TYPE_MAP) {
    return keys;
  }
  const char* key = LookupString(shortcut, "key");
  if (key == nullptr) return keys;
  FlValue* modifiers = fl_value_lookup_string(shortcut, "modifiers");
  if (modifiers != nullptr &&
      fl_value_get_type(modifiers) == FL_VALUE_TYPE_LIST) {
    for (size_t i = 0; i < fl_value_get_length(modifiers); i++) {
      FlValue* name = fl_value_get_list_value(modifiers, i);
      if (fl_value_get_type(name) != FL_VALUE_TYPE_STRING) continue;
      const char* modifier = fl_value_get_string(name);
      // Command is the main shortcut key on macOS; Control is on Linux.
      if (strcmp(modifier, "command") == 0 ||
          strcmp(modifier, "control") == 0) {
        keys.push_back("Control");
      } else if (strcmp(modifier, "shift") == 0) {
        keys.push_back("Shift");
      } else if (strcmp(modifier, "option") == 0) {
        keys.push_back("Alt");
      }
    }
  }
  keys.push_back(key);
  return keys;
}

}  // namespace

StatusItem::StatusItem(std::string id, StatusItemDelegate* delegate)
    : id_(std::move(id)), delegate_(delegate) {
  nodes_.push_back(MenuNode());
}

StatusItem::~StatusItem() {
  if (watch_kde_ != 0) g_bus_unwatch_name(watch_kde_);
  if (watch_freedesktop_ != 0) g_bus_unwatch_name(watch_freedesktop_);
  if (owner_id_ != 0) g_bus_unown_name(owner_id_);
  if (connection_ != nullptr) {
    if (item_registration_ != 0) {
      g_dbus_connection_unregister_object(connection_, item_registration_);
    }
    if (menu_registration_ != 0) {
      g_dbus_connection_unregister_object(connection_, menu_registration_);
    }
    // Closing the connection drops the bus name, which tells the tray to
    // remove the icon.
    g_dbus_connection_close(connection_, nullptr, nullptr, nullptr);
    g_object_unref(connection_);
  }
}

bool StatusItem::Start(GError** error) {
  gchar* address =
      g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, error);
  if (address == nullptr) return false;
  connection_ = g_dbus_connection_new_for_address_sync(
      address,
      static_cast<GDBusConnectionFlags>(
          G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
      nullptr, nullptr, error);
  g_free(address);
  if (connection_ == nullptr) return false;
  g_dbus_connection_set_exit_on_close(connection_, FALSE);

  item_registration_ = g_dbus_connection_register_object(
      connection_, kItemPath, ItemInterfaceInfo(), &kItemVTable, this, nullptr,
      error);
  if (item_registration_ == 0) return false;
  menu_registration_ = g_dbus_connection_register_object(
      connection_, kMenuPath, MenuInterfaceInfo(), &kMenuVTable, this, nullptr,
      error);
  if (menu_registration_ == 0) return false;

  gchar* name = g_strdup_printf("org.kde.StatusNotifierItem-%d-%d",
                                static_cast<int>(getpid()),
                                ++next_item_number);
  bus_name_ = name;
  g_free(name);
  owner_id_ = g_bus_own_name_on_connection(connection_, bus_name_.c_str(),
                                           G_BUS_NAME_OWNER_FLAGS_NONE,
                                           NameAcquired, nullptr, this,
                                           nullptr);

  // KDE and the GNOME AppIndicator extension use the KDE name; a few newer
  // hosts also offer the freedesktop one.
  watch_kde_ = g_bus_watch_name_on_connection(
      connection_, "org.kde.StatusNotifierWatcher", G_BUS_NAME_WATCHER_FLAGS_NONE,
      WatcherAppeared, nullptr, this, nullptr);
  watch_freedesktop_ = g_bus_watch_name_on_connection(
      connection_, "org.freedesktop.StatusNotifierWatcher",
      G_BUS_NAME_WATCHER_FLAGS_NONE, WatcherAppeared, nullptr, this, nullptr);
  return true;
}

void StatusItem::OnNameAcquired() {
  name_acquired_ = true;
  RegisterWithWatcher();
}

void StatusItem::OnWatcherAppeared(const gchar* name) {
  watcher_name_ = name;
  RegisterWithWatcher();
}

void StatusItem::RegisterWithWatcher() {
  if (!name_acquired_ || watcher_name_.empty()) return;
  // The watcher re-reads every property after registering, and again
  // whenever it restarts (for example after a GNOME Shell restart).
  g_dbus_connection_call(connection_, watcher_name_.c_str(),
                         "/StatusNotifierWatcher", watcher_name_.c_str(),
                         "RegisterStatusNotifierItem",
                         g_variant_new("(s)", bus_name_.c_str()), nullptr,
                         G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr, nullptr);
}

void StatusItem::Update(FlValue* config) {
  std::string old_title = title_;
  label_ = StringOr(config, "accessibilityLabel", "");
  title_ = StringOr(config, "title", "");
  tooltip_ = StringOr(config, "tooltip", label_.c_str());
  left_click_ = StringOr(config, "leftClick", "menu");
  right_click_ = StringOr(config, "rightClick", "menu");

  icon_ = IconImage();
  icon_.Decode(fl_value_lookup_string(config, "icon"));

  nodes_.clear();
  nodes_.push_back(MenuNode());
  open_panel_node_ = -1;

  // Ubuntu's tray opens the menu on every click and never calls Activate,
  // so a panel item gets a menu entry that opens the panel.
  FlValue* panel = fl_value_lookup_string(config, "panel");
  const char* open_title =
      panel != nullptr && fl_value_get_type(panel) == FL_VALUE_TYPE_MAP
          ? LookupString(panel, "linuxMenuTitle")
          : nullptr;
  if (open_title != nullptr && left_click_ == "panel") {
    MenuNode open;
    open.kind = MenuNode::Kind::kAction;
    open.label = open_title;
    open_panel_node_ = AddNode(std::move(open), 0);
  }

  FlValue* menu = fl_value_lookup_string(config, "menu");
  if (menu != nullptr && fl_value_get_type(menu) == FL_VALUE_TYPE_LIST) {
    if (open_panel_node_ != -1 && fl_value_get_length(menu) > 0) {
      MenuNode separator;
      separator.kind = MenuNode::Kind::kSeparator;
      AddNode(std::move(separator), 0);
    }
    BuildMenu(menu, 0);
  }

  if (connection_ == nullptr) return;
  EmitItemSignal("NewIcon", nullptr);
  EmitItemSignal("NewTitle", nullptr);
  EmitItemSignal("NewToolTip", nullptr);
  if (title_ != old_title) {
    EmitItemSignal("XAyatanaNewLabel",
                   g_variant_new("(ss)", title_.c_str(), ""));
  }
  EmitLayoutUpdated(0);
}

// --- Menu model ---

int StatusItem::AddNode(MenuNode node, int parent) {
  node.id = static_cast<int>(nodes_.size());
  nodes_.push_back(std::move(node));
  nodes_[parent].children.push_back(nodes_.back().id);
  return nodes_.back().id;
}

void StatusItem::BuildMenu(FlValue* entries, int parent) {
  for (size_t i = 0; i < fl_value_get_length(entries); i++) {
    FlValue* entry = fl_value_get_list_value(entries, i);
    if (fl_value_get_type(entry) != FL_VALUE_TYPE_MAP) continue;
    std::string type = StringOr(entry, "type", "");

    MenuNode node;
    node.entry_id = StringOr(entry, "id", "");
    node.label = StringOr(entry, "title", "");
    node.icon.Decode(fl_value_lookup_string(entry, "icon"));

    if (type == "separator") {
      node.kind = MenuNode::Kind::kSeparator;
      AddNode(std::move(node), parent);
    } else if (type == "header") {
      // No native section header in dbusmenu: a disabled item reads the same.
      node.kind = MenuNode::Kind::kHeader;
      node.enabled = false;
      AddNode(std::move(node), parent);
    } else if (type == "action") {
      node.kind = MenuNode::Kind::kAction;
      node.enabled = BoolOr(entry, "enabled", true);
      node.checked = StringOr(entry, "state", "off") == "on";
      node.shortcut = DecodeShortcut(fl_value_lookup_string(entry, "shortcut"));
      AddNode(std::move(node), parent);
    } else if (type == "submenu") {
      node.kind = MenuNode::Kind::kSubmenu;
      int id = AddNode(std::move(node), parent);
      FlValue* children = fl_value_lookup_string(entry, "entries");
      if (children != nullptr &&
          fl_value_get_type(children) == FL_VALUE_TYPE_LIST) {
        BuildMenu(children, id);
      }
    } else if (type == "palette") {
      // A palette is a row of icons on macOS 14; here it is a submenu of
      // choices, like on older macOS.
      node.kind = MenuNode::Kind::kPalette;
      node.selection = StringOr(entry, "selection", "single");
      int palette = AddNode(std::move(node), parent);
      FlValue* options = fl_value_lookup_string(entry, "options");
      if (options == nullptr || fl_value_get_type(options) != FL_VALUE_TYPE_LIST) {
        continue;
      }
      for (size_t j = 0; j < fl_value_get_length(options); j++) {
        FlValue* option = fl_value_get_list_value(options, j);
        if (fl_value_get_type(option) != FL_VALUE_TYPE_MAP) continue;
        MenuNode choice;
        choice.kind = MenuNode::Kind::kOption;
        choice.entry_id = StringOr(option, "id", "");
        choice.label = StringOr(option, "title", "");
        choice.icon.Decode(fl_value_lookup_string(option, "icon"));
        choice.selected = BoolOr(option, "selected", false);
        choice.palette = palette;
        AddNode(std::move(choice), palette);
      }
    }
  }
}

GVariant* StatusItem::NodeProperties(const MenuNode& node) {
  GVariantBuilder props;
  g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));

  if (node.kind == MenuNode::Kind::kRoot) {
    g_variant_builder_add(&props, "{sv}", "children-display",
                          g_variant_new_string("submenu"));
    return g_variant_builder_end(&props);
  }
  if (node.kind == MenuNode::Kind::kSeparator) {
    g_variant_builder_add(&props, "{sv}", "type",
                          g_variant_new_string("separator"));
    return g_variant_builder_end(&props);
  }

  g_variant_builder_add(&props, "{sv}", "label",
                        g_variant_new_string(EscapeLabel(node.label).c_str()));
  g_variant_builder_add(&props, "{sv}", "enabled",
                        g_variant_new_boolean(node.enabled));
  g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));

  if (!node.icon.theme_name().empty()) {
    g_variant_builder_add(&props, "{sv}", "icon-name",
                          g_variant_new_string(node.icon.theme_name().c_str()));
  } else if (!node.icon.IsEmpty()) {
    GBytes* png = node.icon.ToPng(16, MenuTemplateColor());
    if (png != nullptr) {
      g_variant_builder_add(
          &props, "{sv}", "icon-data",
          g_variant_new_from_bytes(G_VARIANT_TYPE_BYTESTRING, png, TRUE));
      g_bytes_unref(png);
    }
  }

  switch (node.kind) {
    case MenuNode::Kind::kAction:
      if (node.checked) {
        g_variant_builder_add(&props, "{sv}", "toggle-type",
                              g_variant_new_string("checkmark"));
        g_variant_builder_add(&props, "{sv}", "toggle-state",
                              g_variant_new_int32(1));
      }
      if (!node.shortcut.empty()) {
        GVariantBuilder outer;
        g_variant_builder_init(&outer, G_VARIANT_TYPE("aas"));
        g_variant_builder_open(&outer, G_VARIANT_TYPE("as"));
        for (const std::string& key : node.shortcut) {
          g_variant_builder_add(&outer, "s", key.c_str());
        }
        g_variant_builder_close(&outer);
        g_variant_builder_add(&props, "{sv}", "shortcut",
                              g_variant_builder_end(&outer));
      }
      break;
    case MenuNode::Kind::kSubmenu:
    case MenuNode::Kind::kPalette:
      g_variant_builder_add(&props, "{sv}", "children-display",
                            g_variant_new_string("submenu"));
      break;
    case MenuNode::Kind::kOption: {
      const std::string& selection = nodes_[node.palette].selection;
      if (selection != "momentary") {
        g_variant_builder_add(
            &props, "{sv}", "toggle-type",
            g_variant_new_string(selection == "single" ? "radio" : "checkmark"));
        g_variant_builder_add(&props, "{sv}", "toggle-state",
                              g_variant_new_int32(node.selected ? 1 : 0));
      }
      break;
    }
    default:
      break;
  }
  return g_variant_builder_end(&props);
}

GVariant* StatusItem::NodeLayout(int id, int depth) {
  const MenuNode& node = nodes_[id];
  GVariantBuilder children;
  g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
  if (depth != 0) {
    for (int child : node.children) {
      g_variant_builder_add(&children, "v",
                            NodeLayout(child, depth < 0 ? -1 : depth - 1));
    }
  }
  return g_variant_new("(i@a{sv}@av)", id, NodeProperties(node),
                       g_variant_builder_end(&children));
}

void StatusItem::HandleMenuEvent(int id, const gchar* event_id) {
  if (id < 0 || id >= static_cast<int>(nodes_.size())) return;

  if (id == 0) {
    if (strcmp(event_id, "opened") == 0) delegate_->OnMenuOpened(id_);
    if (strcmp(event_id, "closed") == 0) delegate_->OnMenuClosed(id_);
    return;
  }
  if (strcmp(event_id, "clicked") != 0) return;
  MENUBAR_LOG("%s: menu entry %d clicked", id_.c_str(), id);

  if (id == open_panel_node_) {
    delegate_->OnOpenPanel(id_);
    return;
  }

  MenuNode& node = nodes_[id];
  if (node.kind == MenuNode::Kind::kAction && node.enabled) {
    delegate_->OnMenuSelected(id_, node.entry_id);
  } else if (node.kind == MenuNode::Kind::kOption) {
    MenuNode& palette = nodes_[node.palette];
    std::vector<std::string> selected;
    if (palette.selection == "momentary") {
      selected.push_back(node.entry_id);
    } else {
      for (int child : palette.children) {
        MenuNode& option = nodes_[child];
        if (palette.selection == "single") {
          option.selected = (child == id);
        } else if (child == id) {
          option.selected = !option.selected;
        }
        if (option.selected) selected.push_back(option.entry_id);
      }
      EmitLayoutUpdated(palette.id);
    }
    delegate_->OnPaletteChanged(id_, palette.entry_id, selected);
  }
}

// --- D-Bus: org.kde.StatusNotifierItem ---

void StatusItem::HandleItemCall(const gchar* method, GVariant* parameters,
                                GDBusMethodInvocation* invocation) {
  MENUBAR_LOG("%s: tray called %s", id_.c_str(), method);
  if (strcmp(method, "Activate") == 0 ||
      strcmp(method, "SecondaryActivate") == 0) {
    gint32 x = 0, y = 0;
    g_variant_get(parameters, "(ii)", &x, &y);
    delegate_->OnActivate(id_, x, y);
  } else if (strcmp(method, "ContextMenu") == 0) {
    gint32 x = 0, y = 0;
    g_variant_get(parameters, "(ii)", &x, &y);
    delegate_->OnContextMenu(id_, x, y);
  }
  g_dbus_method_invocation_return_value(invocation, nullptr);
}

GVariant* StatusItem::GetItemProperty(const gchar* name) {
  if (strcmp(name, "Category") == 0) {
    return g_variant_new_string("ApplicationStatus");
  }
  if (strcmp(name, "Id") == 0) {
    const gchar* program = g_get_prgname();
    gchar* id = g_strdup_printf("%s-%s", program ? program : "flutter",
                                id_.c_str());
    GVariant* value = g_variant_new_string(id);
    g_free(id);
    return value;
  }
  if (strcmp(name, "Title") == 0) return g_variant_new_string(label_.c_str());
  if (strcmp(name, "Status") == 0) return g_variant_new_string("Active");
  if (strcmp(name, "WindowId") == 0) return g_variant_new_int32(0);
  if (strcmp(name, "IconThemePath") == 0) return g_variant_new_string("");
  if (strcmp(name, "Menu") == 0) {
    // With no menu, trays call ContextMenu on a right click instead.
    return g_variant_new_object_path(nodes_.size() > 1 ? kMenuPath
                                                       : "/NO_DBUSMENU");
  }
  if (strcmp(name, "ItemIsMenu") == 0) {
    return g_variant_new_boolean(left_click_ == "menu");
  }
  if (strcmp(name, "IconName") == 0) {
    return g_variant_new_string(icon_.theme_name().c_str());
  }
  if (strcmp(name, "IconPixmap") == 0) {
    return icon_.ToPixmaps(kTrayTemplateColor);
  }
  if (strcmp(name, "OverlayIconName") == 0 ||
      strcmp(name, "AttentionIconName") == 0 ||
      strcmp(name, "AttentionMovieName") == 0 ||
      strcmp(name, "XAyatanaLabelGuide") == 0) {
    return g_variant_new_string("");
  }
  if (strcmp(name, "OverlayIconPixmap") == 0 ||
      strcmp(name, "AttentionIconPixmap") == 0) {
    return g_variant_new_array(G_VARIANT_TYPE("(iiay)"), nullptr, 0);
  }
  if (strcmp(name, "ToolTip") == 0) {
    return g_variant_new(
        "(s@a(iiay)ss)", "",
        g_variant_new_array(G_VARIANT_TYPE("(iiay)"), nullptr, 0),
        tooltip_.c_str(), "");
  }
  if (strcmp(name, "XAyatanaLabel") == 0) {
    return g_variant_new_string(title_.c_str());
  }
  if (strcmp(name, "XAyatanaOrderingIndex") == 0) {
    return g_variant_new_uint32(0);
  }
  return nullptr;
}

// --- D-Bus: com.canonical.dbusmenu ---

void StatusItem::HandleMenuCall(const gchar* method, GVariant* parameters,
                                GDBusMethodInvocation* invocation) {
  if (strcmp(method, "GetLayout") == 0) {
    gint32 parent = 0, depth = -1;
    g_variant_get(parameters, "(ii@as)", &parent, &depth, nullptr);
    if (parent < 0 || parent >= static_cast<int>(nodes_.size())) {
      g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR,
                                            G_DBUS_ERROR_INVALID_ARGS,
                                            "Unknown menu item %d", parent);
      return;
    }
    g_dbus_method_invocation_return_value(
        invocation,
        g_variant_new("(u@(ia{sv}av))", revision_, NodeLayout(parent, depth)));
    return;
  }

  if (strcmp(method, "GetGroupProperties") == 0) {
    GVariantIter* ids = nullptr;
    g_variant_get(parameters, "(ai@as)", &ids, nullptr);
    GVariantBuilder result;
    g_variant_builder_init(&result, G_VARIANT_TYPE("a(ia{sv})"));
    gint32 id = 0;
    while (g_variant_iter_next(ids, "i", &id)) {
      if (id < 0 || id >= static_cast<int>(nodes_.size())) continue;
      g_variant_builder_add(&result, "(i@a{sv})", id,
                            NodeProperties(nodes_[id]));
    }
    g_variant_iter_free(ids);
    g_dbus_method_invocation_return_value(
        invocation, g_variant_new("(@a(ia{sv}))", g_variant_builder_end(&result)));
    return;
  }

  if (strcmp(method, "GetProperty") == 0) {
    gint32 id = 0;
    const gchar* name = nullptr;
    g_variant_get(parameters, "(i&s)", &id, &name);
    GVariant* value = nullptr;
    if (id >= 0 && id < static_cast<int>(nodes_.size())) {
      GVariant* props = NodeProperties(nodes_[id]);
      g_variant_ref_sink(props);
      value = g_variant_lookup_value(props, name, nullptr);
      g_variant_unref(props);
    }
    if (value == nullptr) {
      g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR,
                                            G_DBUS_ERROR_INVALID_ARGS,
                                            "Unknown property");
      return;
    }
    g_dbus_method_invocation_return_value(invocation,
                                          g_variant_new("(v)", value));
    g_variant_unref(value);
    return;
  }

  if (strcmp(method, "Event") == 0) {
    gint32 id = 0;
    const gchar* event_id = nullptr;
    g_variant_get(parameters, "(i&s@vu)", &id, &event_id, nullptr, nullptr);
    // Reply first: the handler may rebuild the menu.
    std::string event = event_id;
    g_dbus_method_invocation_return_value(invocation, nullptr);
    HandleMenuEvent(id, event.c_str());
    return;
  }

  if (strcmp(method, "EventGroup") == 0) {
    GVariantIter* events = nullptr;
    g_variant_get(parameters, "(a(isvu))", &events);
    std::vector<std::pair<int, std::string>> pending;
    gint32 id = 0;
    const gchar* event_id = nullptr;
    while (g_variant_iter_next(events, "(i&svu)", &id, &event_id, nullptr,
                               nullptr)) {
      pending.emplace_back(id, event_id);
    }
    g_variant_iter_free(events);
    g_dbus_method_invocation_return_value(
        invocation,
        g_variant_new("(@ai)", g_variant_new_array(G_VARIANT_TYPE_INT32,
                                                   nullptr, 0)));
    for (const auto& event : pending) {
      HandleMenuEvent(event.first, event.second.c_str());
    }
    return;
  }

  if (strcmp(method, "AboutToShow") == 0) {
    g_dbus_method_invocation_return_value(invocation,
                                          g_variant_new("(b)", FALSE));
    return;
  }

  if (strcmp(method, "AboutToShowGroup") == 0) {
    GVariant* empty_updates =
        g_variant_new_array(G_VARIANT_TYPE_INT32, nullptr, 0);
    GVariant* empty_errors =
        g_variant_new_array(G_VARIANT_TYPE_INT32, nullptr, 0);
    g_dbus_method_invocation_return_value(
        invocation, g_variant_new("(@ai@ai)", empty_updates, empty_errors));
    return;
  }

  g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR,
                                        G_DBUS_ERROR_UNKNOWN_METHOD,
                                        "Unknown method %s", method);
}

GVariant* StatusItem::GetMenuProperty(const gchar* name) {
  if (strcmp(name, "Version") == 0) return g_variant_new_uint32(3);
  if (strcmp(name, "TextDirection") == 0) return g_variant_new_string("ltr");
  if (strcmp(name, "Status") == 0) return g_variant_new_string("normal");
  if (strcmp(name, "IconThemePath") == 0) {
    return g_variant_new_strv(nullptr, 0);
  }
  return nullptr;
}

// --- Signals ---

void StatusItem::EmitItemSignal(const gchar* name, GVariant* parameters) {
  g_dbus_connection_emit_signal(connection_, nullptr, kItemPath, kItemInterface,
                                name, parameters, nullptr);
}

void StatusItem::EmitLayoutUpdated(int parent) {
  revision_++;
  g_dbus_connection_emit_signal(connection_, nullptr, kMenuPath, kMenuInterface,
                                "LayoutUpdated",
                                g_variant_new("(ui)", revision_, parent),
                                nullptr);
}
