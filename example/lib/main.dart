import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:menubar_kit/menubar_kit.dart';

import 'panels/instances_panel.dart';
import 'panels/now_playing_panel.dart';
import 'panels/panel_kit.dart';
import 'panels/system_panel.dart';
import 'status_panel.dart';

void main(List<String> args) {
  // On Linux every panel engine starts here; this sends it to its panel.
  if (startMenubarPanel(args, {
    'statusPanel': statusPanel,
    'instancesPanel': instancesPanel,
    'nowPlayingPanel': nowPlayingPanel,
    'systemPanel': systemPanel,
  })) {
    return;
  }
  runApp(const ExampleApp());
}

/// The menu bar panel. Runs in its own engine, so it must live in main.dart
/// and be marked as an entry point.
@pragma('vm:entry-point')
void statusPanel() => runMenubarPanel(const StatusPanelApp());

// Showcase panels: each one runs in its own engine, started on first open.
@pragma('vm:entry-point')
void instancesPanel() => runMenubarPanel(
    const PanelApp(seed: Colors.deepOrange, child: InstancesPanel()));

@pragma('vm:entry-point')
void nowPlayingPanel() => runMenubarPanel(
    const PanelApp(seed: Colors.pink, child: NowPlayingPanel()));

@pragma('vm:entry-point')
void systemPanel() =>
    runMenubarPanel(const PanelApp(seed: Colors.teal, child: SystemPanel()));

class ExampleApp extends StatelessWidget {
  const ExampleApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Status Center',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(colorSchemeSeed: Colors.blue, useMaterial3: true),
      darkTheme: ThemeData(
        colorSchemeSeed: Colors.blue,
        brightness: Brightness.dark,
        useMaterial3: true,
      ),
      home: const HomePage(),
    );
  }
}

class HomePage extends StatefulWidget {
  const HomePage({super.key});

  @override
  State<HomePage> createState() => _HomePageState();
}

class _HomePageState extends State<HomePage> {
  MenubarItem? _item;
  final List<StreamSubscription<Object?>> _subscriptions = [];
  final List<MenubarItem> _extraItems = [];
  String _memoryStep = 'Startup: all four items';

  final Map<String, bool> _protections = {
    'web': true,
    'files': false,
    'apps': false,
  };
  DateTime? _lastScan;
  double? _scanProgress;
  Timer? _scanTimer;
  final List<String> _log = [];

  int get _health {
    final enabled = _protections.values.where((on) => on).length;
    return 25 + enabled * 20 + (_lastScan != null ? 15 : 0);
  }

  @override
  void initState() {
    super.initState();
    _setUp();
  }

  Future<void> _setUp({bool showcase = true}) async {
    final item = await MenubarItem.create(
      id: 'status',
      icon: const MenubarIcon.sfSymbol('shield.lefthalf.filled',
          linuxName: 'security-high'),
      label: _label(),
      menu: _menu(),
      panel: const MenubarPanel(
        entrypoint: 'statusPanel',
        size: Size(380, 520),
        // The menu below already has an Open panel entry.
        linuxMenuTitle: null,
      ),
    );
    _subscriptions
      ..add(item.events.listen(_onEvent))
      ..add(item.panelMessages.listen(_onPanelMessage));
    setState(() => _item = item);
    if (showcase) await _createShowcaseItems();
  }
  // Each step resets the menu bar to one setup, so its memory can be read in
  // Activity Monitor (wait 15 to 30 seconds for it to settle).

  Future<void> _removeAllItems() async {
    for (final item in _extraItems) {
      await item.remove();
    }
    _extraItems.clear();
    for (final subscription in _subscriptions) {
      await subscription.cancel();
    }
    _subscriptions.clear();
    await _item?.remove();
    _item = null;
  }

  Future<void> _memoryTest(String name, Future<void> Function() step) async {
    setState(() => _memoryStep = '$name…');
    await _removeAllItems();
    await step();
    if (mounted) setState(() => _memoryStep = name);
  }

  Future<void> _testNoItems() => _memoryTest('No menu bar items', () async {});

