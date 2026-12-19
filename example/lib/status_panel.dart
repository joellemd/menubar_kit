import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:menubar_kit/menubar_kit.dart';

/// The panel shown under the menu bar icon. Everything here is Flutter; the
/// popover around it (arrow, rounded corners, blur) is native macOS.
class StatusPanelApp extends StatelessWidget {
  const StatusPanelApp({super.key});

  @override
  Widget build(BuildContext context) {
    ThemeData theme(Brightness brightness) => ThemeData(
          useMaterial3: true,
          brightness: brightness,
          colorSchemeSeed: Colors.blue,
          scaffoldBackgroundColor: Colors.transparent,
          canvasColor: Colors.transparent,
        );

    return MaterialApp(
      debugShowCheckedModeBanner: false,
      theme: theme(Brightness.light),
      darkTheme: theme(Brightness.dark),
      home: const StatusPanel(),
    );
  }
}

class StatusPanel extends StatefulWidget {
  const StatusPanel({super.key});

  @override
  State<StatusPanel> createState() => _StatusPanelState();
}

class _StatusPanelState extends State<StatusPanel> {
  final _host = MenubarPanelHost.instance;
  final List<StreamSubscription<Object?>> _subscriptions = [];

  Map<String, bool> _protections = const {};
  DateTime? _lastScan;
  double? _scanProgress;
  int _health = 0;
  List<String> _log = const [];

  @override
  void initState() {
    super.initState();
    _subscriptions
      ..add(_host.messages.listen(_onMessage))
      ..add(_host.opened.listen((_) => _host.sendToApp({'type': 'getState'})));
    _host.sendToApp({'type': 'getState'});
  }

  void _onMessage(Object? data) {
    if (data is! Map || data['type'] != 'state') return;
    final lastScan = data['lastScan'] as int?;
    setState(() {
      _protections = {
        for (final entry in (data['protections'] as Map).entries)
          entry.key as String: entry.value as bool,
      };
      _lastScan =
          lastScan == null ? null : DateTime.fromMillisecondsSinceEpoch(lastScan);
      _scanProgress = (data['scanProgress'] as num?)?.toDouble();
      _health = data['health'] as int;
      _log = [for (final line in data['log'] as List) line as String];
    });
  }

  void _toggle(String key, bool value) {
    setState(() => _protections = {..._protections, key: value});
    _host.sendToApp({'type': 'toggle', 'key': key, 'value': value});
  }

