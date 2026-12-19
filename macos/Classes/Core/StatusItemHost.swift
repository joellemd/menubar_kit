import AppKit

/// Owns one NSStatusItem plus its menu and popover.
@MainActor
final class StatusItemHost: NSObject, NSMenuDelegate, NSPopoverDelegate {
    let id: String
    private(set) var config: MenubarItemConfig

    private let statusItem: NSStatusItem
    private let menu = NSMenu()
    private let builder: MenuBuilder
    private let send: (MenubarEvent) -> Void
    private let popoverContent: (String) -> NSViewController?
    private var popover: NSPopover?

    init(
        id: String,
        config: MenubarItemConfig,
        send: @escaping (MenubarEvent) -> Void,
        popoverContent: @escaping (String) -> NSViewController?
    ) {
        self.id = id
        self.config = config
        self.send = send
        self.popoverContent = popoverContent
        self.statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        self.builder = MenuBuilder(itemId: id, send: send)
        super.init()

        menu.delegate = self
        if let button = statusItem.button {
            button.target = self
            button.action = #selector(buttonClicked(_:))
            button.sendAction(on: [.leftMouseUp, .rightMouseUp])
        }
        apply(config)
    }

    // MARK: - Appearance

    func apply(_ config: MenubarItemConfig) {
        self.config = config
        statusItem.isVisible = config.isVisible
        if let name = config.autosaveName {
            statusItem.autosaveName = name
        }

        guard let button = statusItem.button else { return }
        button.image = config.icon.flatMap {
            IconFactory.image(
                for: $0,
                height: IconFactory.statusItemHeight,
                accessibilityDescription: config.accessibilityLabel
            )
        }
        button.title = config.title ?? ""
        if button.image == nil {
            button.imagePosition = .noImage
        } else {
            button.imagePosition = button.title.isEmpty ? .imageOnly : .imageLeading
        }
        button.toolTip = config.tooltip
        button.setAccessibilityLabel(config.accessibilityLabel)

        if let popover, let popoverConfig = config.popover {
            popover.contentSize = popoverConfig.size
        }
    }

    /// The item's frame in screen coordinates, for positioning your own windows.
    var screenFrame: CGRect? {
        guard let button = statusItem.button, let window = button.window else { return nil }
        return window.convertToScreen(button.convert(button.bounds, to: nil))
    }

    func remove() {
        closePopover()
        // Drop every link to the popover and the menu so they can be freed.
        popover?.delegate = nil
        popover?.contentViewController = nil
        popover = nil
        menu.delegate = nil
        menu.removeAllItems()
        statusItem.menu = nil
        statusItem.button?.target = nil
        statusItem.button?.action = nil
        NSStatusBar.system.removeStatusItem(statusItem)
    }

    // MARK: - Clicks

    @objc private func buttonClicked(_ sender: NSStatusBarButton) {
        let event = NSApp.currentEvent
        let flags = event?.modifierFlags ?? []
        // Control-click counts as a right click, like everywhere else on macOS.
        let isRight = event?.type == .rightMouseUp || flags.contains(.control)
        let modifiers = MenubarModifiers(flags)

        send(.clicked(itemId: id, button: isRight ? .right : .left, modifiers: modifiers))

        var action = isRight ? config.rightClick : config.leftClick
        if modifiers.contains(.option), let optionAction = config.optionClick {
            action = optionAction
        }
        run(action)
    }

    func run(_ action: MenubarClickAction) {
        switch action {
        case .showMenu: showMenu()
        case .togglePopover: togglePopover()
        case .sendEvent: break
        }
    }

    // MARK: - Menu

    func showMenu() {
        guard !config.menu.isEmpty, let button = statusItem.button else { return }
        closePopover()
        builder.build(config.menu, into: menu)
        // Attaching the menu and clicking makes macOS place and highlight it
        // like a native status menu. It is detached again in menuDidClose so
        // the next click reaches buttonClicked.
        statusItem.menu = menu
        button.performClick(nil)
    }

    func menuWillOpen(_ menu: NSMenu) {
        send(.menuOpened(itemId: id))
    }

    func menuDidClose(_ menu: NSMenu) {
        statusItem.menu = nil
        send(.menuClosed(itemId: id))
    }

    // MARK: - Popover

    func togglePopover() {
        if popover?.isShown == true {
            closePopover()
        } else {
            showPopover()
        }
    }

    func showPopover() {
        guard let button = statusItem.button, let popoverConfig = config.popover else { return }

        let popover: NSPopover
        if let existing = self.popover {
            popover = existing
        } else {
            guard let content = popoverContent(id) else { return }
            popover = NSPopover()
            popover.delegate = self
            popover.contentViewController = content
            self.popover = popover
        }

        popover.contentSize = popoverConfig.size
        popover.behavior = popoverConfig.behavior.nativeBehavior
        popover.animates = popoverConfig.animates

        // Without activating, text fields in the popover never get focus.
        if popoverConfig.activatesApp {
            if #available(macOS 14.0, *) {
                NSApp.activate()
            } else {
                NSApp.activate(ignoringOtherApps: true)
            }
        }
        popover.show(relativeTo: button.bounds, of: button, preferredEdge: .minY)
        popover.contentViewController?.view.window?.makeKey()
        send(.popoverShown(itemId: id))
    }

    func closePopover() {
        if popover?.isShown == true {
            popover?.performClose(nil)
        }
    }

    func popoverDidClose(_ notification: Notification) {
        send(.popoverClosed(itemId: id))
    }
}

extension MenubarPopoverConfig.Behavior {
    var nativeBehavior: NSPopover.Behavior {
        switch self {
        case .transient: return .transient
        case .semitransient: return .semitransient
        case .applicationDefined: return .applicationDefined
        }
    }
}
