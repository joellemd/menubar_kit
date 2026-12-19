import AppKit

// MARK: - Icons

public enum MenubarIcon: Equatable {
    /// An SF Symbol by name. Always drawn as a template image, so it adapts
    /// to light and dark menu bars.
    case sfSymbol(String, pointSize: CGFloat = 15, weight: NSFont.Weight = .regular)
    /// PNG/PDF/TIFF bytes. Use this for icons drawn at runtime (badges,
    /// progress rings). Scaled to the menu bar height.
    case imageData(Data, isTemplate: Bool = true)
    /// An image file on disk.
    case file(path: String, isTemplate: Bool = true)
}

// MARK: - Clicks and modifiers

public enum MenubarClickAction: Equatable {
    case showMenu
    case togglePopover
    /// Do nothing natively; only send a `.clicked` event.
    case sendEvent
}

public enum MenubarMouseButton: Equatable {
    case left
    case right
}

public struct MenubarModifiers: OptionSet, Hashable {
    public let rawValue: Int
    public init(rawValue: Int) { self.rawValue = rawValue }

    public static let shift = MenubarModifiers(rawValue: 1 << 0)
    public static let control = MenubarModifiers(rawValue: 1 << 1)
    public static let option = MenubarModifiers(rawValue: 1 << 2)
    public static let command = MenubarModifiers(rawValue: 1 << 3)

    init(_ flags: NSEvent.ModifierFlags) {
        var value: MenubarModifiers = []
        if flags.contains(.shift) { value.insert(.shift) }
        if flags.contains(.control) { value.insert(.control) }
        if flags.contains(.option) { value.insert(.option) }
        if flags.contains(.command) { value.insert(.command) }
        self = value
    }

    var eventFlags: NSEvent.ModifierFlags {
        var flags: NSEvent.ModifierFlags = []
        if contains(.shift) { flags.insert(.shift) }
        if contains(.control) { flags.insert(.control) }
        if contains(.option) { flags.insert(.option) }
        if contains(.command) { flags.insert(.command) }
        return flags
    }
}

// MARK: - Popover

public struct MenubarPopoverConfig: Equatable {
    public enum Behavior: Equatable {
        /// Closes when the user clicks anywhere outside it.
        case transient
        /// Closes when the user clicks in another app's window.
        case semitransient
        /// Closes only when your code closes it.
        case applicationDefined
    }

    public var size: CGSize
    public var behavior: Behavior
    public var animates: Bool
    /// Makes the app active when the popover opens, so text fields get
    /// keyboard focus. In an app with a main window this also brings that
    /// window forward, so turn it off if the panel has no text input.
    public var activatesApp: Bool

    public init(
        size: CGSize,
        behavior: Behavior = .transient,
        animates: Bool = true,
        activatesApp: Bool = true
    ) {
        self.size = size
        self.behavior = behavior
        self.animates = animates
        self.activatesApp = activatesApp
    }
}

// MARK: - Status item

public struct MenubarItemConfig: Equatable {
    /// Required. Read by VoiceOver for the status item. Update it whenever the
    /// icon changes meaning (for example "Timer, paused" vs "Timer, running").
    public var accessibilityLabel: String
    public var icon: MenubarIcon?
    /// Text shown next to the icon in the menu bar.
    public var title: String?
    public var tooltip: String?
    public var isVisible: Bool
    /// Lets macOS remember the item's position after the user Cmd-drags it.
    public var autosaveName: String?
    public var leftClick: MenubarClickAction
    public var rightClick: MenubarClickAction
    /// Overrides the left/right action when Option is held.
    public var optionClick: MenubarClickAction?
    public var menu: [MenuEntry]
    /// Set this to allow `.togglePopover`. The content comes from
    /// `MenubarController.popoverContent`.
    public var popover: MenubarPopoverConfig?