  Future<void> _testMenuOnly() => _memoryTest('One menu-only item', () async {
        _extraItems.add(await MenubarItem.create(
          id: 'menuOnly',
          icon: const MenubarIcon.sfSymbol('star', linuxName: 'starred'),
          label: 'Menu only',
          menu: [MenubarMenuAction('Quit', onSelected: MenubarApp.quit)],
        ));
      });

  Future<void> _testOnePanel() =>
      _memoryTest('One item with a panel (engine started, panel closed)',
          () => _setUp(showcase: false));

  Future<void> _testAllPanels() =>
      _memoryTest('Four items, every panel opened once', () async {
        await _setUp();
        for (final item in [_item!, ..._extraItems]) {
          await item.openPanel();
          await Future<void>.delayed(const Duration(milliseconds: 1800));
          await item.closePanel();
          await Future<void>.delayed(const Duration(milliseconds: 400));
        }
      });

  /// A hexagon with a dot: drawn in black, and shown as a template image so
  /// macOS recolors it for light and dark menu bars.
  static void _hexagonLogo(Canvas canvas, Size size) {
    final center = size.center(Offset.zero);
    final outline = Path();
    for (var i = 0; i < 6; i++) {
      final angle = math.pi / 3 * i - math.pi / 2;
      final point = center + Offset(math.cos(angle), math.sin(angle)) * 7.5;
      i == 0 ? outline.moveTo(point.dx, point.dy) : outline.lineTo(point.dx, point.dy);
    }
    outline.close();
    canvas.drawPath(
      outline,
      Paint()
        ..color = const Color(0xFF000000)
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.6
        ..strokeJoin = StrokeJoin.round,
    );
    canvas.drawCircle(center, 2.6, Paint()..color = const Color(0xFF000000));
  }

  /// Three more items, each with a panel that shows off custom widgets.
  Future<void> _createShowcaseItems() async {
    final quit = [MenubarMenuAction('Quit', onSelected: MenubarApp.quit)];
    _extraItems.add(await MenubarItem.create(
      id: 'instances',
      // A logo drawn in code instead of an SF Symbol.
      icon: MenubarIcon.draw(_hexagonLogo),
      label: 'Instances',
      menu: quit,
      panel: const MenubarPanel(
          entrypoint: 'instancesPanel', size: Size(380, 560), preload: false),
    ));
    _extraItems.add(await MenubarItem.create(
      id: 'nowPlaying',
      // A colored logo from the app's assets, shown exactly as designed.
      icon: const MenubarIcon.asset('assets/orbit_color.png', template: false),
      label: 'Now Playing',
      menu: quit,
      panel: const MenubarPanel(
          entrypoint: 'nowPlayingPanel', size: Size(340, 620), preload: false),
    ));
    _extraItems.add(await MenubarItem.create(
      id: 'system',
      // A one-color logo from the app's assets. As a template image, macOS
      // paints it black or white to match the menu bar.
      icon: const MenubarIcon.asset('assets/orbit_template.png'),
      label: 'System',
      menu: quit,
      panel: const MenubarPanel(
          entrypoint: 'systemPanel', size: Size(380, 560), preload: false),
    ));
  }

  String _label() {
    final percent = ((_scanProgress ?? 0) * 100).round();
    return _scanProgress != null
        ? 'Status Center, scanning, $percent percent'
        : 'Status Center, health $_health of 100';
  }

  /// The right-click menu. Each item says what it does right here.
  List<MenubarMenuEntry> _menu() {
    final scanning = _scanProgress != null;
    return [
      const MenubarMenuHeader('Status Center'),
      MenubarMenuAction('Open panel', onSelected: () => _item?.openPanel()),
      MenubarMenuAction(
        scanning ? 'Scanning…' : 'Start scan',
        onSelected: _startScan,
        enabled: !scanning,
        shortcut: const MenubarShortcut('s'),
      ),
      MenubarMenuAction('Show window', onSelected: MenubarApp.showMainWindow),
      const MenubarMenuSeparator(),
      MenubarMenuAction(
        'Quit',
        onSelected: MenubarApp.quit,
        shortcut: const MenubarShortcut('q'),
      ),
    ];
  }

