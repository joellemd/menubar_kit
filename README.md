# menubar_kit

Menu bar items for Flutter apps on macOS, and tray icons on Windows and
Linux: native menus that take Dart callbacks, and optional panels drawn
entirely with Flutter widgets (macOS and Windows).

![Four menu bar panels built with menubar_kit: a status center, a list of virtual machines, a music player and a system monitor](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/hero.png)

```dart
await MenubarItem.create(
  icon: const MenubarIcon.sfSymbol('server.rack'),
  label: 'VM Manager',
  menu: [
    MenubarMenuAction('Stop primary', onSelected: () => stop('primary')),
    const MenubarMenuSeparator(),
    MenubarMenuAction('Quit', onSelected: MenubarApp.quit),
  ],
);
```

## Features

- **Native menus with callbacks.** Every menu item says what it does, right
  where it is declared. No ids, no event plumbing.
- **Modern macOS menus.** Section headers, badges, icon palettes and
  subtitles on macOS 14+, with fallbacks on older versions.
- **Flutter panels.** A click opens a native popover (arrow, rounded corners,
  system blur) whose content is your own widget tree.
- **Keeps running.** Closing the main window no longer quits the app, so its
  menu bar items stay. Clicking the Dock icon brings the window back.
- **Accessible by default.** Every item requires a VoiceOver label.
- **Windows and Linux too.** The same Dart code shows a tray icon with a
  native menu. Windows also opens panels in a window next to the icon. See
  [Windows](#windows) and [Linux](#linux).

## Screenshots

Every panel below is a Flutter widget tree inside a native macOS popover.
The charts, the vinyl disc, the waveform and the status dots are drawn with
`CustomPainter`.

### Status Center: tabs, cards, switches and a gauge

![Status Center panel](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/status_panel.png)

### Instances: a list of virtual machines with live usage bars

![Instances panel](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/instances_panel.png)

### Now Playing: a hand-drawn disc and a waveform scrubber

![Now Playing panel](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/now_playing_panel.png)

### System: a live line chart, a donut, a battery gauge and network bars

![System panel](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/system_panel.png)

### Native menu and custom logos

| Native right-click menu | Menu bar icons: two asset logos, a logo drawn in code, an SF Symbol |
| --- | --- |
| ![Native menu](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/native_menu.png) | ![Menu bar icons](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/menu_bar_icons.png) |

## Contents

- [Requirements](#requirements)
- [Installation](#installation)
- [Menu bar items](#menu-bar-items)
- [Menus](#menus)
- [Icons](#icons)
- [Clicks](#clicks)
- [Panels](#panels)
- [App behavior](#app-behavior)
- [Accessibility](#accessibility)
- [API reference](#api-reference)
- [Linux](#linux)
- [Windows](#windows)
- [Memory use](#memory-use)
- [Limitations](#limitations)
- [Example app](#example-app)

## Requirements

| | Minimum |
| --- | --- |
| Platform | macOS, Linux, Windows |
| macOS | 10.15 (SF Symbols need 11; section headers, badges and palettes need 14; subtitles need 14.4) |
| Linux | A desktop with a StatusNotifierItem tray: Ubuntu, KDE Plasma, Cinnamon, XFCE, Budgie and others. Plain GNOME needs the [AppIndicator extension](https://extensions.gnome.org/extension/615/appindicator-support/), which Ubuntu includes. No packages to install. |
| Windows | Windows 10 or 11 |
| Flutter | 3.19 |
| Dart | 3.3 |

## Installation

```yaml
dependencies:
  menubar_kit: ^0.2.0
```

That is all for menu bar items and menus. Panels need one extra function,
described under [Panels](#panels).

## Menu bar items

Create an item once, for example at startup or in your root widget's
`initState`, and keep the returned object with the rest of your state:

```dart
final item = await MenubarItem.create(
  icon: const MenubarIcon.sfSymbol('server.rack'),
  label: 'VM Manager',            // required: read by VoiceOver, and the tooltip
  title: '2 running',            // optional text next to the icon
  menu: [...],
);
```

| Parameter | What it does |
| --- | --- |
| `label` | Required. What VoiceOver says for the item; also the default tooltip. |
| `icon` | The image in the menu bar. Give an icon, a `title`, or both. |
| `title` | Text next to the icon, such as a count or a timer. |
| `tooltip` | Shown on hover. Defaults to `label`. |
| `menu` | The native menu. See [Menus](#menus). |
| `onClick` | Called on left click instead of opening the menu. |
| `panel` | A Flutter panel opened on left click. See [Panels](#panels). |
| `id` | Only needed to tell items apart in `events`. Creating an existing id updates that item, so hot restart does not duplicate items. |

Change the item whenever your data changes. Each call is cheap enough to run
every second:

```dart
await item.setTitle('3 running');   // null removes the title
await item.setIcon(const MenubarIcon.sfSymbol('server.rack', weight: MenubarSymbolWeight.bold));
await item.setLabel('VM Manager, 3 instances running');
await item.setMenu(buildMenu(instances));
await item.remove();
```

## Menus

A menu is a list of entries. Callbacks run in your app's normal Dart code, so
they can use your services, state management and plugins directly.

```dart
List<MenubarMenuEntry> buildMenu(List<Instance> instances) => [
  const MenubarMenuHeader('Instances'),
  for (final instance in instances)
    MenubarMenuAction(
      instance.name,
      subtitle: instance.state,
      checked: instance.isRunning,
      onSelected: () => toggle(instance),
    ),
  const MenubarMenuSeparator(),
  MenubarSubmenu('More', [
    MenubarMenuAction('Open VM Manager', onSelected: MenubarApp.showMainWindow),
    MenubarMenuAction('Check for updates', onSelected: checkUpdates, badge: const MenubarBadge.updates(1)),
  ]),
  MenubarMenuAction('Quit', onSelected: MenubarApp.quit, shortcut: const MenubarShortcut('q')),
];
```

### Entries

| Entry | Use |
| --- | --- |
| `MenubarMenuAction(title, onSelected: ...)` | A clickable item. Without `onSelected` (or an `id` to watch in `events`) it is shown dimmed, like a label. |
| `MenubarMenuSeparator()` | A divider line. |
| `MenubarMenuHeader(title)` | A section heading. |
| `MenubarSubmenu(title, entries)` | A nested menu. |
| `MenubarPalette(title, options, onChanged: ...)` | A row of icons to pick from, such as tags or colors. |

### Options on `MenubarMenuAction`

| Option | Effect |
| --- | --- |
| `subtitle` | A second line under the title. |
| `icon` | An image before the title. |
| `checked` | Shows a checkmark. |
| `enabled` | `false` dims the item. |
| `shortcut` | `MenubarShortcut('s')` shows ⌘S and triggers it while the menu is open. Add `modifiers: {MenubarModifier.command, MenubarModifier.shift}` for others. |
| `badge` | `MenubarBadge.count(3)`, `.text('Pro')`, `.newItems(n)`, `.alerts(n)` or `.updates(n)`. |
| `tooltip` | Shown on hover. |

### Palettes

```dart
MenubarPalette(
  'Tag',
  const [
    MenubarPaletteOption('Work', MenubarIcon.sfSymbol('briefcase'), selected: true),
    MenubarPaletteOption('Home', MenubarIcon.sfSymbol('house')),
  ],
  selection: MenubarPaletteSelection.single,   // or .multiple, .momentary
  onChanged: (selected) => setTag(selected.first),
)
```

`onChanged` receives the ids of the selected options. An option's id
defaults to its title.

### macOS version support

| Feature | macOS 14+ | Older macOS |
| --- | --- | --- |
| Section headers | Native header | Dimmed bold item |
| Badges | Shown | Not shown |
| Palettes | Row of icons | Ordinary submenu |
| Subtitles (14.4+) | Second line | Used as the tooltip |

## Icons

| Constructor | Use |
| --- | --- |
| `MenubarIcon.sfSymbol('name', pointSize: 15, weight: ...)` | Any [SF Symbol](https://developer.apple.com/sf-symbols/). Adapts to light and dark menu bars. |
| `MenubarIcon.asset('assets/icon.png', template: true)` | An image from your assets. |
| `MenubarIcon.bytes(pngBytes, template: true)` | Image data you already have in memory. |
| `MenubarIcon.file('/path/logo.pdf', template: true)` | An image file on disk. |
| `MenubarIcon.draw((canvas, size) {...})` | A logo or badge drawn in code. |

### Your own logo

Any of these work for a custom logo:

```dart
// Bundled with the app (add it under `flutter: assets:` in pubspec.yaml).
MenubarIcon.asset('assets/logo.png')

// A file on disk, for example one the user picked.
MenubarIcon.file('/Users/me/Pictures/logo.pdf')

// Drawn in code, in points; rendered at 2x for Retina.
MenubarIcon.draw((canvas, size) {
  canvas.drawCircle(size.center(Offset.zero), 7, Paint()..color = const Color(0xFF000000));
})

// A colored logo, kept exactly as designed.
MenubarIcon.asset('assets/logo_color.png', template: false)
```

Tips for a logo that looks native:

- **Size**: the icon is scaled to 18 pt tall, keeping its aspect ratio. For a
  PNG, export it at 36 px tall (2x) so it is sharp on Retina displays. A PDF
  stays sharp at any size.
- **Template or color**: with `template: true` (the default), only the
  shape's transparency is used and macOS paints it black or white to match
  the menu bar, like the system icons. Draw it as a black shape on a
  transparent background. Use `template: false` for a colored logo; it is
  shown as-is, so check it on both light and dark menu bars.
- **Logo and text**: combine `icon` with `title` to show both.

## Clicks

| Item has | Left click | Right click |
| --- | --- | --- |
| Only a `menu` | Opens the menu | Opens the menu |
| `onClick` | Calls `onClick` | Opens the menu |
| `panel` | Opens the panel | Opens the menu |

If an item has no menu, right click does the same as left click.
Control-click counts as a right click. Open things from code with
`item.showMenu()`, `item.openPanel()`, `item.closePanel()` and
`item.togglePanel()`.

## Panels

A panel is a popover under the menu bar icon whose content is a Flutter
widget tree: tabs, cards, charts, animations, anything you can build in
Flutter. macOS draws the frame around it (arrow, rounded corners, blur), and
the Flutter background is transparent so that frame shows through.

### 1. Add an entry point

Each panel runs in its own Flutter engine, which starts from a top-level
function. It must be in `lib/main.dart` and marked as an entry point:

```dart
@pragma('vm:entry-point')
void instancesPanel() => runMenubarPanel(const InstancesPanel());
```

### 2. Attach it to an item

```dart
final item = await MenubarItem.create(
  icon: const MenubarIcon.sfSymbol('server.rack'),
  label: 'VM Manager',
  panel: const MenubarPanel(entrypoint: 'instancesPanel', size: Size(380, 520)),
  menu: [MenubarMenuAction('Quit', onSelected: MenubarApp.quit)],
);
```

### 3. Connect the panel to your app

The panel shares no variables with the app, because it runs in a separate
engine. The recommended pattern: **the app owns the data and does the work;
the panel shows the data and asks the app to act.**

In the app:

```dart
// Send data to the panel whenever it changes, and when the panel opens.
Future<void> pushState() => item.sendToPanel({'instances': await vms.list()});

item.events.listen((event) {
  if (event is MenubarPanelOpened) pushState();
});

// Act on requests from the panel.
item.panelMessages.listen((message) async {
  if (message is Map && message['action'] == 'stop') {
    await vms.stop(message['name'] as String);
    await pushState();
  }
});
```

In the panel:

```dart
final host = MenubarPanelHost.instance;

host.messages.listen((data) => setState(() => instances = (data as Map)['instances']));
host.sendToApp({'action': 'stop', 'name': 'primary'});
```

Messages can contain `null`, `bool`, `num`, `String`, `Uint8List`, and `List`
or `Map` of those.

### Panel options

| `MenubarPanel` option | Default | Effect |
| --- | --- | --- |
| `entrypoint` | required | The entry-point function's name. |
| `size` | 360×480 | The panel's size. Change it later with `MenubarPanelHost.instance.setSize(...)`. |
| `behavior` | `transient` | `transient` closes on any outside click, `semitransient` on clicks in other apps, `applicationDefined` only from code. |
| `preload` | `true` | Starts the panel's engine with the item so the first open is instant. `false` starts it on first open. |
| `activatesApp` | `true` | Makes the app active when the panel opens, so text fields get keyboard focus. In an app with a visible main window, this also brings that window forward. |
| `animates` | `true` | Animates opening and closing. |

### Long content and scrolling

The panel has the fixed size you give it, and Flutter does not scroll on its
own. If the content can grow (a list of instances, a log), put it in a
scrolling widget such as `ListView` or `SingleChildScrollView`, or Flutter
draws its overflow warning stripes. Keep headers and buttons outside the
scrolling part so they stay visible:

```dart
Column(children: [
  const Text('Instances'),
  Expanded(child: ListView(children: rows)),   // scrolls
  FilledButton(onPressed: launch, child: const Text('Launch')),
])
```

Native menus need nothing: macOS adds scroll arrows when a menu is taller
than the screen. Very long titles make the menu wider, so shorten them in
Dart before passing them in.

### Inside the panel: `MenubarPanelHost`

| Member | What it does |
| --- | --- |
| `sendToApp(data)` | Sends data to `item.panelMessages`. |
| `messages` | Data from `item.sendToPanel`. |
| `opened`, `closed` | Fire when the popover opens and closes. |
| `visible` | Whether the popover is on screen. Animations pause on their own while it is hidden; use this to pause timers and polling too. |
| `setSize(size)` | Resizes the popover. |
| `close()` | Closes the popover. |
| `id` | The id of the item this panel belongs to. It can change when a removed panel's engine is reused for a new item. |

### Using other plugins in a panel

A panel can always use menubar_kit itself. To use your app's other plugins
(for example shared_preferences or url_launcher), add this to
`macos/Runner/MainFlutterWindow.swift`, before `super.awakeFromNib()`:

```swift
import menubar_kit

MenubarKitPlugin.registerPanelPlugins = { registry in
  RegisterGeneratedPlugins(registry: registry)
}
```

On Windows, add this to `windows/runner/flutter_window.cpp`, at the start of
`FlutterWindow::OnCreate`:

```cpp
#include <menubar_kit/menubar_kit_plugin_c_api.h>

MenubarKitPluginSetPanelPluginRegistrant(RegisterPlugins);
```

### Why a panel runs in its own engine

On macOS, every Flutter view on screen belongs to an engine: the engine runs
your Dart code and draws into that view. Your app's engine is already busy
drawing the main window, and a panel needs a view of its own inside the
popover. There are three ways to get one:

| Approach | Why menubar_kit does not use it (yet) |
| --- | --- |
| Move the app's only view into the popover | Works only for apps with no main window: the window would go blank while the panel is open. |
| One engine drawing several views ("multi-view") | The right long-term answer. Flutter's official windowing API for it is still experimental: as of Flutter 3.50 it needs the main channel and `flutter config --enable-windowing`. The engine underneath can be put into multi-view mode on stable, but only by changing how each app creates its engine in native code, which would undo the "just add the dependency" setup. |
| **A second engine for the panel** | **Works today on stable Flutter, alongside a normal main window.** |

So each panel gets its own engine, started from the entry point you write in
`lib/main.dart`. What follows from that:

- **Separate state.** The panel's Dart code runs in its own isolate, so it
  shares no variables, singletons or providers with the app. That is why the
  app and the panel talk with `sendToPanel` / `sendToApp`, and why the
  recommended pattern keeps the data and the work in the app.
- **An entry point.** A new engine has to start somewhere other than
  `main()`, so each panel names a function marked
  `@pragma('vm:entry-point')`.
- **Plugins are registered per engine.** menubar_kit registers itself in
  every panel. Other plugins need the one-line `registerPanelPlugins` setup.
- **Memory.** Each running engine costs extra memory. Use `preload: false`
  to start a panel's engine only when it first opens.
- **Isolation has an upside.** An uncaught error or heavy work in the
  panel's Dart code does not stop the app's Dart code, and the other way
  round. Both still live in one process, so a native crash affects both.

When Flutter's windowing API reaches the stable channel, menubar_kit can
move panels onto the app's own engine. The Dart API is designed so that apps using
it would not need to change.

## App behavior

| Call | Effect |
| --- | --- |
| *(automatic)* | Once an item exists, closing the main window no longer quits the app. Clicking the Dock icon brings the window back. |
| `MenubarApp.setKeepRunning(false)` | Goes back to quitting when the window closes. |
| `MenubarApp.showMainWindow()` | Brings the main window to the front, reopening it if it was closed. |
| `MenubarApp.quit()` | Quits the app, which removes its menu bar items. |
| `MenubarApp.setShowInDock(false)` | Turns the app into a menu-bar-only app: no Dock icon and no app menu. |
| `MenubarApp.releaseUnusedPanels()` | Shuts down the engines of removed panels, which are otherwise kept for reuse. See [Memory use](#memory-use). |

For an app that never shows a Dock icon, even during launch, add this to
`macos/Runner/Info.plist` instead of calling `setShowInDock(false)`:

```xml
<key>LSUIElement</key>
<true/>
```

## Accessibility

- Every item needs a `label`. It is what VoiceOver says, so describe the
  state as well as the name, for example `'VM Manager, 2 instances running'`,
  and update it with `setLabel` when the state changes.
- Menu items are read by their titles. Palette options are read by theirs.
- Menus are native, so keyboard navigation and VoiceOver work in them
  without extra code.
- Panel content follows Flutter's usual accessibility rules: label icon-only
  buttons and custom widgets with `Semantics` or `tooltip`.

## API reference

| Type | Purpose |
| --- | --- |
| `MenubarItem` | Creates, updates and removes a menu bar item, and opens its menu or panel. |
| `MenubarIcon` | `sfSymbol`, `asset`, `file`, `draw` or `bytes`. |
| `MenubarMenuAction`, `MenubarMenuSeparator`, `MenubarMenuHeader`, `MenubarSubmenu`, `MenubarPalette` | Menu entries. |
| `MenubarShortcut`, `MenubarBadge`, `MenubarPaletteOption` | Details of menu entries. |
| `MenubarPanel` | Configuration of an item's Flutter panel. |
| `runMenubarPanel`, `MenubarPanelHost` | Used inside a panel. |
| `MenubarApp` | Main window, Dock icon, keep-running, quit and releasing unused panel engines. |
| `MenubarEvent` and subclasses | Every click, selection and open/close, from `item.events`. Most apps never need these. |

## Linux

The same Dart code runs on Linux, as a standard tray icon with a native
menu, like [tray_manager](https://pub.dev/packages/tray_manager). Items
appear in the system tray as a
[StatusNotifierItem](https://www.freedesktop.org/wiki/Specifications/StatusNotifierItem/),
the standard Ubuntu, KDE and most other desktops use, with the menu
published over D-Bus. menubar_kit talks to D-Bus through GLib, which Flutter
already uses, so your users install nothing extra.

Linux has no panels: a click on an item with a panel opens its menu, and
`openPanel` does nothing. Give such items a menu.

### Setup

Give SF Symbols a Linux icon. SF Symbols exist only on macOS, so name an
icon from the user's icon theme as well:

```dart
const MenubarIcon.sfSymbol('server.rack', linuxName: 'network-server')
```

Names follow the
[freedesktop icon naming spec](https://specifications.freedesktop.org/icon-naming-spec/latest/).
Asset, file, byte and drawn icons need nothing: they work everywhere.

### What works on Linux

| Feature | Linux |
| --- | --- |
| Icon, tooltip, label | Yes. The `title` next to the icon shows on Ubuntu and other trays that support it; KDE shows it in the tooltip. |
| Template icons | Drawn in white, to suit the dark panels of Ubuntu and most desktops. Use `template: false` for a colored logo. |
| Menus, separators, submenus, checkmarks, icons | Yes |
| Section headers | A dimmed item |
| Palettes | A submenu of choices, with radio or check marks |
| Shortcuts | Shown next to the item, with Ctrl in place of ⌘. Not triggered by the keyboard. |
| Badges, subtitles, menu item tooltips | Not shown |
| Clicks | The tray opens the menu. `onClick` is called where the tray allows it: on a single click on KDE, on a double or middle click on Ubuntu. |
| `item.showMenu()` | Does nothing: trays open menus themselves |
| Panels | Not on Linux. Items with a panel show their menu. |
| Keep running | Closing the main window hides it while the app has items |
| `setShowInDock` | Does nothing: Linux has no Dock icon |

### Trying it

```sh
cd example
flutter create --platforms=linux .   # adds the Linux runner once
flutter run -d linux
```

## Windows

The same Dart code runs on Windows. Items appear in the taskbar's
notification area, with a native Win32 menu. Nothing to install.

### Setup

Nothing beyond macOS: the same panels and entrypoints work.

SF Symbols do not exist on Windows: an item with one shows the app's own
icon in the tray, and menu entries with one show no icon. For your own icon,
use an asset, file, byte or drawn icon.

### What works on Windows

| Feature | Windows |
| --- | --- |
| Icon, tooltip, label | Yes. Windows has no text next to tray icons, so `title` is not shown. |
| Template icons | Drawn in white on a dark taskbar and black on a light one, and redrawn when that setting changes. Use `template: false` for a colored logo. |
| Menus, separators, submenus, checkmarks, icons | Yes |
| Section headers | A dimmed item |
| Palettes | A submenu of choices, with radio or check marks |
| Shortcuts | Shown next to the item, with Ctrl in place of ⌘. Not triggered by the keyboard. |
| Badges, subtitles, menu item tooltips | Not shown |
| `item.showMenu()` | Yes |
| Left click with `onClick` or a panel | Yes, on a single click. A right click opens the menu. |
| Panels | Basic: a borderless window next to the icon, closed by clicking elsewhere |
| Keep running | Closing the main window hides it while the app has items |
| `setShowInDock`, `activatesApp` | Do nothing: the tray icon is separate from the taskbar button, and the panel window always takes focus |

### Panels on Windows

A panel opens as a borderless window above the tray icon (or next to it,
for a taskbar on another edge of the screen), with rounded corners on
Windows 11. It closes when it loses focus, unless its behavior is
`applicationDefined`. `runMenubarPanel` paints a light or dark background
behind your widgets to match the system setting.

### Trying it

```sh
cd example
flutter create --platforms=windows .   # adds the Windows runner once
flutter run -d windows
```

Set `MENUBAR_KIT_LOG=1` before running to print what the plugin does
(clicks, menus, panels) to the console.

## Memory use

Measured on macOS with the example app in a release build on a Mac with 24 GB of
memory, using the Memory column of Activity Monitor. The main window was open
throughout, and each reading was taken after the app had settled for 15 to
30 seconds. The example's main window has buttons that switch between these
setups, so you can repeat the test. For setup 1, press "Release unused
panels" after "No items", so that no engine is left waiting for reuse.

| Setup | Memory | Change |
| --- | --- | --- |
| 1. No menu bar items | 72.7 MB | baseline |
| 2. One item with a native menu | 73.3 MB | +0.6 MB |
| 3. One item with a panel, engine started, never opened | 80.8 MB | +8.1 MB |
| 4. Four items with panels, each opened once | 249.2 MB | +176.5 MB, about 42 MB per panel |
| 5. All items removed, engines kept for reuse | 241.6 MB | 7.6 MB given back |
| 6. `MenubarApp.releaseUnusedPanels()` | 123.3 MB | 118.3 MB given back, about 30 MB per engine |

![Activity Monitor readings for each setup](https://raw.githubusercontent.com/joellemd/menubar_kit/main/doc/screenshots/memory_activity_monitor.png)

What this means:

- **Items and native menus are practically free.** Use as many as you need.
- **A panel's engine costs about 8 MB while it waits.** That is the cost of
  `preload: true` before the panel is ever shown.
- **A panel that has been shown costs about 40 MB.** Drawing it the first
  time sets up its rendering resources, and they stay while the item exists.
  The example's panels also run animations and timers, so simpler panels may
  cost less.
- **A removed panel keeps its engine for reuse.** Shutting a Flutter engine
  down leaves part of its memory behind inside Flutter, so menubar_kit does
  not shut it down. The next item with the same panel entry point gets that
  engine back. The panel's Dart state comes back with it, so reset what
  you need when `MenubarPanelHost.instance.opened` fires. A reused panel can
  read its new item's id from `MenubarPanelHost.instance.id`.
- **Hidden panels are paused.** While a popover is closed, and while an
  engine waits for reuse, the panel's animations stop. Pause your own timers
  and polling as well with `MenubarPanelHost.instance.visible`.
- **To get the memory back,** call `MenubarApp.releaseUnusedPanels()` once
  you will not recreate those panels. It shuts the waiting engines down.

Creating and removing the same four panels repeatedly, in one run of the app:

| Cycle | Four panels open | After removing them |
| --- | --- | --- |
| 1 | 251.0 MB | 242.8 MB |
| 2 | 261.7 MB | 258.0 MB |
| 3 | 280.5 MB | 271.8 MB |
| 4 | 299.4 MB | 288.9 MB |
| then `releaseUnusedPanels()` | | 157.9 MB |

Each cycle still adds about 15 MB, roughly 4 MB per panel, even though the
engines are reused. An app that creates its items once and then changes them
with the setters is not affected. Avoid removing and recreating panel items
over and over; hide a panel's content or swap its menu instead.

To keep memory low: use native menus where a panel is not needed, use one
panel rather than several, and keep `preload: false` for panels people open
rarely.

## Limitations

- **Quitting removes the items.** A menu bar item belongs to the app's
  process. Closing the window keeps it; quitting does not. Apps that keep an
  icon after quitting use a separate helper app, which this package does not
  provide.
- **Panels have their own state.** Each panel runs in its own Flutter engine,
  so it shares no Dart objects with the app. Use messages, as shown above.
- **Panel entry points must be in `lib/main.dart`.**
- **Panels have a fixed size** until you call `setSize`. They do not grow to
  fit their content automatically.
- **Memory.** Each panel that has been shown costs about 40 MB. A removed
  panel's engine is kept for reuse until you call
  `MenubarApp.releaseUnusedPanels()`, and each remove-and-recreate adds about
  4 MB per panel. See [Memory use](#memory-use).
- **Panels on Windows are basic.** A plain window next to the icon, with no
  arrow or blur.
- **No panels on Linux.** Linux items are tray icons with a menu. See
  [Linux](#linux).
- **On Linux, the tray decides how items look.** Plain GNOME shows no tray
  without the AppIndicator extension.

## Example app

The [example](example/) shows a status panel with tabs, a scan card,
switches and a health gauge, all in Flutter, plus a native right-click menu.
It also has the three showcase panels from the screenshots, and buttons that
switch between the setups measured under [Memory use](#memory-use).

```sh
cd example
flutter run -d macos

# Linux or Windows: add the runner once, then run
flutter create --platforms=linux .     # or --platforms=windows
flutter run -d linux                   # or -d windows
```

## License

MIT
