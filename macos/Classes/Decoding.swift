import AppKit
import FlutterMacOS

/// Converts the maps sent by the Dart side into MenubarKit values, and
/// events back into maps. The keys match lib/src/*.dart.

enum DecodeError: Error, CustomStringConvertible {
    case missing(String)
    case invalid(String)

    var description: String {
        switch self {
        case let .missing(key): return "Missing value for '\(key)'"
        case let .invalid(key): return "Invalid value for '\(key)'"
        }
    }
}

typealias JSON = [String: Any]

extension Dictionary where Key == String, Value == Any {
    func string(_ key: String) throws -> String {
        guard let value = self[key] as? String else { throw DecodeError.missing(key) }
        return value
    }

    func optionalString(_ key: String) -> String? {
        self[key] as? String
    }

    func double(_ key: String, default fallback: Double) -> Double {
        (self[key] as? NSNumber)?.doubleValue ?? fallback
    }

    func bool(_ key: String, default fallback: Bool) -> Bool {
        (self[key] as? NSNumber)?.boolValue ?? fallback
    }

    func object(_ key: String) -> JSON? {
        self[key] as? JSON
    }

    func list(_ key: String) -> [JSON] {
        (self[key] as? [Any])?.compactMap { $0 as? JSON } ?? []
    }
}

enum Decode {
    // MARK: - Item

    static func itemConfig(_ map: JSON) throws -> MenubarItemConfig {
        let panel = try map.object("panel").map(panelConfig)
        return MenubarItemConfig(
            accessibilityLabel: try map.string("accessibilityLabel"),
            icon: try map.object("icon").map(icon),
            title: map.optionalString("title"),
            tooltip: map.optionalString("tooltip"),
            isVisible: map.bool("visible", default: true),
            autosaveName: map.optionalString("autosaveName"),
            leftClick: try click(map.optionalString("leftClick") ?? (panel == nil ? "menu" : "panel")),
            rightClick: try click(map.optionalString("rightClick") ?? "menu"),
            optionClick: try map.optionalString("optionClick").map(click),
            menu: try map.list("menu").map(menuEntry),
            popover: panel?.popover
        )
    }

    struct Panel {
        let entrypoint: String
        let preload: Bool
        let popover: MenubarPopoverConfig
    }

    static func panelConfig(_ map: JSON) throws -> Panel {
        let behavior: MenubarPopoverConfig.Behavior
        switch map.optionalString("behavior") ?? "transient" {
        case "transient": behavior = .transient
        case "semitransient": behavior = .semitransient
        case "applicationDefined": behavior = .applicationDefined
        default: throw DecodeError.invalid("panel.behavior")
        }
        return Panel(
            entrypoint: try map.string("entrypoint"),
            preload: map.bool("preload", default: true),
            popover: MenubarPopoverConfig(
                size: CGSize(width: map.double("width", default: 360), height: map.double("height", default: 480)),
                behavior: behavior,
                animates: map.bool("animates", default: true),
                activatesApp: map.bool("activatesApp", default: true)
            )
        )
    }

    static func click(_ value: String) throws -> MenubarClickAction {
        switch value {
        case "menu": return .showMenu
        case "panel": return .togglePopover
        case "event": return .sendEvent
        default: throw DecodeError.invalid("click")
        }
    }

    // MARK: - Icons

    static func icon(_ map: JSON) throws -> MenubarIcon {
        switch try map.string("type") {
        case "sfSymbol":
            return .sfSymbol(
                try map.string("name"),
                pointSize: CGFloat(map.double("pointSize", default: 15)),
                weight: weight(map.optionalString("weight"))
            )
        case "bytes":
            guard let data = map["data"] as? FlutterStandardTypedData else { throw DecodeError.missing("icon.data") }
            return .imageData(data.data, isTemplate: map.bool("template", default: true))
        default:
            throw DecodeError.invalid("icon.type")
        }
    }

    static func weight(_ name: String?) -> NSFont.Weight {
        switch name {
        case "ultraLight": return .ultraLight
        case "thin": return .thin
        case "light": return .light
        case "medium": return .medium
        case "semibold": return .semibold
        case "bold": return .bold
        case "heavy": return .heavy
        case "black": return .black
        default: return .regular
        }
    }

