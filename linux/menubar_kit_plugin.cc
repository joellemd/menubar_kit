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
#include "panel_window.h"
#include "status_item.h"

namespace {

constexpr char kChannelName[] = "menubar_kit";

// One per engine that registered the plugin: the app's engine, and one for
// each panel engine. Every instance forwards its calls to the shared Hub.
struct PluginInstance {
  FlMethodChannel* channel = nullptr;
  // Empty for the app's engine; the item id for a panel engine. Changes when
  // a parked engine is reused for another item.
  std::string panel_id;
  bool is_panel = false;
};

struct PanelSpec {
  std::string entrypoint;
  int width = 360;
  int height = 480;
  PanelWindow::Behavior behavior = PanelWindow::Behavior::kTransient;
  bool preload = true;
};

struct PanelRuntime {
  std::unique_ptr<PanelWindow> window;
  PluginInstance* plugin = nullptr;
};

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

double LookupDouble(FlValue* map, const char* key, double fallback) {
  FlValue* value = Lookup(map, key);
  if (value == nullptr) return fallback;
  switch (fl_value_get_type(value)) {
    case FL_VALUE_TYPE_FLOAT:
      return fl_value_get_float(value);
    case FL_VALUE_TYPE_INT:
      return static_cast<double>(fl_value_get_int(value));
    default:
      return fallback;
  }
}

PanelSpec DecodePanel(FlValue* map) {
  PanelSpec spec;
  const char* entrypoint = LookupString(map, "entrypoint");
  spec.entrypoint = entrypoint != nullptr ? entrypoint : "";
  spec.width = static_cast<int>(LookupDouble(map, "width", 360));
  spec.height = static_cast<int>(LookupDouble(map, "height", 480));
  spec.preload = LookupBool(map, "preload", true);
  const char* behavior = LookupString(map, "behavior");
  if (behavior != nullptr && strcmp(behavior, "semitransient") == 0) {
    spec.behavior = PanelWindow::Behavior::kSemitransient;
  } else if (behavior != nullptr &&
             strcmp(behavior, "applicationDefined") == 0) {
    spec.behavior = PanelWindow::Behavior::kApplicationDefined;
  }
  return spec;
}

FlValue* EventMap(const char* type, const std::string& item_id) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "type", fl_value_new_string(type));
  fl_value_set_string_take(map, "itemId",
                           fl_value_new_string(item_id.c_str()));
  return map;
}

MenubarKitPanelPluginRegistrant panel_registrant = nullptr;

gboolean MainWindowDeleteCallback(GtkWidget* widget, GdkEvent*,
                                  gpointer user_data);

// Owns the status items, the panel engines, and relays messages between the
// app's engine and the panel engines. Everything runs on the GTK main
// thread.
class Hub : public StatusItemDelegate {
 public:
  static Hub& Get() {
    static Hub* hub = new Hub();
    return *hub;
  }

  void Attach(PluginInstance* plugin) {
    if (plugin->is_panel) {
      panel_channels_[plugin->panel_id] = plugin->channel;
    } else {
      app_channel_ = plugin->channel;
    }
  }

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

  void Handle(FlMethodCall* call, PluginInstance* plugin);

  // StatusItemDelegate.
  void OnActivate(const std::string& item_id, int x, int y) override {
    auto item = items_.find(item_id);
    if (item == items_.end()) return;
    HandleClick(item_id, item->second->left_click(), "left", x, y);
  }

  void OnOpenPanel(const std::string& item_id) override {
    // Always opens: the menu took the focus, which may just have closed
    // the panel.
    ShowPanel(item_id, 0, 0);
  }

