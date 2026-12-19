import AppKit
import CoreServices
import FlutterMacOS

/// Prints a `[menubar_kit]` line in debug builds only.
func menubarDebugLog(_ message: @autoclosure () -> String) {
    #if DEBUG
    NSLog("[menubar_kit] %@", message())
    #endif
}

/// Registered once by the app's own engine and once by each panel engine.
/// Every instance forwards its calls to the shared `MenubarHub`.
public class MenubarKitPlugin: NSObject, FlutterPlugin {
    /// Optional: lets panels use every plugin your app uses (shared_preferences,
    /// url_launcher and so on). Set it in MainFlutterWindow.swift:
    ///
    ///     MenubarKitPlugin.registerPanelPlugins = { registry in
    ///         RegisterGeneratedPlugins(registry: registry)
    ///     }
    ///
    /// Without it, panels still get menubar_kit itself, so they can talk to
    /// the app, resize and close.
    public static var registerPanelPlugins: ((FlutterPluginRegistry) -> Void)?

    /// Set by the hub while a panel engine registers its plugins, so that
    /// instance knows which panel it belongs to.
    static var registeringPanelId: String?

    /// The instance created by the last panel engine registration, so the hub
    /// can keep it with that engine.
    static var lastPanelInstance: MenubarKitPlugin?

    static let channelName = "menubar_kit"

    /// nil for the app's own engine, the item id for a panel engine. Changes
    /// when a parked engine is reused for another item.
    var panelId: String?
    let channel: FlutterMethodChannel

    init(panelId: String?, channel: FlutterMethodChannel) {
        self.panelId = panelId
        self.channel = channel
        super.init()
    }

    public static func register(with registrar: FlutterPluginRegistrar) {
        let channel = FlutterMethodChannel(name: channelName, binaryMessenger: registrar.messenger)
        let instance = MenubarKitPlugin(panelId: registeringPanelId, channel: channel)
        if registeringPanelId != nil {
            lastPanelInstance = instance
        }
        registrar.addMethodCallDelegate(instance, channel: channel)
        Task { @MainActor in
            MenubarHub.shared.attach(instance)
        }
    }

    public func handle(_ call: FlutterMethodCall, result: @escaping FlutterResult) {
        Task { @MainActor in
            MenubarHub.shared.handle(call, from: self, result: result)
        }
    }
}

/// Owns the status items (through MenubarController), the panel engines, and
/// relays messages between the app engine and the panel engines.
@MainActor
final class MenubarHub {
    static let shared = MenubarHub()

    private struct PanelRuntime {
        let engine: FlutterEngine
        let viewController: NSViewController
        let entrypoint: String
        let plugin: MenubarKitPlugin?
    }

    /// Engines of removed panels, kept for the next panel with the same
    /// entrypoint. Shutting a Flutter engine down leaves memory behind inside
    /// Flutter, so reusing engines keeps memory flat when panels come and go.
    private var parked: [String: [PanelRuntime]] = [:]

    /// A parked panel is told it is hidden, so its animations stop
    /// (`runMenubarPanel` wraps the panel in a TickerMode).
    private func park(_ runtime: PanelRuntime) {
        setVisible(false, runtime)
        parked[runtime.entrypoint, default: []].append(runtime)
    }

    /// Tells a panel whether its popover is on screen. Panels pause their
    /// animations while hidden.
    private func setVisible(_ visible: Bool, _ runtime: PanelRuntime?) {
        runtime?.plugin?.channel.invokeMethod("setVisible", arguments: visible)
    }

    private let controller = MenubarController()
    private var appChannel: FlutterMethodChannel?
    private var panelChannels: [String: FlutterMethodChannel] = [:]
    private var panelSpecs: [String: Decode.Panel] = [:]
    private var panels: [String: PanelRuntime] = [:]

    private init() {
        controller.onEvent = { [weak self] event in
            self?.dispatch(event)
        }
        controller.popoverContent = { [weak self] itemId in
            self?.panelViewController(for: itemId)
        }
    }

