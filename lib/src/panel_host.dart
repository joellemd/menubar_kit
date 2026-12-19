import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/widgets.dart';

import 'channel.dart';
import 'events.dart';

/// Starts a panel. Call it from the panel's entrypoint in `lib/main.dart`:
///
/// ```dart
/// @pragma('vm:entry-point')
/// void statusPanel() => runMenubarPanel(const StatusPanel());
/// ```
///
/// The panel's background is transparent, so the popover's native material
/// shows through. Paint your own background only where you want one.
///
/// While the popover is closed, animations in the panel are paused (the
/// panel is wrapped in a [TickerMode]). Pause your own timers too with
/// [MenubarPanelHost.visible].
void runMenubarPanel(Widget panel) {
  WidgetsFlutterBinding.ensureInitialized();
  final visible = MenubarChannel.instance.visible;
  runApp(ValueListenableBuilder<bool>(
    valueListenable: visible,
    builder: (context, isVisible, child) =>
        TickerMode(enabled: isVisible, child: child!),
    child: panel,
  ));
}

/// Used from inside a panel to talk to the app and control the popover.
class MenubarPanelHost {
  MenubarPanelHost._();

  static final MenubarPanelHost instance = MenubarPanelHost._();

  final _channel = MenubarChannel.instance;

  /// The id of the status item this panel belongs to. It can change: when an
  /// item is removed, its panel's engine is kept and reused for the next item
  /// with the same entrypoint.
  Future<String> get id async =>
      await _channel.invoke<String>('panelId') ?? '';

  /// Whether the panel's popover is on screen. Animations pause on their own
  /// while it is hidden; use this to pause timers and polling as well.
  ValueListenable<bool> get visible => _channel.visible;

  /// Data the app sent with [MenubarItem.sendToPanel].
  Stream<Object?> get messages => _channel.messages
      .where((message) => message.from == 'app')
      .map((message) => message.data);

  /// Fires each time the popover opens, so the panel can refresh.
  Stream<void> get opened =>
      _channel.events.where((event) => event is MenubarPanelOpened);

  /// Fires each time the popover closes.
  Stream<void> get closed =>
      _channel.events.where((event) => event is MenubarPanelClosed);

  /// Sends data to the app ([MenubarItem.panelMessages]).
  Future<bool> sendToApp(Object? data) async =>
      await _channel.invoke<bool>('send', {'to': 'app', 'data': data}) ??
      false;

  /// Resizes the popover, for example when switching tabs.
  Future<void> setSize(Size size) => _channel.invoke<void>(
        'setPanelSize',
        {'width': size.width, 'height': size.height},
      );

  Future<void> close() => _channel.invoke<void>('closePanel');
}
