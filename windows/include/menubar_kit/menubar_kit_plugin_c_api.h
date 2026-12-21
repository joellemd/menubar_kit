#ifndef FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_C_API_H_
#define FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_C_API_H_

#include <flutter_plugin_registrar.h>

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __declspec(dllexport)
#else
#define FLUTTER_PLUGIN_EXPORT __declspec(dllimport)
#endif

#if defined(__cplusplus)
extern "C" {
#endif

FLUTTER_PLUGIN_EXPORT void MenubarKitPluginCApiRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar);

#if defined(__cplusplus)
}  // extern "C"
#endif

#if defined(__cplusplus)
namespace flutter {
class PluginRegistry;
}

typedef void (*MenubarKitPanelPluginRegistrant)(
    flutter::PluginRegistry* registry);

// Optional: lets panels use every plugin your app uses (shared_preferences,
// url_launcher and so on). Call it in windows/runner/flutter_window.cpp,
// before the app's FlutterViewController is created:
//
//   #include <menubar_kit/menubar_kit_plugin_c_api.h>
//   MenubarKitPluginSetPanelPluginRegistrant(RegisterPlugins);
//
// Without it, panels still get menubar_kit itself, so they can talk to the
// app, resize and close.
FLUTTER_PLUGIN_EXPORT void MenubarKitPluginSetPanelPluginRegistrant(
    MenubarKitPanelPluginRegistrant registrant);
#endif

#endif  // FLUTTER_PLUGIN_MENUBAR_KIT_PLUGIN_C_API_H_
