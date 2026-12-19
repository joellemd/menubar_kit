import 'package:flutter/material.dart';

/// Shared look for the showcase panels: a transparent MaterialApp so the
/// popover's native blur shows through, and a translucent card.
class PanelApp extends StatelessWidget {
  const PanelApp({super.key, required this.child, this.seed = Colors.blue});

  final Widget child;
  final Color seed;

  @override
  Widget build(BuildContext context) {
    ThemeData theme(Brightness brightness) => ThemeData(
          useMaterial3: true,
          brightness: brightness,
          colorSchemeSeed: seed,
          scaffoldBackgroundColor: Colors.transparent,
          canvasColor: Colors.transparent,
        );
    return MaterialApp(
      debugShowCheckedModeBanner: false,
      theme: theme(Brightness.light),
      darkTheme: theme(Brightness.dark),
      home: Scaffold(body: child),
    );
  }
}

class PanelCard extends StatelessWidget {
  const PanelCard({super.key, required this.child, this.padding = 14});

  final Widget child;
  final double padding;

  @override
  Widget build(BuildContext context) {
    final dark = Theme.of(context).brightness == Brightness.dark;
    return Container(
      padding: EdgeInsets.all(padding),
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

class PanelTitle extends StatelessWidget {
  const PanelTitle(this.text, {super.key, this.trailing});

  final String text;
  final Widget? trailing;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.fromLTRB(4, 4, 4, 10),
      child: Row(
        children: [
          Expanded(
            child: Text(
              text,
              style: Theme.of(context)
                  .textTheme
                  .titleMedium
                  ?.copyWith(fontWeight: FontWeight.w700),
            ),
          ),
          if (trailing != null) trailing!,
        ],
      ),
    );
  }
}