  @override
  void dispose() {
    for (final subscription in _subscriptions) {
      subscription.cancel();
    }
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return DefaultTabController(
      length: 2,
      child: Scaffold(
        body: Padding(
          padding: const EdgeInsets.fromLTRB(14, 8, 14, 14),
          child: Column(
            children: [
              const TabBar(
                tabs: [Tab(text: 'Overview'), Tab(text: 'Activity')],
              ),
              const SizedBox(height: 12),
              Expanded(
                child: TabBarView(
                  children: [
                    _overview(context),
                    _activity(context),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _overview(BuildContext context) {
    final textTheme = Theme.of(context).textTheme;
    final scanning = _scanProgress != null;

    return ListView(
      children: [
        _Card(
          child: Row(
            children: [
              Icon(Icons.shield, color: Theme.of(context).colorScheme.primary),
              const SizedBox(width: 10),
              Expanded(
                child: TextButton(
                  style: TextButton.styleFrom(
                    alignment: Alignment.centerLeft,
                    padding: EdgeInsets.zero,
                  ),
                  onPressed: () => _host.sendToApp({'type': 'openApp'}),
                  child: Text(
                    'Open Status Center',
                    style: textTheme.titleMedium
                        ?.copyWith(fontWeight: FontWeight.w600),
                  ),
                ),
              ),
              IconButton(
                tooltip: 'Settings',
                icon: const Icon(Icons.settings_outlined),
                onPressed: () => _host.sendToApp({'type': 'openApp'}),
              ),
            ],
          ),
        ),
        const SizedBox(height: 10),
        _Card(
          child: Row(
            children: [
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text('Scanner',
                        style: textTheme.titleSmall
                            ?.copyWith(fontWeight: FontWeight.w700)),
                    const SizedBox(height: 4),
                    if (scanning)
                      Padding(
                        padding: const EdgeInsets.only(top: 6, right: 16),
                        child: LinearProgressIndicator(value: _scanProgress),
                      )
                    else
                      Text(
                        _lastScan == null
                            ? 'No scan yet'
                            : 'Last scan: ${_formatTime(_lastScan!)}',
                        style: textTheme.bodySmall,
                      ),
                  ],
                ),
              ),
              FilledButton(
                onPressed: scanning
                    ? null
                    : () => _host.sendToApp({'type': 'startScan'}),
                child: Text(scanning ? 'Scanning…' : 'Start scan'),
              ),
            ],
          ),
        ),
        const SizedBox(height: 10),
        IntrinsicHeight(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Expanded(
                child: _Card(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text('Protection',
                          style: textTheme.titleSmall
                              ?.copyWith(fontWeight: FontWeight.w700)),
                      const SizedBox(height: 6),
                      _ProtectionSwitch(
                        label: 'Web',
                        value: _protections['web'] ?? false,
                        onChanged: (v) => _toggle('web', v),
                      ),
                      _ProtectionSwitch(
                        label: 'Files',
                        value: _protections['files'] ?? false,
                        onChanged: (v) => _toggle('files', v),
                      ),
                      _ProtectionSwitch(
                        label: 'Apps',
                        value: _protections['apps'] ?? false,
                        onChanged: (v) => _toggle('apps', v),
                      ),
                    ],
                  ),
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: _Card(
                  child: Column(
                    children: [
                      Text('Health',
                          style: textTheme.titleSmall
                              ?.copyWith(fontWeight: FontWeight.w700)),
                      const SizedBox(height: 8),
                      _HealthGauge(score: _health),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
      ],
    );
  }

  Widget _activity(BuildContext context) {
    if (_log.isEmpty) {
      return const Center(child: Text('Nothing yet. Start a scan.'));
    }
    return _Card(
      child: ListView.separated(
        itemCount: _log.length,
        separatorBuilder: (_, __) => const Divider(height: 12),
        itemBuilder: (context, index) =>
            Text(_log[index], style: Theme.of(context).textTheme.bodySmall),
      ),
    );
  }

  static String _formatTime(DateTime time) {
    final hh = time.hour.toString().padLeft(2, '0');
    final mm = time.minute.toString().padLeft(2, '0');
    return '${time.day}/${time.month}/${time.year}, $hh:$mm';
  }
}

/// A rounded, slightly translucent surface on top of the popover material.
class _Card extends StatelessWidget {
  const _Card({required this.child});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final dark = Theme.of(context).brightness == Brightness.dark;
    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: dark ? Colors.white.withAlpha(20) : Colors.white.withAlpha(190),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(
          color: dark ? Colors.white.withAlpha(30) : Colors.black.withAlpha(20),
        ),
      ),
      child: child,
    );
  }
}

class _ProtectionSwitch extends StatelessWidget {
  const _ProtectionSwitch({
    required this.label,
    required this.value,
    required this.onChanged,
  });

  final String label;
  final bool value;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    final textTheme = Theme.of(context).textTheme;
    return Semantics(
      label: '$label protection',
      child: Row(
        children: [
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(label, style: textTheme.bodyMedium),
                Text(
                  value ? 'Active' : 'Inactive',
                  style: textTheme.bodySmall?.copyWith(
                    color: Theme.of(context).colorScheme.onSurfaceVariant,
                  ),
                ),
              ],
            ),
          ),
          Transform.scale(
            scale: 0.75,
            child: Switch(value: value, onChanged: onChanged),
          ),
        ],
      ),
    );
  }
}

class _HealthGauge extends StatelessWidget {
  const _HealthGauge({required this.score});

  final int score;

  Color _color() {
    if (score < 50) return Colors.redAccent;
    if (score < 80) return Colors.orange;
    return Colors.green;
  }

  String _label() {
    if (score < 50) return 'Poor';
    if (score < 80) return 'Fair';
    return 'Good';
  }

  @override
  Widget build(BuildContext context) {
    final textTheme = Theme.of(context).textTheme;
    return Semantics(
      label: 'Health $score of 100, ${_label()}',
      excludeSemantics: true,
      child: SizedBox(
        width: 120,
        height: 110,
        child: TweenAnimationBuilder<double>(
          tween: Tween(end: score / 100),
          duration: const Duration(milliseconds: 500),
          curve: Curves.easeOutCubic,
          builder: (context, value, _) => CustomPaint(
            painter: _GaugePainter(
              value: value,
              color: _color(),
              track: Theme.of(context).colorScheme.outlineVariant,
            ),
            child: Center(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Text('$score',
                      style: textTheme.headlineMedium
                          ?.copyWith(fontWeight: FontWeight.w800)),
                  Text(_label(), style: textTheme.labelMedium),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _GaugePainter extends CustomPainter {
  _GaugePainter({required this.value, required this.color, required this.track});

  final double value;
  final Color color;
  final Color track;

  static const _start = math.pi * 0.75;
  static const _sweep = math.pi * 1.5;

  @override
  void paint(Canvas canvas, Size size) {
    final radius = math.min(size.width, size.height) / 2 - 6;
    final rect = Rect.fromCircle(center: size.center(Offset.zero), radius: radius);
    final paint = Paint()
      ..style = PaintingStyle.stroke
      ..strokeWidth = 9
      ..strokeCap = StrokeCap.round;

    canvas.drawArc(rect, _start, _sweep, false, paint..color = track);
    canvas.drawArc(
      rect,
      _start,
      _sweep * value.clamp(0.0, 1.0),
      false,
      paint..color = color,
    );
  }

  @override
  bool shouldRepaint(_GaugePainter old) =>
      old.value != value || old.color != color || old.track != track;
}
