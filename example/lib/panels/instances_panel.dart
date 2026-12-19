import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:menubar_kit/menubar_kit.dart';

import 'panel_kit.dart';

/// A list of virtual machines with live usage bars and
/// start/stop buttons. The data is simulated inside the panel.
class InstancesPanel extends StatefulWidget {
  const InstancesPanel({super.key});

  @override
  State<InstancesPanel> createState() => _InstancesPanelState();
}

class _Instance {
  _Instance(this.name, this.image, this.running, this.cpu, this.memory);

  final String name;
  final String image;
  bool running;
  bool busy = false;
  double cpu;
  double memory;
}

class _InstancesPanelState extends State<InstancesPanel> {
  final _random = math.Random(7);
  late final Timer _timer;
  final _instances = [
    _Instance('primary', 'Ubuntu 24.04 LTS', true, 0.32, 0.58),
    _Instance('build-runner', 'Ubuntu 22.04 LTS', true, 0.71, 0.44),
    _Instance('k8s-node', 'Ubuntu 24.04 LTS', false, 0, 0),
    _Instance('sandbox', 'Ubuntu 25.04', false, 0, 0),
  ];

  @override
  void initState() {
    super.initState();
    _timer = Timer.periodic(const Duration(milliseconds: 900), (_) {
      // Nothing to update while the popover is closed.
      if (!MenubarPanelHost.instance.visible.value) return;
      setState(() {
        for (final i in _instances.where((i) => i.running && !i.busy)) {
          i.cpu = (i.cpu + (_random.nextDouble() - 0.5) * 0.18).clamp(0.05, 0.95);
          i.memory = (i.memory + (_random.nextDouble() - 0.5) * 0.04).clamp(0.2, 0.9);
        }
      });
    });
  }

  @override
  void dispose() {
    _timer.cancel();
    super.dispose();
  }

  Future<void> _toggle(_Instance instance) async {
    setState(() => instance.busy = true);
    await Future<void>.delayed(const Duration(milliseconds: 1200));
    setState(() {
      instance.busy = false;
      instance.running = !instance.running;
      instance.cpu = instance.running ? 0.2 : 0;
      instance.memory = instance.running ? 0.35 : 0;
    });
  }

  @override
  Widget build(BuildContext context) {
    final running = _instances.where((i) => i.running).length;
    return Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            PanelTitle(
              'Instances',
              trailing: Text('$running of ${_instances.length} running',
                  style: Theme.of(context).textTheme.bodySmall),
            ),
            Expanded(
              child: ListView.separated(
                itemCount: _instances.length,
                separatorBuilder: (_, __) => const SizedBox(height: 8),
                itemBuilder: (context, index) => _InstanceRow(
                  instance: _instances[index],
                  onToggle: () => _toggle(_instances[index]),
                ),
              ),
            ),
            const SizedBox(height: 8),
            FilledButton.tonalIcon(
              onPressed: () {},
              icon: const Icon(Icons.add, size: 18),
              label: const Text('Launch instance'),
            ),
          ],
        ),
    );
  }
}

class _InstanceRow extends StatelessWidget {
  const _InstanceRow({required this.instance, required this.onToggle});

  final _Instance instance;
  final VoidCallback onToggle;

  @override
  Widget build(BuildContext context) {
    final text = Theme.of(context).textTheme;
    final scheme = Theme.of(context).colorScheme;
    final status = instance.busy
        ? (instance.running ? 'Stopping…' : 'Starting…')
        : (instance.running ? 'Running' : 'Stopped');
    final dot = instance.busy
        ? Colors.amber
        : (instance.running ? Colors.green : scheme.outline);

    return PanelCard(
      padding: 12,
      child: Row(
        children: [
          _PulsingDot(color: dot, pulsing: instance.running || instance.busy),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(instance.name,
                    style: text.titleSmall?.copyWith(fontWeight: FontWeight.w600)),
                Text('${instance.image} · $status', style: text.bodySmall),
                if (instance.running && !instance.busy) ...[
                  const SizedBox(height: 6),
                  _UsageBar(label: 'CPU', value: instance.cpu, color: Colors.deepOrange),
                  const SizedBox(height: 3),
                  _UsageBar(label: 'MEM', value: instance.memory, color: Colors.indigo),
                ],
              ],
            ),
          ),
          const SizedBox(width: 8),
          instance.busy
              ? const SizedBox(
                  width: 22, height: 22, child: CircularProgressIndicator(strokeWidth: 2.5))
              : IconButton.filledTonal(
                  tooltip: instance.running ? 'Stop ${instance.name}' : 'Start ${instance.name}',
                  onPressed: onToggle,
                  icon: Icon(instance.running ? Icons.stop_rounded : Icons.play_arrow_rounded),
                ),
        ],
      ),
    );
  }
}

class _UsageBar extends StatelessWidget {
  const _UsageBar({required this.label, required this.value, required this.color});

  final String label;
  final double value;
  final Color color;

  @override
  Widget build(BuildContext context) {
    final small = Theme.of(context).textTheme.labelSmall;
    return Row(
      children: [
        SizedBox(width: 30, child: Text(label, style: small)),
        Expanded(
          child: ClipRRect(
            borderRadius: BorderRadius.circular(3),
            child: TweenAnimationBuilder<double>(
              tween: Tween(end: value),
              duration: const Duration(milliseconds: 600),
              builder: (context, v, _) => LinearProgressIndicator(
                value: v,
                minHeight: 5,
                color: color,
                backgroundColor: color.withAlpha(40),
              ),
            ),
          ),
        ),
        SizedBox(
          width: 36,
          child: Text('${(value * 100).round()}%',
              textAlign: TextAlign.right, style: small),
        ),
      ],
    );
  }
}

class _PulsingDot extends StatefulWidget {
  const _PulsingDot({required this.color, required this.pulsing});

  final Color color;
  final bool pulsing;

  @override
  State<_PulsingDot> createState() => _PulsingDotState();
}

class _PulsingDotState extends State<_PulsingDot>
    with SingleTickerProviderStateMixin {
  late final AnimationController _controller = AnimationController(
    vsync: this,
    duration: const Duration(milliseconds: 1400),
  )..repeat();

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      width: 16,
      height: 16,
      child: AnimatedBuilder(
        animation: _controller,
        builder: (context, _) => CustomPaint(
          painter: _DotPainter(
            color: widget.color,
            t: widget.pulsing ? _controller.value : 0,
          ),
        ),
      ),
    );
  }
}

class _DotPainter extends CustomPainter {
  _DotPainter({required this.color, required this.t});

  final Color color;
  final double t;

  @override
  void paint(Canvas canvas, Size size) {
    final center = size.center(Offset.zero);
    if (t > 0) {
      canvas.drawCircle(
        center,
        4 + 4 * t,
        Paint()..color = color.withAlpha((120 * (1 - t)).round()),
      );
    }
    canvas.drawCircle(center, 4, Paint()..color = color);
  }

  @override
  bool shouldRepaint(_DotPainter old) => old.t != t || old.color != color;
}