    func attach(_ plugin: MenubarKitPlugin) {
        if let panelId = plugin.panelId {
            panelChannels[panelId] = plugin.channel
        } else {
            appChannel = plugin.channel
        }
    }

    // MARK: - Calls from Dart

    func handle(_ call: FlutterMethodCall, from plugin: MenubarKitPlugin, result: FlutterResult) {
        attach(plugin)
        let args = call.arguments as? JSON ?? [:]

        do {
            switch call.method {
            case "createItem", "updateItem":
                let id = try args.string("id")
                guard let configMap = args.object("config") else { throw DecodeError.missing("config") }
                let config = try Decode.itemConfig(configMap)
                let panel = try configMap.object("panel").map(Decode.panelConfig)
                setPanelSpec(panel, for: id)
                // Creating an id that exists updates it, so hot restart works.
                if controller.config(for: id) == nil {
                    try controller.createItem(id: id, config: config)
                    if keepRunningEnabled { installKeepRunning() }
                } else {
                    try controller.updateItem(id: id, config: config)
                }
                if let panel, panel.preload {
                    _ = ensurePanel(for: id)
                }
                result(nil)

            case "removeItem":
                let id = try args.string("id")
                try controller.removeItem(id: id)
                setPanelSpec(nil, for: id)
                result(nil)

            case "showMenu":
                try controller.showMenu(id: try targetId(args, plugin))
                result(nil)

            case "openPanel":
                try controller.showPopover(id: try targetId(args, plugin))
                result(nil)

            case "closePanel":
                try controller.closePopover(id: try targetId(args, plugin))
                result(nil)

            case "togglePanel":
                try controller.togglePopover(id: try targetId(args, plugin))
                result(nil)

            case "setPanelSize":
                let id = try targetId(args, plugin)
                let width = args.double("width", default: 0)
                let height = args.double("height", default: 0)
                guard width > 0, height > 0 else { throw DecodeError.invalid("size") }
                try controller.updateItem(id: id) { config in
                    config.popover?.size = CGSize(width: width, height: height)
                }
                result(nil)

            case "panelId":
                result(plugin.panelId)

            case "showMainWindow":
                // The main window is the one whose content is the app's own
                // Flutter view, not a panel's container.
                let main = mainWindow()
                if #available(macOS 14.0, *) {
                    NSApp.activate()
                } else {
                    NSApp.activate(ignoringOtherApps: true)
                }
                main?.makeKeyAndOrderFront(nil)
                result(main != nil)

            case "quit":
                result(nil)
                NSApp.terminate(nil)

            case "setKeepRunning":
                keepRunningEnabled = args.bool("enabled", default: true)
                if keepRunningEnabled, controller.itemIds.isEmpty == false {
                    installKeepRunning()
                } else if !keepRunningEnabled {
                    removeKeepRunning()
                }
                result(nil)

            case "releaseUnusedPanels":
                result(releaseParkedEngines())

            case "setShowInDock":
                let show = args.bool("show", default: true)
                NSApp.setActivationPolicy(show ? .regular : .accessory)
                result(nil)

            case "send":
                let from = plugin.panelId ?? "app"
                let to = args.optionalString("to") ?? "app"
                let message: JSON = ["from": from, "data": args["data"] ?? NSNull()]
                let channel = (to == "app") ? appChannel : panelChannels[to]
                channel?.invokeMethod("onMessage", arguments: message)
                result(channel != nil)

            default:
                result(FlutterMethodNotImplemented)
            }
        } catch let error as MenubarError {
            result(FlutterError(code: "menubar_error", message: "\(error)", details: nil))
        } catch {
            result(FlutterError(code: "invalid_arguments", message: "\(error)", details: nil))
        }
    }

    /// A panel calling openPanel/closePanel/etc. without an id means itself.
    private func targetId(_ args: JSON, _ plugin: MenubarKitPlugin) throws -> String {
        if let id = args.optionalString("id") { return id }
        if let id = plugin.panelId { return id }
        throw DecodeError.missing("id")
    }

    // MARK: - Events to Dart

    private func dispatch(_ event: MenubarEvent) {
        let payload = Encode.event(event)
        appChannel?.invokeMethod("onEvent", arguments: payload)

        // Panels also hear when they open and close, so they can refresh.
        switch event {
        case let .popoverShown(itemId):
            panelChannels[itemId]?.invokeMethod("onEvent", arguments: payload)
        case let .popoverClosed(itemId):
            panelChannels[itemId]?.invokeMethod("onEvent", arguments: payload)
            setVisible(false, panels[itemId])
        default:
            break
        }
    }

    // MARK: - Keep running after the window closes

    /// On by default: an app with a menu bar item should not quit when its
    /// window closes. Flutter's template answers "yes, quit" from
    /// applicationShouldTerminateAfterLastWindowClosed, so the plugin swaps
    /// that answer at runtime while keep-running is on.
    private var keepRunningEnabled = true
    private let reopenHandler = ReopenHandler()

    private func mainWindow() -> NSWindow? {
        NSApp.windows.first { $0.contentViewController is FlutterViewController }
    }

    private func installKeepRunning() {
        KeepRunning.isOn = true
        KeepRunning.installOverride()

        // A click on the Dock icon sends a "reopen" event. FlutterAppDelegate
        // does not pass it to plugins, so listen for the event itself and
        // bring the closed window back.
        reopenHandler.onReopen = { [weak self] in
            guard let window = self?.mainWindow(), !window.isVisible else { return }
            window.makeKeyAndOrderFront(nil)
        }
        NSAppleEventManager.shared().setEventHandler(
            reopenHandler,
            andSelector: #selector(ReopenHandler.handleReopen(_:withReplyEvent:)),
            forEventClass: AEEventClass(kCoreEventClass),
            andEventID: AEEventID(kAEReopenApplication)
        )
    }

    private func removeKeepRunning() {
        KeepRunning.isOn = false
        NSAppleEventManager.shared().removeEventHandler(
            forEventClass: AEEventClass(kCoreEventClass),
            andEventID: AEEventID(kAEReopenApplication)
        )
    }

    // MARK: - Panel engines

    private func setPanelSpec(_ spec: Decode.Panel?, for id: String) {
        let previous = panelSpecs[id]
        panelSpecs[id] = spec
        // A removed panel, or a new entrypoint, parks the old engine.
        if spec == nil || spec?.entrypoint != previous?.entrypoint {
            if let runtime = panels.removeValue(forKey: id) {
                try? controller.closePopover(id: id)
                panelChannels[id] = nil
                park(runtime)
                menubarDebugLog("engine parked for reuse: \(runtime.entrypoint)")
            }
        }
    }

    /// Shuts down every parked engine, for apps that want the memory back and
    /// will not recreate those panels.
    private func releaseParkedEngines() -> Int {
        var count = 0
        for runtime in parked.values.flatMap({ $0 }) {
            (runtime.viewController as? PanelContainerViewController)?.tearDown()
            runtime.engine.shutDownEngine()
            count += 1
        }
        parked.removeAll()
        menubarDebugLog("released \(count) parked engine(s)")
        return count
    }

    private func panelViewController(for id: String) -> NSViewController? {
        let runtime = ensurePanel(for: id)
        // Unpause before the popover shows, so the first frame is live.
        setVisible(true, runtime)
        return runtime?.viewController
    }

    private func ensurePanel(for id: String) -> PanelRuntime? {
        if let existing = panels[id] { return existing }
        guard let spec = panelSpecs[id] else { return nil }

        if var waiting = parked[spec.entrypoint], let reused = waiting.popLast() {
            parked[spec.entrypoint] = waiting.isEmpty ? nil : waiting
            reused.plugin?.panelId = id
            if let plugin = reused.plugin {
                panelChannels[id] = plugin.channel
            }
            panels[id] = reused
            menubarDebugLog("engine reused: \(spec.entrypoint) for \(id)")
            return reused
        }

        let engine = FlutterEngine(name: "menubar_kit.\(id)", project: nil, allowHeadlessExecution: false)

        // Attach the view controller BEFORE running the engine, the same order
        // FlutterViewController(project:) uses. With the engine started
        // headless first, the panel rendered but no clicks reached it.
        let viewController = FlutterViewController(engine: engine, nibName: nil, bundle: nil)
        // Transparent, so the popover's own material shows behind the widgets.
        viewController.backgroundColor = .clear
        // A popover is rarely the key window of an active app. Flutter's
        // default only tracks the mouse in the key window.
        viewController.mouseTrackingMode = .always

        MenubarKitPlugin.registeringPanelId = id
        if let registerAll = MenubarKitPlugin.registerPanelPlugins {
            registerAll(engine)
        } else {
            MenubarKitPlugin.register(with: engine.registrar(forPlugin: "MenubarKitPlugin"))
        }
        MenubarKitPlugin.registeringPanelId = nil
        let plugin = MenubarKitPlugin.lastPanelInstance
        MenubarKitPlugin.lastPanelInstance = nil

        engine.run(withEntrypoint: spec.entrypoint)

        let container = PanelContainerViewController(flutterViewController: viewController)
        let runtime = PanelRuntime(
            engine: engine,
            viewController: container,
            entrypoint: spec.entrypoint,
            plugin: plugin
        )
        panels[id] = runtime
        return runtime
    }
}

