#include "include/menubar_kit/menubar_kit_plugin_c_api.h"

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>
#include <windows.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "panel_window.h"
#include "tray_icon.h"
#include "util.h"

namespace menubar_kit {

namespace {

using flutter::EncodableList;
using flutter::EncodableMap;
using flutter::EncodableValue;
using MethodChannel = flutter::MethodChannel<EncodableValue>;
using MethodResult = flutter::MethodResult<EncodableValue>;

constexpr char kChannelName[] = "menubar_kit";
constexpr char kPluginName[] = "MenubarKitPluginCApi";

MenubarKitPanelPluginRegistrant panel_registrant = nullptr;

class Hub;

// One per engine that registered the plugin: the app's engine, and one for
// each panel engine. Every instance forwards its calls to the shared Hub.
class MenubarKitPlugin : public flutter::Plugin {
 public:
  MenubarKitPlugin(flutter::PluginRegistrarWindows* registrar, bool is_panel,
                   std::string panel_id);
  ~MenubarKitPlugin() override;

  MethodChannel* channel() const { return channel_.get(); }

  bool is_panel = false;
  // Empty for the app's engine; the item id for a panel engine. Changes
  // when a parked engine is reused for another item.
  std::string panel_id;

 private:
  flutter::PluginRegistrarWindows* registrar_;
  std::unique_ptr<MethodChannel> channel_;
  int window_proc_id_ = -1;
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
  MenubarKitPlugin* plugin = nullptr;
};

PanelSpec DecodePanel(const EncodableValue* map) {
  PanelSpec spec;
  spec.entrypoint = StringOr(map, "entrypoint", "");
  spec.width = static_cast<int>(DoubleOr(map, "width", 360));
  spec.height = static_cast<int>(DoubleOr(map, "height", 480));
  spec.preload = BoolOr(map, "preload", true);
  std::string behavior = StringOr(map, "behavior", "transient");
  if (behavior == "semitransient") {
    spec.behavior = PanelWindow::Behavior::kSemitransient;
  } else if (behavior == "applicationDefined") {
    spec.behavior = PanelWindow::Behavior::kApplicationDefined;
  }
  return spec;
}

EncodableMap EventMap(const char* type, const std::string& item_id) {
  return EncodableMap{
      {EncodableValue("type"), EncodableValue(type)},
      {EncodableValue("itemId"), EncodableValue(item_id)},
  };
}

// Owns the tray icons and the panel engines, and relays messages between
// the app's engine and the panel engines. Everything runs on the platform
// thread.
class Hub : public TrayIconDelegate {
 public:
  static Hub& Get() {
    static Hub* hub = new Hub();
    return *hub;
  }

  void Attach(MenubarKitPlugin* plugin) {
    if (plugin->is_panel) {
      panel_plugins_[plugin->panel_id] = plugin;
    } else {
      app_ = plugin;
    }
  }

  // Called when an engine shuts down and its plugin instance goes away.
  void Forget(MenubarKitPlugin* plugin) {
    if (app_ == plugin) {
      app_ = nullptr;
      // The app is shutting down: take its icons off the taskbar.
      items_.clear();
    }
    for (auto it = panel_plugins_.begin(); it != panel_plugins_.end();) {
      it = it->second == plugin ? panel_plugins_.erase(it) : std::next(it);
    }
    for (auto& entry : panels_) {
      if (entry.second->plugin == plugin) entry.second->plugin = nullptr;
    }
    for (auto& entry : parked_) {
      for (auto& runtime : entry.second) {
        if (runtime->plugin == plugin) runtime->plugin = nullptr;
      }
    }
    if (last_panel_plugin_ == plugin) last_panel_plugin_ = nullptr;
  }

  void SetMainWindow(HWND window) { main_window_ = window; }

  // Closing the main window hides it instead while the app has items, so
  // the app (and its tray icons) keep running.
  bool ShouldHideMainWindow(HWND window) const {
    return window == main_window_ && keep_running_ && !items_.empty();
  }

  void Handle(const flutter::MethodCall<EncodableValue>& call,
              MenubarKitPlugin* plugin, std::unique_ptr<MethodResult> result);

