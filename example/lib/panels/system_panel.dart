import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:menubar_kit/menubar_kit.dart';

import 'panel_kit.dart';

/// A system monitor drawn with CustomPainter: a live CPU sparkline, a memory
/// donut, a battery gauge and network bars. All numbers are simulated.
class SystemPanel extends StatefulWidget {
  const SystemPanel({super.key});

  @override
  State<SystemPanel> createState() => _SystemPanelState();
}

class _SystemPanelState extends State<SystemPanel> {
  final _random = math.Random(3);
  late final Timer _timer;
  final List<double> _cpu = List.generate(40, (i) => 0.3 + 0.2 * math.sin(i / 4));
  final List<double> _down = List.generate(18, (i) => 0.2 + 0.6 * math.Random(i).nextDouble());
  final List<double> _up = List.generate(18, (i) => 0.1 + 0.3 * math.Random(i + 50).nextDouble());
  double _battery = 0.78;

  @override
  void initState() {
    super.initState();
    _timer = Timer.periodic(const Duration(milliseconds: 700), (_) {
      // Nothing to update while the popover is closed.
      if (!MenubarPanelHost.instance.visible.value) return;
      setState(() {
        final next = (_cpu.last + (_random.nextDouble() - 0.5) * 0.25).clamp(0.05, 0.95);
        _cpu
          ..removeAt(0)
          ..add(next);
        _down
          ..removeAt(0)
          ..add(0.15 + 0.8 * _random.nextDouble());
        _up
          ..removeAt(0)
          ..add(0.05 + 0.35 * _random.nextDouble());
        _battery = (_battery - 0.0008).clamp(0.05, 1);
      });
    });
  }

  @override
  void dispose() {
    _timer.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final text = Theme.of(context).textTheme;
    final cpuNow = (_cpu.last * 100).round();

    return SingleChildScrollView(
      padding: const EdgeInsets.all(14),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          PanelTitle(
            'System',
            trailing: Text('Simulated data', style: text.bodySmall),
          ),
          PanelCard(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  crossAxisAlignment: CrossAxisAlignment.end,
                  children: [
                    Text('CPU', style: text.labelLarge),
                    const Spacer(),
                    Text('$cpuNow%',
                        style: text.headlineSmall?.copyWith(fontWeight: FontWeight.w800)),
                  ],
                ),
                const SizedBox(height: 8),
                SizedBox(
                  height: 70,
                  width: double.infinity,
                  child: CustomPaint(
                    painter: _SparklinePainter(_cpu, Colors.teal),
                  ),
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
                  child: PanelCard(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text('Memory', style: text.labelLarge),
                        const SizedBox(height: 8),
                        const Center(
                          child: SizedBox(
                            width: 96,
                            height: 96,
                            child: CustomPaint(
                              painter: _DonutPainter([
                                (0.46, Colors.indigo),
                                (0.21, Colors.purpleAccent),
                                (0.33, Colors.transparent),
                              ]),
                              child: Center(
                                child: Text('11.2 GB',
                                    style: TextStyle(fontWeight: FontWeight.w700)),
                              ),
                            ),
                          ),
                        ),
                        const SizedBox(height: 8),
                        const _Legend(color: Colors.indigo, label: 'Apps'),
                        const _Legend(color: Colors.purpleAccent, label: 'Cached'),
                      ],
                    ),
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: PanelCard(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text('Battery', style: text.labelLarge),
                        const SizedBox(height: 8),
                        Center(
                          child: SizedBox(
                            width: 52,
                            height: 96,
                            child: CustomPaint(painter: _BatteryPainter(_battery)),
                          ),
                        ),
                        const SizedBox(height: 8),
                        Center(
                          child: Text('${(_battery * 100).round()}% · 4h 12m left',
                              style: text.bodySmall),
                        ),
                      ],
                    ),
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(height: 10),
          PanelCard(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Text('Network', style: text.labelLarge),
                    const Spacer(),
                    const _Legend(color: Colors.blue, label: 'Down'),
                    const SizedBox(width: 10),
                    const _Legend(color: Colors.orange, label: 'Up'),
                  ],
                ),
                const SizedBox(height: 10),
                SizedBox(
                  height: 60,
                  width: double.infinity,
                  child: CustomPaint(painter: _BarsPainter(_down, _up)),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _Legend extends StatelessWidget {
  const _Legend({required this.color, required this.label});

  final Color color;
  final String label;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Container(
          width: 8,
          height: 8,
          decoration: BoxDecoration(color: color, shape: BoxShape.circle),
        ),
        const SizedBox(width: 5),
        Text(label, style: Theme.of(context).textTheme.bodySmall),
      ],
    );
  }
}