  void OnContextMenu(const std::string& item_id, int x, int y) override {
    auto item = items_.find(item_id);
    if (item == items_.end()) return;
    HandleClick(item_id, item->second->right_click(), "right", x, y);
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

  void HandleClick(const std::string& item_id, const std::string& action,
                   const char* button, int x, int y) {
    MENUBAR_LOG("%s: %s click, action %s", item_id.c_str(), button,
                action.c_str());
    if (action == "panel") {
      PanelRuntime* runtime = EnsurePanel(item_id);
      if (runtime == nullptr) return;
      MENUBAR_LOG("%s: panel visible %d, just closed by focus %d",
                  item_id.c_str(), runtime->window->IsVisible(),
                  runtime->window->JustClosedByFocusLoss());
      if (runtime->window->IsVisible()) {
        runtime->window->Hide();
      } else if (!runtime->window->JustClosedByFocusLoss()) {
        ShowPanel(item_id, x, y);
      }
    } else if (action == "event") {
      FlValue* event = EventMap("clicked", item_id);
      fl_value_set_string_take(event, "button", fl_value_new_string(button));
      fl_value_set_string_take(event, "modifiers", fl_value_new_list());
      Dispatch(event);
    }
    // "menu": the tray shows the menu itself.
  }

  // Sends an event to the app, and panel open/close events to that panel.
  // Takes ownership of `event`.
  void Dispatch(FlValue* event) {
    if (app_channel_ != nullptr) {
      fl_method_channel_invoke_method(app_channel_, "onEvent", event, nullptr,
                                      nullptr, nullptr);
    }
    const char* type = LookupString(event, "type");
    const char* item_id = LookupString(event, "itemId");
    if (type != nullptr && item_id != nullptr &&
        (strcmp(type, "panelOpened") == 0 ||
         strcmp(type, "panelClosed") == 0)) {
      auto channel = panel_channels_.find(item_id);
      if (channel != panel_channels_.end()) {
        fl_method_channel_invoke_method(channel->second, "onEvent", event,
                                        nullptr, nullptr, nullptr);
      }
    }
    fl_value_unref(event);
  }

  // Tells a panel whether it is on screen. Panels pause their animations
  // while hidden (runMenubarPanel wraps the panel in a TickerMode).
  void SetVisible(PanelRuntime* runtime, bool visible) {
    if (runtime == nullptr || runtime->plugin == nullptr) return;
    g_autoptr(FlValue) value = fl_value_new_bool(visible);
    fl_method_channel_invoke_method(runtime->plugin->channel, "setVisible",
                                    value, nullptr, nullptr, nullptr);
  }

  void ShowPanel(const std::string& item_id, int x, int y) {
    PanelRuntime* runtime = EnsurePanel(item_id);
    if (runtime == nullptr) return;
    SetVisible(runtime, true);
    runtime->window->Show(x, y);
  }

  void HidePanel(const std::string& item_id) {
    auto panel = panels_.find(item_id);
    if (panel != panels_.end()) panel->second->window->Hide();
  }

  void OnPanelVisibility(PanelRuntime* runtime, bool visible) {
    // The runtime can move to another item when it is reused, so look up
    // which item it belongs to now.
    for (auto& entry : panels_) {
      if (entry.second.get() != runtime) continue;
      Dispatch(EventMap(visible ? "panelOpened" : "panelClosed", entry.first));
      // Sent once the window is on screen, so the panel draws a fresh frame
      // into it (runMenubarPanel schedules one when it becomes visible).
      SetVisible(runtime, visible);
      return;
    }
  }

  PanelRuntime* EnsurePanel(const std::string& item_id) {
    auto existing = panels_.find(item_id);
    if (existing != panels_.end()) return existing->second.get();
    auto spec = panel_specs_.find(item_id);
    if (spec == panel_specs_.end()) return nullptr;

    // Shutting a Flutter engine down leaves memory behind inside Flutter, so
    // removed panels are parked and reused for the next panel with the same
    // entrypoint.
    auto waiting = parked_.find(spec->second.entrypoint);
    if (waiting != parked_.end() && !waiting->second.empty()) {
      std::unique_ptr<PanelRuntime> runtime =
          std::move(waiting->second.back());
      waiting->second.pop_back();
      if (runtime->plugin != nullptr) {
        runtime->plugin->panel_id = item_id;
        panel_channels_[item_id] = runtime->plugin->channel;
      }
      runtime->window->SetSize(spec->second.width, spec->second.height);
      runtime->window->SetBehavior(spec->second.behavior);
      PanelRuntime* result = runtime.get();
      panels_[item_id] = std::move(runtime);
      return result;
    }

    auto runtime = std::make_unique<PanelRuntime>();
    PanelRuntime* raw = runtime.get();
    registering_panel_id_ = item_id;
    last_panel_plugin_ = nullptr;
    runtime->window = std::make_unique<PanelWindow>(
        spec->second.entrypoint,
        [](FlPluginRegistry* registry) {
          if (panel_registrant != nullptr) {
            panel_registrant(registry);
          } else {
            g_autoptr(FlPluginRegistrar) registrar =
                fl_plugin_registry_get_registrar_for_plugin(
                    registry, "MenubarKitPlugin");
            menubar_kit_plugin_register_with_registrar(registrar);
          }
        },
        [this, raw](bool visible) { OnPanelVisibility(raw, visible); });
    registering_panel_id_.clear();
    runtime->plugin = last_panel_plugin_;
    last_panel_plugin_ = nullptr;
    runtime->window->SetSize(spec->second.width, spec->second.height);
    runtime->window->SetBehavior(spec->second.behavior);
    panels_[item_id] = std::move(runtime);
    return raw;
  }

  void SetPanelSpec(const std::string& item_id, const PanelSpec* spec) {
    auto previous = panel_specs_.find(item_id);
    bool changed =
        spec == nullptr || previous == panel_specs_.end() ||
        previous->second.entrypoint != spec->entrypoint;
    std::string previous_entrypoint =
        previous != panel_specs_.end() ? previous->second.entrypoint : "";
    if (spec != nullptr) {
      panel_specs_[item_id] = *spec;
    } else {
      panel_specs_.erase(item_id);
    }

    auto panel = panels_.find(item_id);
    if (panel == panels_.end()) return;
    if (!changed) {
      panel->second->window->SetSize(spec->width, spec->height);
      panel->second->window->SetBehavior(spec->behavior);
      return;
    }
    std::unique_ptr<PanelRuntime> runtime = std::move(panel->second);
    panels_.erase(panel);
    panel_channels_.erase(item_id);
    runtime->window->Hide();
    SetVisible(runtime.get(), false);
    parked_[previous_entrypoint].push_back(std::move(runtime));
  }

  int ReleaseParkedEngines() {
    int count = 0;
    for (auto& entry : parked_) {
      for (auto& runtime : entry.second) {
        ForgetPlugin(runtime->plugin);
        runtime.reset();
        count++;
      }
    }
    parked_.clear();
    return count;
  }

  void ForgetPlugin(PluginInstance* plugin) {
    if (plugin == nullptr) return;
    for (auto it = plugins_.begin(); it != plugins_.end(); ++it) {
      if (it->get() == plugin) {
        fl_method_channel_set_method_call_handler(plugin->channel, nullptr,
                                                  nullptr, nullptr);
        g_object_unref(plugin->channel);
        plugins_.erase(it);
        return;
      }
    }
  }

  std::string TargetId(FlValue* args, PluginInstance* plugin) {
    const char* id = LookupString(args, "id");
    if (id != nullptr) return id;
    return plugin->panel_id;
  }

 public:
  // Registration bookkeeping, used by the registrar callback.
  std::string registering_panel_id_;
  PluginInstance* last_panel_plugin_ = nullptr;
  std::vector<std::unique_ptr<PluginInstance>> plugins_;

 private:
  std::map<std::string, std::unique_ptr<StatusItem>> items_;
  std::map<std::string, PanelSpec> panel_specs_;
  std::map<std::string, std::unique_ptr<PanelRuntime>> panels_;
  std::map<std::string, std::vector<std::unique_ptr<PanelRuntime>>> parked_;
  FlMethodChannel* app_channel_ = nullptr;
  std::map<std::string, FlMethodChannel*> panel_channels_;
  GtkWindow* main_window_ = nullptr;
  bool keep_running_ = true;
};

gboolean MainWindowDeleteCallback(GtkWidget* widget, GdkEvent*, gpointer) {
  if (!Hub::Get().ShouldHideMainWindow()) return FALSE;
  gtk_widget_hide(widget);
  return TRUE;
}

void RespondError(FlMethodCall* call, const char* code, const char* message) {
  fl_method_call_respond_error(call, code, message, nullptr, nullptr);
}

void Hub::Handle(FlMethodCall* call, PluginInstance* plugin) {
  Attach(plugin);
  const gchar* method = fl_method_call_get_name(call);
  FlValue* args = fl_method_call_get_args(call);

  if (strcmp(method, "createItem") == 0 || strcmp(method, "updateItem") == 0) {
    if (plugin->is_panel) {
      RespondError(call, "menubar_error",
                   "A panel engine tried to create a menu bar item. On Linux "
                   "every panel engine starts at main(): call "
                   "startMenubarPanel(args, {...}) at the top of main().");
      return;
    }
    const char* id = LookupString(args, "id");
    FlValue* config = Lookup(args, "config");
    if (id == nullptr || config == nullptr ||
        fl_value_get_type(config) != FL_VALUE_TYPE_MAP) {
      RespondError(call, "invalid_arguments", "Missing id or config");
      return;
    }
    FlValue* panel = Lookup(config, "panel");
    PanelSpec spec;
    bool has_panel = panel != nullptr &&
                     fl_value_get_type(panel) == FL_VALUE_TYPE_MAP;
    if (has_panel) spec = DecodePanel(panel);
    SetPanelSpec(id, has_panel ? &spec : nullptr);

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
    if (has_panel && spec.preload) {
      PanelRuntime* runtime = EnsurePanel(id);
      if (runtime != nullptr) runtime->window->Preload();
    }
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "removeItem") == 0) {
    const char* id = LookupString(args, "id");
    if (id == nullptr) {
      RespondError(call, "invalid_arguments", "Missing id");
      return;
    }
    items_.erase(id);
    SetPanelSpec(id, nullptr);
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "showMenu") == 0) {
    // Trays open menus themselves; apps cannot open one from code.
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "openPanel") == 0) {
    ShowPanel(TargetId(args, plugin), 0, 0);
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "closePanel") == 0) {
    HidePanel(TargetId(args, plugin));
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "togglePanel") == 0) {
    std::string id = TargetId(args, plugin);
    auto panel = panels_.find(id);
    if (panel != panels_.end() && panel->second->window->IsVisible()) {
      HidePanel(id);
    } else {
      ShowPanel(id, 0, 0);
    }
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "setPanelSize") == 0) {
    std::string id = TargetId(args, plugin);
    int width = static_cast<int>(LookupDouble(args, "width", 0));
    int height = static_cast<int>(LookupDouble(args, "height", 0));
    if (width <= 0 || height <= 0) {
      RespondError(call, "invalid_arguments", "Invalid size");
      return;
    }
    auto spec = panel_specs_.find(id);
    if (spec != panel_specs_.end()) {
      spec->second.width = width;
      spec->second.height = height;
    }
    auto panel = panels_.find(id);
    if (panel != panels_.end()) panel->second->window->SetSize(width, height);
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "panelId") == 0) {
    g_autoptr(FlValue) result =
        plugin->is_panel ? fl_value_new_string(plugin->panel_id.c_str())
                         : fl_value_new_null();
    fl_method_call_respond_success(call, result, nullptr);
    return;
  }

  if (strcmp(method, "showMainWindow") == 0) {
    if (main_window_ != nullptr) {
      gtk_widget_show(GTK_WIDGET(main_window_));
      gtk_window_present(main_window_);
    }
    g_autoptr(FlValue) result = fl_value_new_bool(main_window_ != nullptr);
    fl_method_call_respond_success(call, result, nullptr);
    return;
  }

  if (strcmp(method, "quit") == 0) {
    fl_method_call_respond_success(call, nullptr, nullptr);
    items_.clear();
    GApplication* application = g_application_get_default();
    if (application != nullptr) {
      // Windows hidden by keep-running would otherwise keep it alive.
      if (main_window_ != nullptr) gtk_widget_destroy(GTK_WIDGET(main_window_));
      g_application_quit(application);
    } else {
      exit(0);
    }
    return;
  }

  if (strcmp(method, "setKeepRunning") == 0) {
    keep_running_ = LookupBool(args, "enabled", true);
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "releaseUnusedPanels") == 0) {
    g_autoptr(FlValue) result = fl_value_new_int(ReleaseParkedEngines());
    fl_method_call_respond_success(call, result, nullptr);
    return;
  }

  if (strcmp(method, "setShowInDock") == 0) {
    // Linux has no Dock icon to hide.
    fl_method_call_respond_success(call, nullptr, nullptr);
    return;
  }

  if (strcmp(method, "send") == 0) {
    std::string from = plugin->is_panel ? plugin->panel_id : "app";
    const char* to_value = LookupString(args, "to");
    std::string to = to_value != nullptr ? to_value : "app";
    FlMethodChannel* channel = nullptr;
    if (to == "app") {
      channel = app_channel_;
    } else {
      auto panel = panel_channels_.find(to);
      if (panel != panel_channels_.end()) channel = panel->second;
    }
    if (channel != nullptr) {
      g_autoptr(FlValue) message = fl_value_new_map();
      fl_value_set_string_take(message, "from",
                               fl_value_new_string(from.c_str()));
      FlValue* data = Lookup(args, "data");
      fl_value_set_string_take(
          message, "data",
          data != nullptr ? fl_value_ref(data) : fl_value_new_null());
      fl_method_channel_invoke_method(channel, "onMessage", message, nullptr,
                                      nullptr, nullptr);
    }
    g_autoptr(FlValue) result = fl_value_new_bool(channel != nullptr);
    fl_method_call_respond_success(call, result, nullptr);
    return;
  }

  fl_method_call_respond_not_implemented(call, nullptr);
}