  // TrayIconDelegate.
  void OnClick(const std::string& item_id, bool right, POINT anchor) override {
    auto item = items_.find(item_id);
    if (item == items_.end()) return;
    const std::string& action =
        right ? item->second->right_click() : item->second->left_click();
    Log("%s: %s click, action %s", item_id.c_str(), right ? "right" : "left",
        action.c_str());

    if (action == "menu") {
      item->second->ShowMenu(anchor);
    } else if (action == "panel") {
      PanelRuntime* runtime = EnsurePanel(item_id);
      if (runtime == nullptr) return;
      if (runtime->window->IsVisible()) {
        runtime->window->Hide();
      } else if (!runtime->window->JustClosedByFocusLoss()) {
        ShowPanel(item_id, &anchor);
      }
    } else if (action == "event") {
      EncodableMap event = EventMap("clicked", item_id);
      event[EncodableValue("button")] = EncodableValue(right ? "right" : "left");
      event[EncodableValue("modifiers")] = EncodableValue(EncodableList());
      Dispatch(std::move(event));
    }
  }

  void OnMenuSelected(const std::string& item_id,
                      const std::string& entry_id) override {
    EncodableMap event = EventMap("menuItemSelected", item_id);
    event[EncodableValue("entryId")] = EncodableValue(entry_id);
    Dispatch(std::move(event));
  }

  void OnPaletteChanged(const std::string& item_id,
                        const std::string& palette_id,
                        const std::vector<std::string>& selected) override {
    EncodableMap event = EventMap("paletteChanged", item_id);
    event[EncodableValue("paletteId")] = EncodableValue(palette_id);
    EncodableList ids;
    for (const std::string& id : selected) ids.push_back(EncodableValue(id));
    event[EncodableValue("selectedIds")] = EncodableValue(ids);
    Dispatch(std::move(event));
  }

  void OnMenuOpened(const std::string& item_id) override {
    Dispatch(EventMap("menuOpened", item_id));
  }

  void OnMenuClosed(const std::string& item_id) override {
    Dispatch(EventMap("menuClosed", item_id));
  }

  // Registration bookkeeping, used while a panel engine registers plugins.
  std::string registering_panel_id_;
  MenubarKitPlugin* last_panel_plugin_ = nullptr;

 private:
  Hub() = default;

  // Sends an event to the app, and panel open/close events to that panel.
  void Dispatch(EncodableMap event) {
    const auto* type_value =
        std::get_if<std::string>(&event[EncodableValue("type")]);
    const auto* item_value =
        std::get_if<std::string>(&event[EncodableValue("itemId")]);
    if (app_ != nullptr) {
      app_->channel()->InvokeMethod("onEvent",
                                    std::make_unique<EncodableValue>(event));
    }
    if (type_value != nullptr && item_value != nullptr &&
        (*type_value == "panelOpened" || *type_value == "panelClosed")) {
      auto panel = panel_plugins_.find(*item_value);
      if (panel != panel_plugins_.end()) {
        panel->second->channel()->InvokeMethod(
            "onEvent", std::make_unique<EncodableValue>(event));
      }
    }
  }

  // Tells a panel whether it is on screen. Panels pause their animations
  // while hidden (runMenubarPanel wraps the panel in a TickerMode).
  void SetVisible(PanelRuntime* runtime, bool visible) {
    if (runtime == nullptr || runtime->plugin == nullptr) return;
    runtime->plugin->channel()->InvokeMethod(
        "setVisible", std::make_unique<EncodableValue>(visible));
  }

  // Shows the panel next to the item's tray icon, or next to `point` when
  // the taskbar cannot say where the icon is.
  void ShowPanel(const std::string& item_id, const POINT* point) {
    PanelRuntime* runtime = EnsurePanel(item_id);
    if (runtime == nullptr) return;
    RECT anchor = {};
    bool has_anchor = false;
    auto item = items_.find(item_id);
    if (item != items_.end()) has_anchor = item->second->GetIconRect(&anchor);
    if (!has_anchor && point != nullptr) {
      anchor = RECT{point->x, point->y, point->x, point->y};
      has_anchor = true;
    }
    SetVisible(runtime, true);
    runtime->window->Show(has_anchor ? &anchor : nullptr);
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
      std::string item_id = entry.first;
      Dispatch(EventMap(visible ? "panelOpened" : "panelClosed", item_id));
      SetVisible(runtime, visible);
      return;
    }
  }