  Future<void> _refresh() async {
    if (mounted) setState(() {});
    final item = _item;
    if (item == null) return;
    final percent = ((_scanProgress ?? 0) * 100).round();
    await item.setTitle(_scanProgress != null ? '$percent%' : null);
    await item.setLabel(_label());
    await item.setMenu(_menu());
    await item.sendToPanel(_state());
  }

  void _onEvent(MenubarEvent event) {
    // Menu items handle themselves through onSelected. The panel needs a
    // fresh copy of the state each time it opens.
    if (event is MenubarPanelOpened) _item?.sendToPanel(_state());
  }

  void _onPanelMessage(Object? data) {
    if (data is! Map) return;
    switch (data['type']) {
      case 'getState':
        _item?.sendToPanel(_state());
      case 'toggle':
        final key = data['key'] as String;
        final value = data['value'] as bool;
        _protections[key] = value;
        _addLog('${_names[key]} turned ${value ? 'on' : 'off'}');
        _refresh();
      case 'startScan':
        _startScan();
      case 'openApp':
        _item?.closePanel();
        MenubarApp.showMainWindow();
    }
  }

  Map<String, Object?> _state() => {
        'type': 'state',
        'protections': _protections,
        'lastScan': _lastScan?.millisecondsSinceEpoch,
        'scanProgress': _scanProgress,
        'health': _health,
        'log': _log.reversed.take(20).toList(),
      };

  void _startScan() {
    if (_scanProgress != null) return;
    _scanProgress = 0;
    _addLog('Scan started');
    _refresh();
    _scanTimer = Timer.periodic(const Duration(milliseconds: 200), (timer) {
      _scanProgress = (_scanProgress ?? 0) + 0.04;
      if (_scanProgress! >= 1) {
        timer.cancel();
        _scanProgress = null;
        _lastScan = DateTime.now();
        _addLog('Scan finished, no issues found');
      }
      _refresh();
    });
  }

  void _addLog(String text) {
    final now = TimeOfDay.now();
    final hh = now.hour.toString().padLeft(2, '0');
    final mm = now.minute.toString().padLeft(2, '0');
    _log.add('$hh:$mm  $text');
  }

  static const _names = {
    'web': 'Web protection',
    'files': 'File protection',
    'apps': 'App blocking',
  };

  @override
  void dispose() {
    _scanTimer?.cancel();
    for (final subscription in _subscriptions) {
      subscription.cancel();
    }
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final scanning = _scanProgress != null;
    return Scaffold(
      body: Padding(
        padding: const EdgeInsets.all(32),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text('Status Center',
                style: Theme.of(context).textTheme.headlineMedium),
            const SizedBox(height: 8),
            const Text(
              'Click the shield in the menu bar for the panel, '
              'or right-click it for the menu.',
            ),
            const SizedBox(height: 24),
            Text('Health: $_health / 100'),
            Text(scanning
                ? 'Scanning: ${((_scanProgress ?? 0) * 100).round()}%'
                : 'Last scan: ${_lastScan ?? 'never'}'),
            const SizedBox(height: 24),
            Wrap(
              spacing: 12,
              children: [
                FilledButton(
                  onPressed: _item == null ? null : () => _item!.openPanel(),
                  child: const Text('Open panel'),
                ),
                OutlinedButton(
                  onPressed: scanning ? null : _startScan,
                  child: const Text('Start scan'),
                ),
              ],
            ),
            const SizedBox(height: 32),
            Text('Memory test', style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 4),
            Text('Current setup: $_memoryStep'),
            const SizedBox(height: 12),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                OutlinedButton(onPressed: _testNoItems, child: const Text('1. No items')),
                OutlinedButton(onPressed: _testMenuOnly, child: const Text('2. Menu only')),
                OutlinedButton(onPressed: _testOnePanel, child: const Text('3. One panel')),
                OutlinedButton(onPressed: _testAllPanels, child: const Text('4. All panels opened')),
                OutlinedButton(
                  onPressed: () async {
                    final count = await MenubarApp.releaseUnusedPanels();
                    setState(() => _memoryStep = 'Released $count parked panel engine(s)');
                  },
                  child: const Text('5. Release unused panels'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