void MethodCallHandler(FlMethodChannel*, FlMethodCall* call,
                       gpointer user_data) {
  Hub::Get().Handle(call, static_cast<PluginInstance*>(user_data));
}

}  // namespace

void menubar_kit_plugin_register_with_registrar(FlPluginRegistrar* registrar) {
  Hub& hub = Hub::Get();
  auto plugin = std::make_unique<PluginInstance>();
  plugin->is_panel = !hub.registering_panel_id_.empty();
  plugin->panel_id = hub.registering_panel_id_;

  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  plugin->channel = fl_method_channel_new(
      fl_plugin_registrar_get_messenger(registrar), kChannelName,
      FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(plugin->channel, MethodCallHandler,
                                            plugin.get(), nullptr);

  if (plugin->is_panel) {
    hub.last_panel_plugin_ = plugin.get();
  } else {
    // The app's own engine: remember its window so closing it can hide it
    // instead of quitting.
    FlView* view = fl_plugin_registrar_get_view(registrar);
    if (view != nullptr) {
      GtkWidget* toplevel = gtk_widget_get_toplevel(GTK_WIDGET(view));
      if (GTK_IS_WINDOW(toplevel)) hub.SetMainWindow(GTK_WINDOW(toplevel));
    }
  }
  hub.Attach(plugin.get());
  hub.plugins_.push_back(std::move(plugin));
}

void menubar_kit_plugin_set_panel_plugin_registrant(
    MenubarKitPanelPluginRegistrant registrant) {
  panel_registrant = registrant;
}
