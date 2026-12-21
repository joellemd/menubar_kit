#include "include/menubar_kit/menubar_kit_plugin.h"

#include <flutter_linux/flutter_linux.h>
#include <gtk/gtk.h>

#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "log.h"
#include "status_item.h"

namespace {

constexpr char kChannelName[] = "menubar_kit";

// FlValue helpers.

FlValue* Lookup(FlValue* map, const char* key) {
  if (map == nullptr || fl_value_get_type(map) != FL_VALUE_TYPE_MAP) {
    return nullptr;
  }
  return fl_value_lookup_string(map, key);
}

const char* LookupString(FlValue* map, const char* key) {
  FlValue* value = Lookup(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_STRING) {
    return nullptr;
  }
  return fl_value_get_string(value);
}

bool LookupBool(FlValue* map, const char* key, bool fallback) {
  FlValue* value = Lookup(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_BOOL) {
    return fallback;
  }
  return fl_value_get_bool(value);
}

FlValue* EventMap(const char* type, const std::string& item_id) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "type", fl_value_new_string(type));
  fl_value_set_string_take(map, "itemId",
                           fl_value_new_string(item_id.c_str()));
  return map;
}

gboolean MainWindowDeleteCallback(GtkWidget* widget, GdkEvent*,
                                  gpointer user_data);

// Owns the tray items and sends their events to the app. On Linux an item
// is a tray icon with a standard menu, as with tray_manager: no panels.
// Everything runs on the GTK main thread.
class Hub : public StatusItemDelegate {
 public:
  static Hub& Get() {
    static Hub* hub = new Hub();
    return *hub;
  }

  void SetChannel(FlMethodChannel* channel) { channel_ = channel; }

  void SetMainWindow(GtkWindow* window) {
    if (window == nullptr || window == main_window_) return;
    main_window_ = window;
    g_object_add_weak_pointer(G_OBJECT(main_window_),
                              reinterpret_cast<gpointer*>(&main_window_));
    g_signal_connect(main_window_, "delete-event",
                     G_CALLBACK(MainWindowDeleteCallback), nullptr);
  }

  // Closing the main window hides it instead while the app has items, so
  // the app (and its tray icons) keep running.
  bool ShouldHideMainWindow() const {
    return keep_running_ && !items_.empty();
  }

  void Handle(FlMethodCall* call);

  // StatusItemDelegate.
  // Trays that call Activate (KDE on a click, Ubuntu on a double click)
  // reach onClick. Items with a panel get their menu instead.
  void OnActivate(const std::string& item_id, int, int) override {
    auto item = items_.find(item_id);
    if (item == items_.end()) return;
    Click(item_id, item->second->left_click(), "left");
  }

  // A right click on an item the tray shows no menu for.
  void OnContextMenu(const std::string& item_id, int, int) override {
    auto item = items_.find(item_id);
    if (item == items_.end()) return;
    Click(item_id, item->second->right_click(), "right");
  }

  void OnMenuSelected(const std::string& item_id,
                      const std::string& entry_id) override {
    FlValue* event = EventMap("menuItemSelected", item_id);
    fl_value_set_string_take(event, "entryId",
                             fl_value_new_string(entry_id.c_str()));
    Dispatch(event);
  }

  void OnPaletteChanged(const std::string& item_id,
                        const std::string& palette_id,
                        const std::vector<std::string>& selected) override {
    FlValue* event = EventMap("paletteChanged", item_id);
    fl_value_set_string_take(event, "paletteId",
                             fl_value_new_string(palette_id.c_str()));
    FlValue* ids = fl_value_new_list();
    for (const std::string& id : selected) {
      fl_value_append_take(ids, fl_value_new_string(id.c_str()));
    }
    fl_value_set_string_take(event, "selectedIds", ids);
    Dispatch(event);
  }

  void OnMenuOpened(const std::string& item_id) override {
    Dispatch(EventMap("menuOpened", item_id));
  }

  void OnMenuClosed(const std::string& item_id) override {
    Dispatch(EventMap("menuClosed", item_id));
  }

 private:
  Hub() = default;

  void Click(const std::string& item_id, const std::string& action,
             const char* button) {
    MENUBAR_LOG("%s: %s click, action %s", item_id.c_str(), button,
                action.c_str());
    if (action != "event") return;
    FlValue* event = EventMap("clicked", item_id);
    fl_value_set_string_take(event, "button", fl_value_new_string(button));
    fl_value_set_string_take(event, "modifiers", fl_value_new_list());
    Dispatch(event);
  }

  // Sends an event to the app. Takes ownership of `event`.
  void Dispatch(FlValue* event) {
    if (channel_ != nullptr) {
      fl_method_channel_invoke_method(channel_, "onEvent", event, nullptr,
                                      nullptr, nullptr);
    }
    fl_value_unref(event);
  }

  std::map<std::string, std::unique_ptr<StatusItem>> items_;
  FlMethodChannel* channel_ = nullptr;
  GtkWindow* main_window_ = nullptr;
  bool keep_running_ = true;
};