// MARK: - Panel view controller

/// What the popover actually shows. The Flutter view controller is added as
/// a child, so AppKit puts it in the responder chain properly; placed directly
/// as a popover's content, mouse events can skip it.
final class PanelContainerViewController: NSViewController {
    let flutterViewController: FlutterViewController

    init(flutterViewController: FlutterViewController) {
        self.flutterViewController = flutterViewController
        super.init(nibName: nil, bundle: nil)
    }

    @available(*, unavailable)
    required init?(coder: NSCoder) {
        fatalError("init(coder:) is not supported")
    }

    override func loadView() {
        let container = NSView(frame: NSRect(x: 0, y: 0, width: 360, height: 480))
        view = container

        addChild(flutterViewController)
        let flutterView = flutterViewController.view
        flutterView.frame = container.bounds
        flutterView.autoresizingMask = [.width, .height]
        container.addSubview(flutterView)
    }

    override func viewDidAppear() {
        super.viewDidAppear()
        // Give the Flutter view keyboard and mouse focus inside the popover.
        view.window?.makeFirstResponder(flutterViewController.view)
    }

    /// Detaches the Flutter view controller so it can be freed.
    func tearDown() {
        flutterViewController.view.removeFromSuperview()
        flutterViewController.removeFromParent()
    }
}

