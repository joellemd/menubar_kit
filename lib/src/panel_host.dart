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
///
/// Linux has no native popover, so there the panel gets a rounded
/// background that follows the system's light or dark setting.
void runMenubarPanel(Widget panel) {
  WidgetsFlutterBinding.ensureInitialized();
  final visible = MenubarChannel.instance.visible;
  final content = defaultTargetPlatform == TargetPlatform.linux
      ? _LinuxPanelFrame(child: panel)
      : panel;
  runApp(ValueListenableBuilder<bool>(
    valueListenable: visible,
    builder: (context, isVisible, child) =>
        TickerMode(enabled: isVisible, child: child!),
    child: content,
  ));
}

const _panelArgument = '--menubar-kit-panel=';

/// Starts a panel engine on Linux. Call it first thing in `main`:
///
/// ```dart
/// void main(List<String> args) {
///   if (startMenubarPanel(args, {'statusPanel': statusPanel})) return;
///   runApp(const MyApp());
/// }
/// ```
///
/// On Linux every panel engine starts at `main()`, with the panel's
/// entrypoint name in [args]. This calls the matching function from
/// [panels] and returns true. In the app's own engine, and on macOS, it
/// does nothing and returns false.
bool startMenubarPanel(
  List<String> args,
  Map<String, void Function()> panels,
) {
  for (final argument in args) {
    if (!argument.startsWith(_panelArgument)) continue;
    final name = argument.substring(_panelArgument.length);
    final entry = panels[name];
    if (entry == null) {
      throw StateError(
        'menubar_kit: no panel named "$name" was passed to '
        'startMenubarPanel. Add it: startMenubarPanel(args, '
        "{'$name': $name, ...}).",
      );
    }
    entry();
    return true;
  }
  return false;
}

class _LinuxPanelFrame extends StatefulWidget {
  const _LinuxPanelFrame({required this.child});

  final Widget child;

  @override
  State<_LinuxPanelFrame> createState() => _LinuxPanelFrameState();
}

class _LinuxPanelFrameState extends State<_LinuxPanelFrame>
    with WidgetsBindingObserver {
  static const _radius = BorderRadius.all(Radius.circular(12));

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangePlatformBrightness() => setState(() {});

  @override
  Widget build(BuildContext context) {
    final dark = WidgetsBinding.instance.platformDispatcher.platformBrightness ==
        Brightness.dark;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: dark ? const Color(0xFF2B2B2B) : const Color(0xFFF6F6F6),
        borderRadius: _radius,
        border: Border.all(
          color: dark ? const Color(0x33FFFFFF) : const Color(0x22000000),
        ),
      ),
      child: ClipRRect(borderRadius: _radius, child: widget.child),
    );
  }
}

/// Used from inside a panel to talk to the app and control the popover (a
/// window near the tray icon on Linux).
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
