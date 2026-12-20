import 'dart:async';
import 'dart:ui' show Size, VoidCallback;

import 'channel.dart';
import 'events.dart';
import 'icon.dart';
import 'menu.dart';

enum MenubarPanelBehavior {
  /// Closes when the user clicks anywhere outside it.
  transient,

  /// Closes when the user clicks in another app's window.
  semitransient,

  /// Closes only when your code closes it.
  applicationDefined,
}

/// Optional: a popover under the item whose content is a Flutter widget tree.
/// On Linux it is a borderless window next to the tray icon.
///
/// The panel runs in its own Flutter engine, started at [entrypoint]: a
/// top-level function in `lib/main.dart` marked `@pragma('vm:entry-point')`
/// that calls [runMenubarPanel]. On Linux, also list it in
/// [startMenubarPanel] at the top of `main`.
class MenubarPanel {
  const MenubarPanel({
    required this.entrypoint,
    this.size = const Size(360, 480),
    this.behavior = MenubarPanelBehavior.transient,
    this.preload = true,
    this.animates = true,
    this.activatesApp = true,
    this.linuxMenuTitle = 'Open panel',
  });

  final String entrypoint;
  final Size size;
  final MenubarPanelBehavior behavior;

  /// Start the panel's engine when the item is created, so the first open is
  /// instant. Otherwise it starts on first open.
  final bool preload;
  final bool animates;

  /// Make the app active when the panel opens, so text fields get keyboard
  /// focus. In an app with a main window this also brings that window forward.
  /// macOS only: on Linux the panel is a window of its own and always takes
  /// focus.
  final bool activatesApp;

  /// Linux only: the title of a menu entry that opens the panel, added at
  /// the top of the item's menu. Ubuntu's tray opens the menu on every
  /// click, so without it a tray click cannot open the panel. null leaves
  /// it out, for menus that already have their own entry.
  final String? linuxMenuTitle;

  Map<String, Object?> toMap() => {
        'entrypoint': entrypoint,
        'width': size.width,
        'height': size.height,
        'behavior': behavior.name,
        'preload': preload,
        'animates': animates,
        'activatesApp': activatesApp,
        if (linuxMenuTitle != null) 'linuxMenuTitle': linuxMenuTitle,
      };
}

/// An item in the macOS menu bar, or in the system tray on Linux.
///
/// ```dart
/// final item = await MenubarItem.create(
///   icon: const MenubarIcon.sfSymbol('server.rack'),
///   label: 'VM Manager',
///   menu: [
///     MenubarMenuAction('Stop primary', onSelected: () => stop('primary')),
///     const MenubarMenuSeparator(),
///     MenubarMenuAction('Quit', onSelected: MenubarApp.quit),
///   ],
/// );
/// ```
///
/// Clicks: with a [panel], left click opens it and right click opens the
/// menu. With [onClick], left click calls it and right click opens the menu.
/// Otherwise both clicks open the menu.
class MenubarItem {
  MenubarItem._({
    required this.id,
    required MenubarIcon? icon,
    required String label,
    required String? title,
    required String? tooltip,
    required List<MenubarMenuEntry> menu,
    required this.onClick,
    required this.panel,
  })  : _icon = icon,
        _label = label,
        _title = title,
        _tooltip = tooltip,
        _menu = menu {
    _subscription = _channel.events
        .where((event) => event.itemId == id)
        .listen(_onEvent);
  }

  static final _channel = MenubarChannel.instance;
  static int _created = 0;

  final String id;
  final VoidCallback? onClick;
  final MenubarPanel? panel;

  MenubarIcon? _icon;
  String _label;
  String? _title;
  String? _tooltip;
  List<MenubarMenuEntry> _menu;
  MenuEncoder _encoder = MenuEncoder();
  late final StreamSubscription<MenubarEvent> _subscription;

  /// Adds an item to the menu bar.
  ///
  /// [label] is required: it is what VoiceOver says for the item and the
  /// default tooltip. Give an [icon], a [title], or both.
  ///
  /// [id] is only needed to keep the same item across hot restarts or to tell
  /// items apart in [events]. Creating an id that exists updates that item.
  static Future<MenubarItem> create({
    required String label,
    MenubarIcon? icon,
    String? title,
    String? tooltip,
    List<MenubarMenuEntry> menu = const [],
    VoidCallback? onClick,
    MenubarPanel? panel,
    String? id,
  }) async {
    assert(label.trim().isNotEmpty, 'label is read by VoiceOver; it cannot be empty.');
    assert(icon != null || title != null, 'Give the item an icon, a title, or both.');
    final item = MenubarItem._(
      id: id ?? 'item${_created++}',
      icon: icon,
      label: label,
      title: title,
      tooltip: tooltip,
      menu: menu,
      onClick: onClick,
      panel: panel,
    );
    await item._send('createItem');
    return item;
  }

