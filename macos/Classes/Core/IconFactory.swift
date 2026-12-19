import AppKit

enum IconFactory {
    /// Height used for status item icons.
    static let statusItemHeight: CGFloat = 18
    /// Height used for icons inside menus.
    static let menuItemHeight: CGFloat = 16

    static func image(
        for icon: MenubarIcon,
        height: CGFloat,
        accessibilityDescription: String?
    ) -> NSImage? {
        switch icon {
        case let .sfSymbol(name, pointSize, weight):
            // SF Symbols need macOS 11; the plugin itself supports 10.15.
            guard #available(macOS 11.0, *),
                  let base = NSImage(systemSymbolName: name, accessibilityDescription: accessibilityDescription)
            else {
                return nil
            }
            let configuration = NSImage.SymbolConfiguration(pointSize: pointSize, weight: weight)
            let image = base.withSymbolConfiguration(configuration) ?? base
            image.isTemplate = true
            return image

        case let .imageData(data, isTemplate):
            guard let image = NSImage(data: data) else { return nil }
            return prepare(image, height: height, isTemplate: isTemplate, description: accessibilityDescription)

        case let .file(path, isTemplate):
            guard let image = NSImage(contentsOfFile: path) else { return nil }
            return prepare(image, height: height, isTemplate: isTemplate, description: accessibilityDescription)
        }
    }

    private static func prepare(
        _ image: NSImage,
        height: CGFloat,
        isTemplate: Bool,
        description: String?
    ) -> NSImage {
        if image.size.height > 0 {
            let scale = height / image.size.height
            image.size = NSSize(width: image.size.width * scale, height: height)
        }
        image.isTemplate = isTemplate
        image.accessibilityDescription = description
        return image
    }
}