gboolean MainWindowDeleteCallback(GtkWidget* widget, GdkEvent*, gpointer) {
  if (!Hub::Get().ShouldHideMainWindow()) return FALSE;
  gtk_widget_hide(widget);
  return TRUE;
}

void RespondSuccess(FlMethodCall* call, FlValue* result = nullptr) {
  fl_method_call_respond_success(call, result, nullptr);
}

void RespondError(FlMethodCall* call, const char* code, const char* message) {
  fl_method_call_respond_error(call, code, message, nullptr, nullptr);
}

void Hub::Handle(FlMethodCall* call) {
  const gchar* method = fl_method_call_get_name(call);
  FlValue* args = fl_method_call_get_args(call);

  if (strcmp(method, "createItem") == 0 || strcmp(method, "updateItem") == 0) {
    const char* id = LookupString(args, "id");
    FlValue* config = Lookup(args, "config");
    if (id == nullptr || config == nullptr ||
        fl_value_get_type(config) != FL_VALUE_TYPE_MAP) {
      RespondError(call, "invalid_arguments", "Missing id or config");
      return;
    }
    // Creating an id that exists updates it, so hot restart works.
    auto item = items_.find(id);
    if (item == items_.end()) {
      auto created = std::make_unique<StatusItem>(id, this);
      g_autoptr(GError) error = nullptr;
      if (!created->Start(&error)) {
        RespondError(call, "menubar_error",
                     error != nullptr ? error->message
                                      : "Could not connect to D-Bus");
        return;
      }
      item = items_.emplace(id, std::move(created)).first;
    }
    item->second->Update(config);
    RespondSuccess(call);
    return;
  }

  if (strcmp(method, "removeItem") == 0) {
    const char* id = LookupString(args, "id");
    if (id == nullptr) {
      RespondError(call, "invalid_arguments", "Missing id");
      return;
    }
    items_.erase(id);
    RespondSuccess(call);
    return;
  }

  // Trays open menus themselves, and Linux has no panels: these do nothing.
  if (strcmp(method, "showMenu") == 0 || strcmp(method, "openPanel") == 0 ||
      strcmp(method, "closePanel") == 0 ||
      strcmp(method, "togglePanel") == 0 ||
      strcmp(method, "setPanelSize") == 0 ||
      strcmp(method, "setShowInDock") == 0) {
    RespondSuccess(call);
    return;
  }

  if (strcmp(method, "panelId") == 0) {
    RespondSuccess(call);
    return;
  }

  if (strcmp(method, "releaseUnusedPanels") == 0) {
    g_autoptr(FlValue) result = fl_value_new_int(0);
    RespondSuccess(call, result);
    return;
  }

  if (strcmp(method, "send") == 0) {
    // No panels to send to.
    g_autoptr(FlValue) result = fl_value_new_bool(FALSE);
    RespondSuccess(call, result);
    return;
  }

  if (strcmp(method, "showMainWindow") == 0) {
    if (main_window_ != nullptr) {
      gtk_widget_show(GTK_WIDGET(main_window_));
      gtk_window_present(main_window_);
    }
    g_autoptr(FlValue) result = fl_value_new_bool(main_window_ != nullptr);
    RespondSuccess(call, result);
    return;
  }

  if (strcmp(method, "quit") == 0) {
    RespondSuccess(call);
    items_.clear();
    GApplication* application = g_application_get_default();
    if (application != nullptr) {
      // A window hidden by keep-running would otherwise keep it alive.
      if (main_window_ != nullptr) gtk_widget_destroy(GTK_WIDGET(main_window_));
      g_application_quit(application);
    } else {
      exit(0);
    }
    return;
  }

  if (strcmp(method, "setKeepRunning") == 0) {
    keep_running_ = LookupBool(args, "enabled", true);
    RespondSuccess(call);
    return;
  }

  fl_method_call_respond_not_implemented(call, nullptr);
}

void MethodCallHandler(FlMethodChannel*, FlMethodCall* call, gpointer) {
  Hub::Get().Handle(call);
}

}  // namespace

void menubar_kit_plugin_register_with_registrar(FlPluginRegistrar* registrar) {
  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  // Kept for the life of the app, like the Hub.
  FlMethodChannel* channel = fl_method_channel_new(
      fl_plugin_registrar_get_messenger(registrar), kChannelName,
      FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(channel, MethodCallHandler,
                                            nullptr, nullptr);
  Hub& hub = Hub::Get();
  hub.SetChannel(channel);

  // Remember the app's window so closing it can hide it instead of quitting.
  FlView* view = fl_plugin_registrar_get_view(registrar);
  if (view != nullptr) {
    GtkWidget* toplevel = gtk_widget_get_toplevel(GTK_WIDGET(view));
    if (GTK_IS_WINDOW(toplevel)) hub.SetMainWindow(GTK_WINDOW(toplevel));
  }
}
