import AppKit

/// Turns `[MenuEntry]` into a live `NSMenu` and reports selections.
@MainActor
final class MenuBuilder: NSObject {
    private let itemId: String
    private let send: (MenubarEvent) -> Void
    private var paletteModes: [String: PaletteSelection] = [:]

    init(itemId: String, send: @escaping (MenubarEvent) -> Void) {
        self.itemId = itemId
        self.send = send
    }

    func build(_ entries: [MenuEntry], into menu: NSMenu) {
        menu.removeAllItems()
        menu.autoenablesItems = false
        for entry in entries {
            menu.addItem(makeItem(entry))
        }
    }

    // MARK: - Items

    private func makeItem(_ entry: MenuEntry) -> NSMenuItem {
        switch entry {
        case .separator:
            return NSMenuItem.separator()

        case let .sectionHeader(title):
            return makeSectionHeader(title)

        case let .action(action):
            return makeAction(action)

        case let .submenu(id, title, icon, entries):
            let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
            item.identifier = NSUserInterfaceItemIdentifier(id)
            if let icon {
                item.image = IconFactory.image(for: icon, height: IconFactory.menuItemHeight, accessibilityDescription: nil)
            }
            let submenu = NSMenu(title: title)
            build(entries, into: submenu)
            item.submenu = submenu
            return item

        case let .palette(id, title, options, selection):
            return makePalette(id: id, title: title, options: options, selection: selection)
        }
    }

    private func makeSectionHeader(_ title: String) -> NSMenuItem {
        if #available(macOS 14.0, *) {
            return NSMenuItem.sectionHeader(title: title)
        }
        let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
        item.isEnabled = false
        item.attributedTitle = NSAttributedString(
            string: title,
            attributes: [
                .font: NSFont.boldSystemFont(ofSize: NSFont.smallSystemFontSize),
                .foregroundColor: NSColor.secondaryLabelColor,
            ]
        )
        return item
    }

    private func makeAction(_ action: MenuAction) -> NSMenuItem {
        let item = NSMenuItem(title: action.title, action: #selector(actionSelected(_:)), keyEquivalent: "")
        item.target = self
        item.identifier = NSUserInterfaceItemIdentifier(action.id)
        item.isEnabled = action.isEnabled
        item.toolTip = action.tooltip
        item.state = action.state.controlState

        if let icon = action.icon {
            item.image = IconFactory.image(for: icon, height: IconFactory.menuItemHeight, accessibilityDescription: nil)
        }
        if let shortcut = action.shortcut {
            item.keyEquivalent = shortcut.key.lowercased()
            item.keyEquivalentModifierMask = shortcut.modifiers.eventFlags
        }
        if let subtitle = action.subtitle {
            if #available(macOS 14.4, *) {
                item.subtitle = subtitle
            } else if item.toolTip == nil {
                item.toolTip = subtitle
            }
        }
        if let badge = action.badge, #available(macOS 14.0, *) {
            item.badge = badge.nativeBadge
        }
        return item
    }

    private func makePalette(
        id: String,
        title: String,
        options: [PaletteOption],
        selection: PaletteSelection
    ) -> NSMenuItem {
        paletteModes[id] = selection

        let host = NSMenuItem(title: title, action: nil, keyEquivalent: "")
        host.identifier = NSUserInterfaceItemIdentifier(id)

        let palette = NSMenu(title: title)
        for option in options {
            let item = NSMenuItem(title: option.title, action: #selector(paletteSelected(_:)), keyEquivalent: "")
            item.target = self
            item.identifier = NSUserInterfaceItemIdentifier(option.id)
            item.representedObject = id
            item.image = IconFactory.image(
                for: option.icon,
                height: IconFactory.menuItemHeight,
                accessibilityDescription: option.title
            )
            item.state = (selection != .momentary && option.isSelected) ? .on : .off
            palette.addItem(item)
        }

        if #available(macOS 14.0, *) {
            // Apple's samples host a palette in an untitled item. The options'
            // own titles are what VoiceOver reads.
            host.title = ""
            palette.presentationStyle = .palette
            switch selection {
            case .single: palette.selectionMode = .selectOne
            case .multiple: palette.selectionMode = .selectAny
            case .momentary: palette.selectionMode = .automatic
            }
        }
        // On macOS 14+ AppKit draws a submenu with the palette style inline.
        // Earlier systems show it as an ordinary submenu named `title`.
        host.submenu = palette
        return host
    }

    // MARK: - Selection

    @objc private func actionSelected(_ sender: NSMenuItem) {
        guard let entryId = sender.identifier?.rawValue else { return }
        send(.menuItemSelected(itemId: itemId, entryId: entryId))
    }

    @objc private func paletteSelected(_ sender: NSMenuItem) {
        guard
            let paletteId = sender.representedObject as? String,
            let optionId = sender.identifier?.rawValue,
            let palette = sender.menu
        else { return }

        let mode = paletteModes[paletteId] ?? .single
        let selectedIds: [String]

        switch mode {
        case .momentary:
            selectedIds = [optionId]

        case .single:
            // Setting the states ourselves is harmless if AppKit already did.
            for item in palette.items {
                item.state = (item === sender) ? .on : .off
            }
            selectedIds = [optionId]

        case .multiple:
            if #available(macOS 14.0, *) {
                // AppKit keeps the selection for `.selectAny` palettes.
                selectedIds = palette.selectedItems.compactMap { $0.identifier?.rawValue }
            } else {
                sender.state = (sender.state == .on) ? .off : .on
                selectedIds = palette.items
                    .filter { $0.state == .on }
                    .compactMap { $0.identifier?.rawValue }
            }
        }

        send(.paletteChanged(itemId: itemId, paletteId: paletteId, selectedIds: selectedIds))
    }
}

// MARK: - Conversions

extension MenuItemState {
    var controlState: NSControl.StateValue {
        switch self {
        case .off: return .off
        case .on: return .on
        case .mixed: return .mixed
        }
    }
}

@available(macOS 14.0, *)
extension MenuBadge {
    var nativeBadge: NSMenuItemBadge {
        switch self {
        case let .count(value): return NSMenuItemBadge(count: value)
        case let .text(value): return NSMenuItemBadge(string: value)
        case let .newItems(value): return NSMenuItemBadge.newItems(count: value)
        case let .alerts(value): return NSMenuItemBadge.alerts(count: value)
        case let .updates(value): return NSMenuItemBadge.updates(count: value)
        }
    }
}
