import 'dart:io' show File;
import 'dart:ui';

import 'package:flutter/services.dart';

/// Weights for SF Symbols.
enum MenubarSymbolWeight {
  ultraLight,
  thin,
  light,
  regular,
  medium,
  semibold,
  bold,
  heavy,
  black,
}

/// An icon for a status item, a menu entry or a palette option.
abstract class MenubarIcon {
  const MenubarIcon();

  /// An SF Symbol by name, for example `shield` or `doc.on.clipboard`.
  /// Drawn as a template image, so it adapts to light and dark menu bars.
  ///
  /// SF Symbols exist only on macOS. On Linux the icon named [linuxName] in
  /// the user's icon theme is shown instead, for example `network-server` or
  /// `security-high` (see the freedesktop icon naming spec). Without
  /// [linuxName], Linux shows no icon. Windows shows the app's own icon in
  /// the tray and no icon in menus: use an image icon for a custom one.
  const factory MenubarIcon.sfSymbol(
    String name, {
    double pointSize,
    MenubarSymbolWeight weight,
    String? linuxName,
  }) = _SymbolIcon;

  /// An image from the app's assets (PNG or PDF on macOS; PNG, JPEG or SVG
  /// on Linux; PNG, JPEG, BMP, GIF or ICO on Windows). Use a black shape on a
  /// transparent background with [template] true for a native look.
  const factory MenubarIcon.asset(String path, {bool template}) = _AssetIcon;

  /// Image bytes, for icons drawn at runtime (badges, progress rings).
  const factory MenubarIcon.bytes(Uint8List bytes, {bool template}) =
      _BytesIcon;

  /// An image file on disk (PNG, PDF, JPEG or TIFF), for example a logo the
  /// user picked at runtime.
  const factory MenubarIcon.file(String path, {bool template}) = _FileIcon;

  /// A logo drawn in code with a [Canvas], in points. It is rendered at 2x
  /// so it stays sharp on Retina displays.
  ///
  /// ```dart
  /// MenubarIcon.draw((canvas, size) {
  ///   canvas.drawCircle(size.center(Offset.zero), 7, Paint()..color = Colors.black);
  /// })
  /// ```
  const factory MenubarIcon.draw(
    void Function(Canvas canvas, Size size) paint, {
    Size size,
    bool template,
  }) = _DrawnIcon;

  Future<Map<String, Object?>> toMap();
}

class _SymbolIcon extends MenubarIcon {
  const _SymbolIcon(
    this.name, {
    this.pointSize = 15,
    this.weight = MenubarSymbolWeight.regular,
    this.linuxName,
  });

  final String name;
  final double pointSize;
  final MenubarSymbolWeight weight;
  final String? linuxName;

  @override
  Future<Map<String, Object?>> toMap() async => {
        'type': 'sfSymbol',
        'name': name,
        'pointSize': pointSize,
        'weight': weight.name,
        if (linuxName != null) 'linuxName': linuxName,
      };
}

class _AssetIcon extends MenubarIcon {
  const _AssetIcon(this.path, {this.template = true});

  final String path;
  final bool template;

  @override
  Future<Map<String, Object?>> toMap() async {
    final data = await rootBundle.load(path);
    return {
      'type': 'bytes',
      'data': data.buffer.asUint8List(data.offsetInBytes, data.lengthInBytes),
      'template': template,
    };
  }
}

class _BytesIcon extends MenubarIcon {
  const _BytesIcon(this.bytes, {this.template = true});

  final Uint8List bytes;
  final bool template;

  @override
  Future<Map<String, Object?>> toMap() async => {
        'type': 'bytes',
        'data': bytes,
        'template': template,
      };
}

class _FileIcon extends MenubarIcon {
  const _FileIcon(this.path, {this.template = true});

  final String path;
  final bool template;

  @override
  Future<Map<String, Object?>> toMap() async => {
        'type': 'bytes',
        'data': await File(path).readAsBytes(),
        'template': template,
      };
}

class _DrawnIcon extends MenubarIcon {
  const _DrawnIcon(
    this.paint, {
    this.size = const Size(18, 18),
    this.template = true,
  });

  final void Function(Canvas canvas, Size size) paint;
  final Size size;
  final bool template;

  @override
  Future<Map<String, Object?>> toMap() async {
    const scale = 2.0;
    final recorder = PictureRecorder();
    final canvas = Canvas(recorder)..scale(scale);
    paint(canvas, size);
    final image = await recorder.endRecording().toImage(
          (size.width * scale).ceil(),
          (size.height * scale).ceil(),
        );
    final png = await image.toByteData(format: ImageByteFormat.png);
    image.dispose();
    return {
      'type': 'bytes',
      'data': png!.buffer.asUint8List(),
      'template': template,
    };
  }
}
