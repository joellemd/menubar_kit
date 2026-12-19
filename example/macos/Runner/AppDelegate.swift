import Cocoa
import FlutterMacOS

// Unchanged from Flutter's template: menubar_kit keeps the app running when
// the window closes, so nothing needs to change here.
@main
class AppDelegate: FlutterAppDelegate {
  override func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
    return true
  }

  override func applicationSupportsSecureRestorableState(_ app: NSApplication) -> Bool {
    return true
  }
}
