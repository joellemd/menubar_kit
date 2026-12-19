import 'menu.dart';

enum MenubarMouseButton { left, right }

/// Something that happened to a status item.
sealed class MenubarEvent {
  const MenubarEvent(this.itemId);

  final String itemId;

  static MenubarEvent? fromMap(Map<Object?, Object?> map) {
    final itemId = map['itemId'] as String;
    switch (map['type']) {
      case 'clicked':
        return MenubarClicked(
          itemId,
          button: map['button'] == 'right'
              ? MenubarMouseButton.right
              : MenubarMouseButton.left,
          modifiers: {
            for (final name in (map['modifiers'] as List? ?? const []))
              MenubarModifier.values.byName(name as String),
          },
        );
      case 'menuItemSelected':
        return MenubarMenuSelected(itemId, map['entryId'] as String);
      case 'paletteChanged':
        return MenubarPaletteChanged(
          itemId,
          paletteId: map['paletteId'] as String,
          selectedIds: [
            for (final id in (map['selectedIds'] as List? ?? const []))
              id as String,
          ],
        );
      case 'menuOpened':
        return MenubarMenuOpened(itemId);
      case 'menuClosed':
        return MenubarMenuClosed(itemId);
      case 'panelOpened':
        return MenubarPanelOpened(itemId);
      case 'panelClosed':
        return MenubarPanelClosed(itemId);
    }
    return null;
  }
}

class MenubarClicked extends MenubarEvent {
  const MenubarClicked(super.itemId,
      {required this.button, required this.modifiers});

  final MenubarMouseButton button;
  final Set<MenubarModifier> modifiers;
}

class MenubarMenuSelected extends MenubarEvent {
  const MenubarMenuSelected(super.itemId, this.entryId);

  final String entryId;
}

class MenubarPaletteChanged extends MenubarEvent {
  const MenubarPaletteChanged(super.itemId,
      {required this.paletteId, required this.selectedIds});

  final String paletteId;
  final List<String> selectedIds;
}

class MenubarMenuOpened extends MenubarEvent {
  const MenubarMenuOpened(super.itemId);
}

class MenubarMenuClosed extends MenubarEvent {
  const MenubarMenuClosed(super.itemId);
}

class MenubarPanelOpened extends MenubarEvent {
  const MenubarPanelOpened(super.itemId);
}

class MenubarPanelClosed extends MenubarEvent {
  const MenubarPanelClosed(super.itemId);
}