  PanelRuntime* EnsurePanel(const std::string& item_id) {
    auto existing = panels_.find(item_id);
    if (existing != panels_.end()) return existing->second.get();
    auto spec = panel_specs_.find(item_id);
    if (spec == panel_specs_.end()) return nullptr;

    // Shutting a Flutter engine down leaves memory behind inside Flutter,
    // so removed panels are parked and reused for the next panel with the
    // same entrypoint.
    auto waiting = parked_.find(spec->second.entrypoint);
    if (waiting != parked_.end() && !waiting->second.empty()) {
      std::unique_ptr<PanelRuntime> runtime =
          std::move(waiting->second.back());
      waiting->second.pop_back();
      if (runtime->plugin != nullptr) {
        runtime->plugin->panel_id = item_id;
        panel_plugins_[item_id] = runtime->plugin;
      }
      runtime->window->SetSize(spec->second.width, spec->second.height);
      runtime->window->SetBehavior(spec->second.behavior);
      PanelRuntime* result = runtime.get();
      panels_[item_id] = std::move(runtime);
      return result;
    }

    auto runtime = std::make_unique<PanelRuntime>();
    PanelRuntime* raw = runtime.get();
    runtime->window = std::make_unique<PanelWindow>(
        spec->second.entrypoint,
        // Runs when the panel's engine starts: when it is preloaded or
        // first shown.
        [this, raw, item_id](flutter::PluginRegistry* registry) {
          registering_panel_id_ = item_id;
          last_panel_plugin_ = nullptr;
          if (panel_registrant != nullptr) {
            panel_registrant(registry);
          } else {
            MenubarKitPluginCApiRegisterWithRegistrar(
                registry->GetRegistrarForPlugin(kPluginName));
          }
          registering_panel_id_.clear();
          raw->plugin = last_panel_plugin_;
          last_panel_plugin_ = nullptr;
        },
        [this, raw](bool visible) { OnPanelVisibility(raw, visible); });
    runtime->window->SetSize(spec->second.width, spec->second.height);
    runtime->window->SetBehavior(spec->second.behavior);
    panels_[item_id] = std::move(runtime);
    return raw;
  }

  void Preload(const std::string& item_id) {
    PanelRuntime* runtime = EnsurePanel(item_id);
    if (runtime != nullptr) runtime->window->Preload();
  }

  void SetPanelSpec(const std::string& item_id, const PanelSpec* spec) {
    auto previous = panel_specs_.find(item_id);
    bool changed = spec == nullptr || previous == panel_specs_.end() ||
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
    panel_plugins_.erase(item_id);
    runtime->window->Hide();
    SetVisible(runtime.get(), false);
    parked_[previous_entrypoint].push_back(std::move(runtime));
  }

  int ReleaseParkedEngines() {
    // Destroying a runtime shuts its engine down, which calls Forget():
    // move them out first.
    std::map<std::string, std::vector<std::unique_ptr<PanelRuntime>>> parked;
    parked.swap(parked_);
    int count = 0;
    for (auto& entry : parked) {
      for (auto& runtime : entry.second) {
        runtime.reset();
        count++;
      }
    }
    return count;
  }

  std::string TargetId(const EncodableValue* args,
                       const MenubarKitPlugin* plugin) const {
    const std::string* id = LookupString(args, "id");
    return id != nullptr ? *id : plugin->panel_id;
  }

