## 0.2.0

- Windows support: tray icons in the notification area with native Win32
  menus (icons, checkmarks, submenus, palettes), single-click `onClick` and
  panels, `item.showMenu()`, and basic Flutter panels in a borderless window
  above the icon. Template icons follow the taskbar's light or dark setting.
  `MenubarKitPluginSetPanelPluginRegistrant` lets Windows panels use the
  app's other plugins.
- Linux support: tray icons (StatusNotifierItem) with native menus over
  D-Bus, like tray_manager. No packages for users to install. Linux has no
  panels: items with a panel show their menu.
- `MenubarIcon.sfSymbol(..., linuxName:)` names the icon to show on Linux.
- Panels draw a fresh frame each time they are shown.

## 0.1.1

- README images load from GitHub, so they show on pub.dev.

## 0.1.0

First release.

- Menu bar items with an SF Symbol, your own logo (asset, file, or drawn in
  code with `MenubarIcon.draw`), or image bytes, a title, a tooltip
  and a required VoiceOver label.
- Native menus whose items take Dart callbacks: actions, separators, headers,
  submenus, palettes, checkmarks, shortcuts, badges and subtitles, with
  fallbacks before macOS 14.
- Optional panels drawn with Flutter in a native popover, running in their own
  engine, with messages between the app and the panel.
- The app keeps running when its main window closes; the Dock icon brings the
  window back.
- `MenubarApp.showMainWindow`, `quit`, `setKeepRunning` and `setShowInDock`.
- Removed panels keep their engine for reuse; `MenubarApp.releaseUnusedPanels`
  shuts the waiting engines down.
- Panels pause their animations while hidden; `MenubarPanelHost.visible`
  tells a panel whether its popover is on screen.
