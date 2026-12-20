#ifndef FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_H_
#define FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_H_

#include <flutter_linux/flutter_linux.h>

G_BEGIN_DECLS

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define FLUTTER_PLUGIN_EXPORT
#endif

FLUTTER_PLUGIN_EXPORT void menubar_kit_plugin_register_with_registrar(
    FlPluginRegistrar* registrar);

typedef void (*MenubarKitPanelPluginRegistrant)(FlPluginRegistry* registry);

// Optional: lets panels use every plugin your app uses (shared_preferences,
// url_launcher and so on). Call it in linux/runner/my_application.cc, before
// the app's view is created:
//
//   #include <menubar_kit/menubar_kit_plugin.h>
//   menubar_kit_plugin_set_panel_plugin_registrant(fl_register_plugins);
//
// Without it, panels still get menubar_kit itself, so they can talk to the
// app, resize and close.
FLUTTER_PLUGIN_EXPORT void menubar_kit_plugin_set_panel_plugin_registrant(
    MenubarKitPanelPluginRegistrant registrant);

G_END_DECLS

#endif  // FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_H_
