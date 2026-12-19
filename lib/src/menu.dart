import 'dart:ui' show VoidCallback;

import 'icon.dart';

/// A key used with Command (by default) while the menu is open.
class MenubarShortcut {
  const MenubarShortcut(
    this.key, {
    this.modifiers = const {MenubarModifier.command},
  });

  final String key;
  final Set<MenubarModifier> modifiers;

  Map<String, Object?> toMap() => {
        'key': key,
        'modifiers': [for (final m in modifiers) m.name],
      };
}

enum MenubarModifier { shift, control, option, command }

/// A badge on a menu item. Shown on macOS 14 and later.
class MenubarBadge {
  const MenubarBadge.count(int count) : this._('count', count, null);
  const MenubarBadge.text(String text) : this._('text', 0, text);
  const MenubarBadge.newItems(int count) : this._('newItems', count, null);
  const MenubarBadge.alerts(int count) : this._('alerts', count, null);
  const MenubarBadge.updates(int count) : this._('updates', count, null);
  const MenubarBadge._(this._type, this._count, this._text);

  final String _type;
  final int _count;
  final String? _text;

  Map<String, Object?> toMap() => {
        'type': _type,
        'count': _count,
        if (_text != null) 'text': _text,
      };
}

/// Collects the callbacks of a menu while it is encoded, and gives entries
/// without an id an automatic one.
class MenuEncoder {
  final Map<String, VoidCallback> actions = {};
  final Map<String, void Function(List<String>)> palettes = {};
  int _next = 0;

  String idFor(String? given) => given ?? '_auto${_next++}';
}

/// One row of a native menu.
abstract class MenubarMenuEntry {
  const MenubarMenuEntry();
  Future<Map<String, Object?>> encode(MenuEncoder encoder);
}

/// A clickable menu item.
///
/// ```dart
/// MenubarMenuAction('Stop primary', onSelected: () => stop('primary'))
/// ```
class MenubarMenuAction extends MenubarMenuEntry {
  const MenubarMenuAction(
    this.title, {
    this.onSelected,
    this.id,
    this.subtitle,
    this.icon,
    this.checked = false,
    this.enabled = true,
    this.shortcut,
    this.badge,
    this.tooltip,
  });

  /// Shown in the menu and read by VoiceOver.
  final String title;
  final VoidCallback? onSelected;

  /// Only needed if you also listen to [MenubarItem.events].
  final String? id;

  /// A second line under the title (macOS 14.4+).
  final String? subtitle;
  final MenubarIcon? icon;

  /// Shows a checkmark.
  final bool checked;
  final bool enabled;
  final MenubarShortcut? shortcut;
  final MenubarBadge? badge;
  final String? tooltip;

  @override
  Future<Map<String, Object?>> encode(MenuEncoder encoder) async {
    final entryId = encoder.idFor(id);
    if (onSelected != null) encoder.actions[entryId] = onSelected!;
    return {
      'type': 'action',
      'id': entryId,
      'title': title,
      if (subtitle != null) 'subtitle': subtitle,
      if (icon != null) 'icon': await icon!.toMap(),
      'state': checked ? 'on' : 'off',
      // An item with no callback and no id could never do anything, so it
      // is shown dimmed, like a label.
      'enabled': enabled && (onSelected != null || id != null),
      if (shortcut != null) 'shortcut': shortcut!.toMap(),
      if (badge != null) 'badge': badge!.toMap(),
      if (tooltip != null) 'tooltip': tooltip,
    };
  }
}

class MenubarMenuSeparator extends MenubarMenuEntry {
  const MenubarMenuSeparator();

  @override
  Future<Map<String, Object?>> encode(MenuEncoder encoder) async =>
      {'type': 'separator'};
}

/// A section heading (native on macOS 14+, a dimmed bold item before that).
class MenubarMenuHeader extends MenubarMenuEntry {
  const MenubarMenuHeader(this.title);

  final String title;

  @override
  Future<Map<String, Object?>> encode(MenuEncoder encoder) async =>
      {'type': 'header', 'title': title};
}

class MenubarSubmenu extends MenubarMenuEntry {
  const MenubarSubmenu(this.title, this.entries, {this.icon, this.id});

  final String title;
  final List<MenubarMenuEntry> entries;
  final MenubarIcon? icon;
  final String? id;

  @override
  Future<Map<String, Object?>> encode(MenuEncoder encoder) async {
    final entryId = encoder.idFor(id);
    final children = <Map<String, Object?>>[];
    for (final entry in entries) {
      children.add(await entry.encode(encoder));
    }
    return {
      'type': 'submenu',
      'id': entryId,
      'title': title,
      if (icon != null) 'icon': await icon!.toMap(),
      'entries': children,
    };
  }
}

enum MenubarPaletteSelection { single, multiple, momentary }

class MenubarPaletteOption {
  const MenubarPaletteOption(
    this.title,
    this.icon, {
    this.id,
    this.selected = false,
  });

  /// Read by VoiceOver; shown as text before macOS 14.
  final String title;
  final MenubarIcon icon;

  /// Defaults to [title]. This is what [MenubarPalette.onChanged] reports.
  final String? id;
  final bool selected;

  Future<Map<String, Object?>> toMap() async => {
        'id': id ?? title,
        'title': title,
        'icon': await icon.toMap(),
        'selected': selected,
      };
}

/// A horizontal row of icons (macOS 14+); a submenu before that.
class MenubarPalette extends MenubarMenuEntry {
  const MenubarPalette(
    this.title,
    this.options, {
    this.onChanged,
    this.selection = MenubarPaletteSelection.single,
    this.id,
  });

  final String title;
  final List<MenubarPaletteOption> options;

  /// Called with the ids of the selected options.
  final void Function(List<String> selected)? onChanged;
  final MenubarPaletteSelection selection;
  final String? id;

  @override
  Future<Map<String, Object?>> encode(MenuEncoder encoder) async {
    final paletteId = encoder.idFor(id);
    if (onChanged != null) encoder.palettes[paletteId] = onChanged!;
    return {
      'type': 'palette',
      'id': paletteId,
      'title': title,
      'selection': selection.name,
      'options': await Future.wait(options.map((o) => o.toMap())),
    };
  }
}
