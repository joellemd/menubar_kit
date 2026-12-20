## 0.2.0

- Linux support: tray icons (StatusNotifierItem) with native menus over
  D-Bus, and Flutter panels in a borderless window next to the icon. No
  packages for users to install.
- `startMenubarPanel(args, panels)`: on Linux every panel engine starts at
  `main()`; call it first thing in `main` to hand it to its panel.
- `MenubarIcon.sfSymbol(..., linuxName:)` names the icon to show on Linux.
- On Linux, `runMenubarPanel` paints a light or dark rounded background.
- `menubar_kit_plugin_set_panel_plugin_registrant` lets Linux panels use the
  app's other plugins.
- `MenubarPanel.linuxMenuTitle`: on Linux, panel items get an "Open panel"
  menu entry, since Ubuntu's tray opens the menu on every click.
- Panels draw a fresh frame each time they are shown.
- On Linux, a panel window opens once its first frame is drawn, so panels
  that start on first open are no longer empty.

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