    // MARK: - Menus

    static func menuEntry(_ map: JSON) throws -> MenuEntry {
        switch try map.string("type") {
        case "action":
            return .action(MenuAction(
                id: try map.string("id"),
                title: try map.string("title"),
                subtitle: map.optionalString("subtitle"),
                icon: try map.object("icon").map(icon),
                state: try state(map.optionalString("state")),
                isEnabled: map.bool("enabled", default: true),
                shortcut: try map.object("shortcut").map(shortcut),
                badge: try map.object("badge").map(badge),
                tooltip: map.optionalString("tooltip")
            ))
        case "separator":
            return .separator
        case "header":
            return .sectionHeader(try map.string("title"))
        case "submenu":
            return .submenu(
                id: try map.string("id"),
                title: try map.string("title"),
                icon: try map.object("icon").map(icon),
                entries: try map.list("entries").map(menuEntry)
            )
        case "palette":
            let selection: PaletteSelection
            switch map.optionalString("selection") ?? "single" {
            case "single": selection = .single
            case "multiple": selection = .multiple
            case "momentary": selection = .momentary
            default: throw DecodeError.invalid("palette.selection")
            }
            return .palette(
                id: try map.string("id"),
                title: try map.string("title"),
                options: try map.list("options").map { option in
                    guard let iconMap = option.object("icon") else { throw DecodeError.missing("option.icon") }
                    return PaletteOption(
                        id: try option.string("id"),
                        title: try option.string("title"),
                        icon: try icon(iconMap),
                        isSelected: option.bool("selected", default: false)
                    )
                },
                selection: selection
            )
        default:
            throw DecodeError.invalid("menu.type")
        }
    }

    static func state(_ value: String?) throws -> MenuItemState {
        switch value ?? "off" {
        case "off": return .off
        case "on": return .on
        case "mixed": return .mixed
        default: throw DecodeError.invalid("state")
        }
    }

    static func shortcut(_ map: JSON) throws -> KeyShortcut {
        KeyShortcut(try map.string("key"), modifiers: modifiers(map["modifiers"] as? [String] ?? ["command"]))
    }

    static func modifiers(_ names: [String]) -> MenubarModifiers {
        var value: MenubarModifiers = []
        for name in names {
            switch name {
            case "shift": value.insert(.shift)
            case "control": value.insert(.control)
            case "option": value.insert(.option)
            case "command": value.insert(.command)
            default: break
            }
        }
        return value
    }

    static func badge(_ map: JSON) throws -> MenuBadge {
        let count = Int(map.double("count", default: 0))
        switch try map.string("type") {
        case "count": return .count(count)
        case "text": return .text(try map.string("text"))
        case "newItems": return .newItems(count)
        case "alerts": return .alerts(count)
        case "updates": return .updates(count)
        default: throw DecodeError.invalid("badge.type")
        }
    }
}

enum Encode {
    static func modifiers(_ value: MenubarModifiers) -> [String] {
        var names: [String] = []
        if value.contains(.shift) { names.append("shift") }
        if value.contains(.control) { names.append("control") }
        if value.contains(.option) { names.append("option") }
        if value.contains(.command) { names.append("command") }
        return names
    }

    static func event(_ event: MenubarEvent) -> JSON {
        switch event {
        case let .clicked(itemId, button, modifiers):
            return [
                "type": "clicked",
                "itemId": itemId,
                "button": button == .left ? "left" : "right",
                "modifiers": Self.modifiers(modifiers),
            ]
        case let .menuItemSelected(itemId, entryId):
            return ["type": "menuItemSelected", "itemId": itemId, "entryId": entryId]
        case let .paletteChanged(itemId, paletteId, selectedIds):
            return ["type": "paletteChanged", "itemId": itemId, "paletteId": paletteId, "selectedIds": selectedIds]
        case let .menuOpened(itemId):
            return ["type": "menuOpened", "itemId": itemId]
        case let .menuClosed(itemId):
            return ["type": "menuClosed", "itemId": itemId]
        case let .popoverShown(itemId):
            return ["type": "panelOpened", "itemId": itemId]
        case let .popoverClosed(itemId):
            return ["type": "panelClosed", "itemId": itemId]
        }
    }
}