class _SparklinePainter extends CustomPainter {
  _SparklinePainter(this.values, this.color);

  final List<double> values;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    final dx = size.width / (values.length - 1);
    final points = [
      for (var i = 0; i < values.length; i++)
        Offset(i * dx, size.height * (1 - values[i])),
    ];

    final line = Path()..moveTo(points.first.dx, points.first.dy);
    for (var i = 1; i < points.length; i++) {
      final prev = points[i - 1];
      final p = points[i];
      final mid = Offset((prev.dx + p.dx) / 2, (prev.dy + p.dy) / 2);
      line.quadraticBezierTo(prev.dx, prev.dy, mid.dx, mid.dy);
    }
    line.lineTo(points.last.dx, points.last.dy);

    final fill = Path.from(line)
      ..lineTo(size.width, size.height)
      ..lineTo(0, size.height)
      ..close();
    canvas.drawPath(
      fill,
      Paint()
        ..shader = LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: [color.withAlpha(90), color.withAlpha(0)],
        ).createShader(Offset.zero & size),
    );
    canvas.drawPath(
      line,
      Paint()
        ..color = color
        ..style = PaintingStyle.stroke
        ..strokeWidth = 2.2
        ..strokeCap = StrokeCap.round,
    );
    canvas.drawCircle(points.last, 4, Paint()..color = color);
  }

  @override
  bool shouldRepaint(_SparklinePainter old) => true;
}

class _DonutPainter extends CustomPainter {
  const _DonutPainter(this.segments);

  final List<(double, Color)> segments;

  @override
  void paint(Canvas canvas, Size size) {
    final rect = Rect.fromCircle(
      center: size.center(Offset.zero),
      radius: size.shortestSide / 2 - 7,
    );
    final base = Paint()
      ..style = PaintingStyle.stroke
      ..strokeWidth = 12
      ..color = Colors.grey.withAlpha(50);
    canvas.drawArc(rect, 0, 2 * math.pi, false, base);

    var start = -math.pi / 2;
    for (final (share, color) in segments) {
      final sweep = share * 2 * math.pi;
      canvas.drawArc(
        rect,
        start,
        sweep,
        false,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 12
          ..strokeCap = StrokeCap.butt
          ..color = color,
      );
      start += sweep;
    }
  }

  @override
  bool shouldRepaint(_DonutPainter old) => false;
}

class _BatteryPainter extends CustomPainter {
  _BatteryPainter(this.level);

  final double level;

  @override
  void paint(Canvas canvas, Size size) {
    const cap = 6.0;
    final body = RRect.fromRectAndRadius(
      Rect.fromLTWH(0, cap, size.width, size.height - cap),
      const Radius.circular(10),
    );
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromLTWH(size.width * 0.3, 0, size.width * 0.4, cap + 2),
        const Radius.circular(2),
      ),
      Paint()..color = Colors.grey.withAlpha(120),
    );
    canvas.drawRRect(
      body,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 2
        ..color = Colors.grey.withAlpha(140),
    );

    final inner = body.deflate(4);
    final fillHeight = inner.height * level;
    final color = level > 0.5
        ? Colors.green
        : (level > 0.2 ? Colors.orange : Colors.red);
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromLTWH(inner.left, inner.bottom - fillHeight, inner.width, fillHeight),
        const Radius.circular(6),
      ),
      Paint()
        ..shader = LinearGradient(
          begin: Alignment.bottomCenter,
          end: Alignment.topCenter,
          colors: [color, color.withAlpha(160)],
        ).createShader(inner.outerRect),
    );
  }

  @override
  bool shouldRepaint(_BatteryPainter old) => old.level != level;
}

class _BarsPainter extends CustomPainter {
  _BarsPainter(this.down, this.up);

  final List<double> down;
  final List<double> up;

  @override
  void paint(Canvas canvas, Size size) {
    final slot = size.width / down.length;
    final barWidth = slot * 0.32;
    for (var i = 0; i < down.length; i++) {
      final x = i * slot + slot * 0.15;
      _bar(canvas, size, x, barWidth, down[i], Colors.blue);
      _bar(canvas, size, x + barWidth + 2, barWidth, up[i], Colors.orange);
    }
  }

  void _bar(Canvas canvas, Size size, double x, double w, double v, Color c) {
    final h = size.height * v;
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        Rect.fromLTWH(x, size.height - h, w, h),
        Radius.circular(w / 2),
      ),
      Paint()..color = c,
    );
  }

  @override
  bool shouldRepaint(_BarsPainter old) => true;
}