  /// Text next to the icon, for example a count or a timer. null removes it.
  Future<void> setTitle(String? title) {
    _title = title;
    return _send('updateItem');
  }

  Future<void> setIcon(MenubarIcon? icon) {
    _icon = icon;
    return _send('updateItem');
  }

  /// What VoiceOver says. Change it when the icon or title changes meaning.
  Future<void> setLabel(String label) {
    _label = label;
    return _send('updateItem');
  }

  Future<void> setTooltip(String? tooltip) {
    _tooltip = tooltip;
    return _send('updateItem');
  }

  /// Replaces the menu. Cheap enough to call whenever your data changes.
  Future<void> setMenu(List<MenubarMenuEntry> menu) {
    _menu = menu;
    return _send('updateItem');
  }

  /// Opens the item's menu. macOS only: on Linux the tray opens menus itself
  /// and apps cannot open one from code.
  Future<void> showMenu() => _channel.invoke<void>('showMenu', {'id': id});

  Future<void> remove() async {
    await _subscription.cancel();
    await _channel.invoke<void>('removeItem', {'id': id});
  }

  Future<void> openPanel() => _channel.invoke<void>('openPanel', {'id': id});
  Future<void> closePanel() => _channel.invoke<void>('closePanel', {'id': id});
  Future<void> togglePanel() =>
      _channel.invoke<void>('togglePanel', {'id': id});

  /// Data sent by the panel with [MenubarPanelHost.sendToApp].
  Stream<Object?> get panelMessages => _channel.messages
      .where((message) => message.from == id)
      .map((message) => message.data);

  /// Sends data to the panel ([MenubarPanelHost.messages]).
  Future<bool> sendToPanel(Object? data) async =>
      await _channel.invoke<bool>('send', {'to': id, 'data': data}) ?? false;

  /// Every event for this item. Menu callbacks already cover most needs.
  Stream<MenubarEvent> get events =>
      _channel.events.where((event) => event.itemId == id);

  void _onEvent(MenubarEvent event) {
    switch (event) {
      case MenubarMenuSelected(:final entryId):
        _encoder.actions[entryId]?.call();
      case MenubarPaletteChanged(:final paletteId, :final selectedIds):
        _encoder.palettes[paletteId]?.call(selectedIds);
      case MenubarClicked(button: MenubarMouseButton.left):
        if (panel == null) onClick?.call();
      default:
        break;
    }
  }

  Future<void> _send(String method) async {
    final encoder = MenuEncoder();
    final menu = <Map<String, Object?>>[];
    for (final entry in _menu) {
      menu.add(await entry.encode(encoder));
    }
    _encoder = encoder;

    final hasMenu = _menu.isNotEmpty;
    final String leftClick;
    if (panel != null) {
      leftClick = 'panel';
    } else if (onClick != null) {
      leftClick = 'event';
    } else {
      leftClick = 'menu';
    }

    await _channel.invoke<void>(method, {
      'id': id,
      'config': {
        'accessibilityLabel': _label,
        if (_icon != null) 'icon': await _icon!.toMap(),
        if (_title != null) 'title': _title,
        'tooltip': _tooltip ?? _label,
        'leftClick': leftClick,
        'rightClick': hasMenu ? 'menu' : leftClick,
        'menu': menu,
        if (panel != null) 'panel': panel!.toMap(),
      },
    });
  }
}

/// App-wide helpers for menu bar apps.
class MenubarApp {
  MenubarApp._();

  /// Brings the app's main window to the front, reopening it if it was
  /// closed.
  static Future<void> showMainWindow() =>
      MenubarChannel.instance.invoke<void>('showMainWindow');

  /// Quits the app, which also removes its menu bar items.
  static Future<void> quit() => MenubarChannel.instance.invoke<void>('quit');

  /// On by default once an item exists: closing the main window no longer
  /// quits the app, so its menu bar items keep running. Clicking the Dock
  /// icon (macOS), or calling [showMainWindow], brings the window back. On
  /// Linux, closing the window hides it.
  /// Pass false to let the app quit when its window closes.
  static Future<void> setKeepRunning(bool enabled) =>
      MenubarChannel.instance.invoke<void>('setKeepRunning', {'enabled': enabled});

  /// Shuts down the engines of panels whose items were removed, and returns
  /// how many there were.
  ///
  /// Removing an item keeps its panel's engine so the next panel with the
  /// same entrypoint opens instantly and reuses it instead of starting a
  /// new one. Call this when those panels will not come back, to give
  /// their memory back (some of it stays with Flutter).
  static Future<int> releaseUnusedPanels() async =>
      await MenubarChannel.instance.invoke<int>('releaseUnusedPanels') ?? 0;

  /// false turns the app into a menu-bar-only app: no Dock icon and no app
  /// menu. true brings them back. Takes effect immediately. Does nothing on
  /// Linux, which has no Dock icon.
  static Future<void> setShowInDock(bool show) =>
      MenubarChannel.instance.invoke<void>('setShowInDock', {'show': show});
}
