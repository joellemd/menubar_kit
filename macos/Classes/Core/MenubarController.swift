import AppKit

/// Creates, updates and removes status items, and reports their events.
/// Everything runs on the main thread.
@MainActor
public final class MenubarController {
    /// Receives every click, menu selection, palette change and popover event.
    public var onEvent: ((MenubarEvent) -> Void)?

    /// Supplies the popover's content for an item, created once and reused.
    /// A view controller can only be shown in one popover at a time.
    public var popoverContent: ((_ itemId: String) -> NSViewController?)?

    private var hosts: [String: StatusItemHost] = [:]

    public init() {}

    public var itemIds: [String] { Array(hosts.keys) }

    // MARK: - Items

    public func createItem(id: String, config: MenubarItemConfig) throws {
        guard hosts[id] == nil else { throw MenubarError.duplicateId(id) }
        try validate(config, id: id)
        hosts[id] = StatusItemHost(
            id: id,
            config: config,
            send: { [weak self] event in self?.onEvent?(event) },
            popoverContent: { [weak self] itemId in self?.popoverContent?(itemId) }
        )
    }

    /// Replaces the item's whole config. The menu is rebuilt the next time
    /// it opens, so it is safe to call this often (for example every second).
    public func updateItem(id: String, config: MenubarItemConfig) throws {
        let host = try host(for: id)
        try validate(config, id: id)
        host.apply(config)
    }

    /// Changes part of the item's config in place.
    public func updateItem(id: String, _ change: (inout MenubarItemConfig) -> Void) throws {
        let host = try host(for: id)
        var config = host.config
        change(&config)
        try validate(config, id: id)
        host.apply(config)
    }

    public func removeItem(id: String) throws {
        let host = try host(for: id)
        host.remove()
        hosts[id] = nil
    }

    public func config(for id: String) -> MenubarItemConfig? {
        hosts[id]?.config
    }

    /// The item's frame in screen coordinates.
    public func screenFrame(of id: String) -> CGRect? {
        hosts[id]?.screenFrame
    }

    // MARK: - Menu and popover

    public func showMenu(id: String) throws {
        try host(for: id).showMenu()
    }

    public func showPopover(id: String) throws {
        try host(for: id).showPopover()
    }

    public func closePopover(id: String) throws {
        try host(for: id).closePopover()
    }

    public func togglePopover(id: String) throws {
        try host(for: id).togglePopover()
    }

    // MARK: - Helpers

    private func host(for id: String) throws -> StatusItemHost {
        guard let host = hosts[id] else { throw MenubarError.unknownId(id) }
        return host
    }

    /// Accessible by default: every item must say what it is.
    private func validate(_ config: MenubarItemConfig, id: String) throws {
        if config.accessibilityLabel.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
            throw MenubarError.missingAccessibilityLabel(itemId: id)
        }
    }
}