/// Receives the "reopen" Apple event that a Dock click sends.
final class ReopenHandler: NSObject {
    var onReopen: (() -> Void)?

    @objc func handleReopen(_ event: NSAppleEventDescriptor, withReplyEvent reply: NSAppleEventDescriptor) {
        onReopen?()
    }
}

/// Replaces the app delegate's applicationShouldTerminateAfterLastWindowClosed
/// so it answers "keep running" while `isOn` is true, and the app's own
/// answer otherwise.
enum KeepRunning {
    static var isOn = false
    private static var installed = false
    private static var originalIMP: IMP?

    private typealias Original = @convention(c) (AnyObject, Selector, NSApplication) -> Bool

    static func installOverride() {
        guard !installed, let delegate = NSApp.delegate, let cls = object_getClass(delegate) else { return }
        installed = true

        let selector = #selector(NSApplicationDelegate.applicationShouldTerminateAfterLastWindowClosed(_:))
        let replacement: @convention(block) (AnyObject, NSApplication) -> Bool = { target, app in
            if isOn { return false }
            guard let original = originalIMP else { return false }
            return unsafeBitCast(original, to: Original.self)(target, selector, app)
        }
        let imp = imp_implementationWithBlock(replacement)

        if let method = class_getInstanceMethod(cls, selector) {
            originalIMP = method_setImplementation(method, imp)
        } else {
            class_addMethod(cls, selector, imp, "c@:@")
        }
        menubarDebugLog("The app keeps running when its window closes.")
    }
}