  std::map<std::string, std::unique_ptr<TrayIcon>> items_;
  std::map<std::string, PanelSpec> panel_specs_;
  std::map<std::string, std::unique_ptr<PanelRuntime>> panels_;
  std::map<std::string, std::vector<std::unique_ptr<PanelRuntime>>> parked_;
  MenubarKitPlugin* app_ = nullptr;
  std::map<std::string, MenubarKitPlugin*> panel_plugins_;
  HWND main_window_ = nullptr;
  bool keep_running_ = true;
};

void Hub::Handle(const flutter::MethodCall<EncodableValue>& call,
                 MenubarKitPlugin* plugin,
                 std::unique_ptr<MethodResult> result) {
  Attach(plugin);
  const std::string& method = call.method_name();
  const EncodableValue* args = call.arguments();

  if (method == "createItem" || method == "updateItem") {
    if (plugin->is_panel) {
      result->Error("menubar_error",
                    "A panel engine tried to create a menu bar item.");
      return;
    }
    const std::string* id = LookupString(args, "id");
    const EncodableValue* config = Lookup(args, "config");
    if (id == nullptr || config == nullptr ||
        std::get_if<EncodableMap>(config) == nullptr) {
      result->Error("invalid_arguments", "Missing id or config");
      return;
    }
    const EncodableValue* panel = Lookup(config, "panel");
    bool has_panel =
        panel != nullptr && std::get_if<EncodableMap>(panel) != nullptr;
    PanelSpec spec;
    if (has_panel) spec = DecodePanel(panel);
    SetPanelSpec(*id, has_panel ? &spec : nullptr);

    // Creating an id that exists updates it, so hot restart works.
    auto item = items_.find(*id);
    if (item == items_.end()) {
      item = items_.emplace(*id, std::make_unique<TrayIcon>(*id, this)).first;
    }
    item->second->Update(*config);
    if (has_panel && spec.preload) Preload(*id);
    result->Success();
    return;
  }

  if (method == "removeItem") {
    const std::string* id = LookupString(args, "id");
    if (id == nullptr) {
      result->Error("invalid_arguments", "Missing id");
      return;
    }
    std::string item_id = *id;
    items_.erase(item_id);
    SetPanelSpec(item_id, nullptr);
    result->Success();
    return;
  }

  if (method == "showMenu") {
    std::string id = TargetId(args, plugin);
    result->Success();
    auto item = items_.find(id);
    if (item == items_.end()) return;
    RECT icon = {};
    POINT anchor = {};
    if (item->second->GetIconRect(&icon)) {
      anchor = POINT{(icon.left + icon.right) / 2, icon.top};
    } else {
      GetCursorPos(&anchor);
    }
    item->second->ShowMenu(anchor);
    return;
  }

  if (method == "openPanel") {
    std::string id = TargetId(args, plugin);
    ShowPanel(id, nullptr);
    result->Success();
    return;
  }

  if (method == "closePanel") {
    HidePanel(TargetId(args, plugin));
    result->Success();
    return;
  }

  if (method == "togglePanel") {
    std::string id = TargetId(args, plugin);
    auto panel = panels_.find(id);
    if (panel != panels_.end() && panel->second->window->IsVisible()) {
      HidePanel(id);
    } else {
      ShowPanel(id, nullptr);
    }
    result->Success();
    return;
  }

  if (method == "setPanelSize") {
    std::string id = TargetId(args, plugin);
    int width = static_cast<int>(DoubleOr(args, "width", 0));
    int height = static_cast<int>(DoubleOr(args, "height", 0));
    if (width <= 0 || height <= 0) {
      result->Error("invalid_arguments", "Invalid size");
      return;
    }
    auto spec = panel_specs_.find(id);
    if (spec != panel_specs_.end()) {
      spec->second.width = width;
      spec->second.height = height;
    }
    auto panel = panels_.find(id);
    if (panel != panels_.end()) panel->second->window->SetSize(width, height);
    result->Success();
    return;
  }

  if (method == "panelId") {
    if (plugin->is_panel) {
      result->Success(EncodableValue(plugin->panel_id));
    } else {
      result->Success();
    }
    return;
  }

  if (method == "showMainWindow") {
    if (main_window_ != nullptr) {
      ShowWindow(main_window_, IsIconic(main_window_) ? SW_RESTORE : SW_SHOW);
      SetForegroundWindow(main_window_);
    }
    result->Success(EncodableValue(main_window_ != nullptr));
    return;
  }

  if (method == "quit") {
    result->Success();
    items_.clear();
    keep_running_ = false;
    // Closing the window the usual way lets the runner shut the app down
    // cleanly, after this call has returned.
    if (main_window_ != nullptr) {
      PostMessageW(main_window_, WM_CLOSE, 0, 0);
    } else {
      PostQuitMessage(0);
    }
    return;
  }

  if (method == "setKeepRunning") {
    keep_running_ = BoolOr(args, "enabled", true);
    result->Success();
    return;
  }

  if (method == "releaseUnusedPanels") {
    result->Success(EncodableValue(ReleaseParkedEngines()));
    return;
  }

  if (method == "setShowInDock") {
    // Nothing to hide: the tray icon is separate from the taskbar button.
    result->Success();
    return;
  }

  if (method == "send") {
    std::string from = plugin->is_panel ? plugin->panel_id : "app";
    std::string to = StringOr(args, "to", "app");
    MenubarKitPlugin* target = nullptr;
    if (to == "app") {
      target = app_;
    } else {
      auto panel = panel_plugins_.find(to);
      if (panel != panel_plugins_.end()) target = panel->second;
    }
    if (target != nullptr) {
      const EncodableValue* data = Lookup(args, "data");
      EncodableMap message{
          {EncodableValue("from"), EncodableValue(from)},
          {EncodableValue("data"),
           data != nullptr ? *data : EncodableValue()},
      };
      target->channel()->InvokeMethod(
          "onMessage", std::make_unique<EncodableValue>(message));
    }
    result->Success(EncodableValue(target != nullptr));
    return;
  }

  result->NotImplemented();
}

MenubarKitPlugin::MenubarKitPlugin(flutter::PluginRegistrarWindows* registrar,
                                   bool panel, std::string id)
    : is_panel(panel), panel_id(std::move(id)), registrar_(registrar) {
  channel_ = std::make_unique<MethodChannel>(
      registrar->messenger(), kChannelName,
      &flutter::StandardMethodCodec::GetInstance());
  channel_->SetMethodCallHandler(
      [this](const flutter::MethodCall<EncodableValue>& call,
             std::unique_ptr<MethodResult> result) {
        Hub::Get().Handle(call, this, std::move(result));
      });

  if (is_panel) return;
  // The app's own engine: closing its window hides it instead of quitting
  // while the app has tray icons.
  flutter::FlutterView* view = registrar->GetView();
  if (view != nullptr) {
    Hub::Get().SetMainWindow(GetAncestor(view->GetNativeWindow(), GA_ROOT));
  }
  window_proc_id_ = registrar->RegisterTopLevelWindowProcDelegate(
      [](HWND hwnd, UINT message, WPARAM, LPARAM) -> std::optional<LRESULT> {
        if (message == WM_CLOSE && Hub::Get().ShouldHideMainWindow(hwnd)) {
          ShowWindow(hwnd, SW_HIDE);
          return 0;
        }
        return std::nullopt;
      });
}

MenubarKitPlugin::~MenubarKitPlugin() {
  if (window_proc_id_ != -1) {
    registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
  }
  channel_->SetMethodCallHandler(nullptr);
  Hub::Get().Forget(this);
}

}  // namespace

}  // namespace menubar_kit

void MenubarKitPluginCApiRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef core_registrar) {
  using menubar_kit::Hub;
  using menubar_kit::MenubarKitPlugin;
  auto* registrar =
      flutter::PluginRegistrarManager::GetInstance()
          ->GetRegistrar<flutter::PluginRegistrarWindows>(core_registrar);
  Hub& hub = Hub::Get();
  bool is_panel = !hub.registering_panel_id_.empty();
  auto plugin = std::make_unique<MenubarKitPlugin>(
      registrar, is_panel, hub.registering_panel_id_);
  hub.Attach(plugin.get());
  if (is_panel) hub.last_panel_plugin_ = plugin.get();
  registrar->AddPlugin(std::move(plugin));
}

void MenubarKitPluginSetPanelPluginRegistrant(
    MenubarKitPanelPluginRegistrant registrant) {
  menubar_kit::panel_registrant = registrant;
}
