import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:menubar_kit/menubar_kit.dart';

import 'panel_kit.dart';

/// A mini music player: a spinning gradient disc, a custom-painted waveform
/// scrubber, transport controls and an up-next list. Playback is simulated.
class NowPlayingPanel extends StatefulWidget {
  const NowPlayingPanel({super.key});

  @override
  State<NowPlayingPanel> createState() => _NowPlayingPanelState();
}

class _NowPlayingPanelState extends State<NowPlayingPanel>
    with SingleTickerProviderStateMixin {
  static const _length = 214; // seconds
  late final AnimationController _spin = AnimationController(
    vsync: this,
    duration: const Duration(seconds: 6),
  )..repeat();
  late final Timer _timer;
  final _bars = List.generate(56, (i) {
    final r = math.Random(i * 31 + 5);
    return 0.25 + 0.75 * (0.5 + 0.5 * math.sin(i / 3.2)) * (0.6 + 0.4 * r.nextDouble());
  });

  bool _playing = true;
  int _position = 71;
  double _volume = 0.6;

  @override
  void initState() {
    super.initState();
    _timer = Timer.periodic(const Duration(seconds: 1), (_) {
      // Nothing to update while the popover is closed.
      if (!MenubarPanelHost.instance.visible.value) return;
      if (_playing) setState(() => _position = (_position + 1) % _length);
    });
  }

  @override
  void dispose() {
    _timer.cancel();
    _spin.dispose();
    super.dispose();
  }

  void _togglePlay() {
    setState(() => _playing = !_playing);
    _playing ? _spin.repeat() : _spin.stop();
  }

  String _time(int seconds) =>
      '${seconds ~/ 60}:${(seconds % 60).toString().padLeft(2, '0')}';

  @override
  Widget build(BuildContext context) {
    final text = Theme.of(context).textTheme;
    final scheme = Theme.of(context).colorScheme;

    return SingleChildScrollView(
      padding: const EdgeInsets.all(14),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          PanelCard(
            child: Column(
              children: [
                SizedBox(
                  height: 170,
                  child: AnimatedBuilder(
                    animation: _spin,
                    builder: (context, _) => Transform.rotate(
                      angle: _spin.value * 2 * math.pi,
                      child: const CustomPaint(
                        size: Size.square(170),
                        painter: _DiscPainter(),
                      ),
                    ),
                  ),
                ),
                const SizedBox(height: 14),
                Text('Midnight Static',
                    style: text.titleMedium?.copyWith(fontWeight: FontWeight.w700)),
                Text('The Lowlands · Signals', style: text.bodySmall),
                const SizedBox(height: 12),
                LayoutBuilder(
                  builder: (context, constraints) => GestureDetector(
                    behavior: HitTestBehavior.opaque,
                    onTapDown: (d) => setState(() => _position =
                        (d.localPosition.dx / constraints.maxWidth * _length)
                            .clamp(0, _length - 1)
                            .round()),
                    child: SizedBox(
                      height: 40,
                      width: constraints.maxWidth,
                      child: CustomPaint(
                        painter: _WaveformPainter(
                          bars: _bars,
                          progress: _position / _length,
                          played: scheme.primary,
                          rest: scheme.outlineVariant,
                        ),
                      ),
                    ),
                  ),
                ),
                const SizedBox(height: 4),
                Row(
                  children: [
                    Text(_time(_position), style: text.labelSmall),
                    const Spacer(),
                    Text('-${_time(_length - _position)}', style: text.labelSmall),
                  ],
                ),
                const SizedBox(height: 6),
                Row(
                  mainAxisAlignment: MainAxisAlignment.center,
                  children: [
                    IconButton(
                      tooltip: 'Previous',
                      onPressed: () => setState(() => _position = 0),
                      icon: const Icon(Icons.skip_previous_rounded, size: 30),
                    ),
                    const SizedBox(width: 8),
                    IconButton.filled(
                      tooltip: _playing ? 'Pause' : 'Play',
                      iconSize: 34,
                      onPressed: _togglePlay,
                      icon: Icon(_playing ? Icons.pause_rounded : Icons.play_arrow_rounded),
                    ),
                    const SizedBox(width: 8),
                    IconButton(
                      tooltip: 'Next',
                      onPressed: () => setState(() => _position = 0),
                      icon: const Icon(Icons.skip_next_rounded, size: 30),
                    ),
                  ],
                ),
                Row(
                  children: [
                    const Icon(Icons.volume_down_rounded, size: 18),
                    Expanded(
                      child: Slider(
                        value: _volume,
                        onChanged: (v) => setState(() => _volume = v),
                      ),
                    ),
                    const Icon(Icons.volume_up_rounded, size: 18),
                  ],
                ),
              ],
            ),
          ),
          const SizedBox(height: 10),
          PanelCard(
            padding: 10,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text('Up next', style: text.labelLarge),
                const SizedBox(height: 6),
                const _QueueRow(title: 'Paper Lanterns', artist: 'Northbound', hue: 200),
                const _QueueRow(title: 'Afterglow Drive', artist: 'Tidal Hours', hue: 320),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _QueueRow extends StatelessWidget {
  const _QueueRow({required this.title, required this.artist, required this.hue});

  final String title;
  final String artist;
  final double hue;

  @override
  Widget build(BuildContext context) {
    final text = Theme.of(context).textTheme;
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 3),
      child: Row(
        children: [
          Container(
            width: 32,
            height: 32,
            decoration: BoxDecoration(
              borderRadius: BorderRadius.circular(6),
              gradient: LinearGradient(colors: [
                HSVColor.fromAHSV(1, hue, 0.7, 0.9).toColor(),
                HSVColor.fromAHSV(1, (hue + 50) % 360, 0.8, 0.6).toColor(),
              ]),
            ),
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(title, style: text.bodyMedium),
                Text(artist, style: text.bodySmall),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

/// A vinyl-style disc with a gradient label, drawn by hand.
class _DiscPainter extends CustomPainter {
  const _DiscPainter();

  @override
  void paint(Canvas canvas, Size size) {
    final center = size.center(Offset.zero);
    final radius = size.shortestSide / 2;

    canvas.drawCircle(center, radius, Paint()..color = const Color(0xFF16161D));
    final groove = Paint()
      ..style = PaintingStyle.stroke
      ..strokeWidth = 0.8
      ..color = Colors.white.withAlpha(22);
    for (var r = radius * 0.42; r < radius * 0.96; r += 4) {
      canvas.drawCircle(center, r, groove);
    }

    final label = Rect.fromCircle(center: center, radius: radius * 0.38);
    canvas.drawCircle(
      center,
      radius * 0.38,
      Paint()
        ..shader = const SweepGradient(colors: [
          Color(0xFFFF6B6B),
          Color(0xFFFFB347),
          Color(0xFF7B61FF),
          Color(0xFF3EC6E0),
          Color(0xFFFF6B6B),
        ]).createShader(label),
    );
    canvas.drawCircle(center, radius * 0.05, Paint()..color = const Color(0xFF16161D));

    // A soft highlight so the disc reads as glossy.
    canvas.drawCircle(
      center,
      radius,
      Paint()
        ..shader = RadialGradient(
          center: const Alignment(-0.5, -0.6),
          radius: 0.9,
          colors: [Colors.white.withAlpha(36), Colors.transparent],
        ).createShader(Rect.fromCircle(center: center, radius: radius)),
    );
  }

  @override
  bool shouldRepaint(_DiscPainter old) => false;
}

/// Bars of different heights; those before [progress] are drawn in [played].
class _WaveformPainter extends CustomPainter {
  _WaveformPainter({
    required this.bars,
    required this.progress,
    required this.played,
    required this.rest,
  });

  final List<double> bars;
  final double progress;
  final Color played;
  final Color rest;

  @override
  void paint(Canvas canvas, Size size) {
    final gap = 2.0;
    final width = (size.width - gap * (bars.length - 1)) / bars.length;
    for (var i = 0; i < bars.length; i++) {
      final h = size.height * bars[i];
      final x = i * (width + gap);
      final rect = RRect.fromRectAndRadius(
        Rect.fromLTWH(x, (size.height - h) / 2, width, h),
        Radius.circular(width / 2),
      );
      canvas.drawRRect(
        rect,
        Paint()..color = (i / bars.length) <= progress ? played : rest,
      );
    }
  }

  @override
  bool shouldRepaint(_WaveformPainter old) =>
      old.progress != progress || old.played != played || old.rest != rest;
}