    public init(
        accessibilityLabel: String,
        icon: MenubarIcon? = nil,
        title: String? = nil,
        tooltip: String? = nil,
        isVisible: Bool = true,
        autosaveName: String? = nil,
        leftClick: MenubarClickAction = .showMenu,
        rightClick: MenubarClickAction = .showMenu,
        optionClick: MenubarClickAction? = nil,
        menu: [MenuEntry] = [],
        popover: MenubarPopoverConfig? = nil
    ) {
        self.accessibilityLabel = accessibilityLabel
        self.icon = icon
        self.title = title
        self.tooltip = tooltip
        self.isVisible = isVisible
        self.autosaveName = autosaveName
        self.leftClick = leftClick
        self.rightClick = rightClick
        self.optionClick = optionClick
        self.menu = menu
        self.popover = popover
    }
}

// MARK: - Menus

public enum MenuItemState: Equatable {
    case off
    case on
    case mixed
}

public struct KeyShortcut: Equatable {
    /// A single character, for example "s" or ",".
    public var key: String
    public var modifiers: MenubarModifiers

    public init(_ key: String, modifiers: MenubarModifiers = .command) {
        self.key = key
        self.modifiers = modifiers
    }
}

/// Badges need macOS 14. On older systems they are not shown.
public enum MenuBadge: Equatable {
    case count(Int)
    case text(String)
    case newItems(Int)
    case alerts(Int)
    case updates(Int)
}

public struct MenuAction: Equatable {
    public var id: String
    /// Required. Also what VoiceOver reads.
    public var title: String
    /// Second line under the title (macOS 14.4+). Older systems show it as
    /// the tooltip instead.
    public var subtitle: String?
    public var icon: MenubarIcon?
    public var state: MenuItemState
    public var isEnabled: Bool
    public var shortcut: KeyShortcut?
    public var badge: MenuBadge?
    public var tooltip: String?

    public init(
        id: String,
        title: String,
        subtitle: String? = nil,
        icon: MenubarIcon? = nil,
        state: MenuItemState = .off,
        isEnabled: Bool = true,
        shortcut: KeyShortcut? = nil,
        badge: MenuBadge? = nil,
        tooltip: String? = nil
    ) {
        self.id = id
        self.title = title
        self.subtitle = subtitle
        self.icon = icon
        self.state = state
        self.isEnabled = isEnabled
        self.shortcut = shortcut
        self.badge = badge
        self.tooltip = tooltip
    }
}

public struct PaletteOption: Equatable {
    public var id: String
    /// Read by VoiceOver; shown as text on macOS 13 and earlier.
    public var title: String
    public var icon: MenubarIcon
    public var isSelected: Bool

    public init(id: String, title: String, icon: MenubarIcon, isSelected: Bool = false) {
        self.id = id
        self.title = title
        self.icon = icon
        self.isSelected = isSelected
    }
}

public enum PaletteSelection: Equatable {
    /// Exactly one option is selected, like a radio group.
    case single
    /// Any number of options can be selected, like tags.
    case multiple
    /// Options act like buttons and keep no selection.
    case momentary
}

public indirect enum MenuEntry: Equatable {
    case action(MenuAction)
    case separator
    /// A native section header on macOS 14+, a dimmed bold item before that.
    case sectionHeader(String)
    case submenu(id: String, title: String, icon: MenubarIcon? = nil, entries: [MenuEntry])
    /// A horizontal row of icons on macOS 14+. Earlier systems show the
    /// options as a submenu named `title`.
    case palette(id: String, title: String, options: [PaletteOption], selection: PaletteSelection = .single)
}

// MARK: - Events

public enum MenubarEvent: Equatable {
    case clicked(itemId: String, button: MenubarMouseButton, modifiers: MenubarModifiers)
    case menuItemSelected(itemId: String, entryId: String)
    case paletteChanged(itemId: String, paletteId: String, selectedIds: [String])
    case menuOpened(itemId: String)
    case menuClosed(itemId: String)
    case popoverShown(itemId: String)
    case popoverClosed(itemId: String)
}

public enum MenubarError: Error, Equatable {
    case duplicateId(String)
    case unknownId(String)
    case missingAccessibilityLabel(itemId: String)
}
