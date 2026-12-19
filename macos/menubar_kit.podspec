Pod::Spec.new do |s|
  s.name             = 'menubar_kit'
  s.version          = '0.1.0'
  s.summary          = 'macOS menu bar items with native menus and panels drawn by Flutter.'
  s.description      = <<-DESC
Status items in the macOS menu bar with native menus, accessibility labels,
and popover panels whose content is a Flutter widget tree.
                       DESC
  s.homepage         = 'https://pub.dev/packages/menubar_kit'
  s.license          = { :file => '../LICENSE' }
  s.author           = { 'Joelle Mahfoud' => '' }
  s.source           = { :path => '.' }
  s.source_files     = 'Classes/**/*'
  s.dependency 'FlutterMacOS'
  s.platform         = :osx, '10.15'
  s.pod_target_xcconfig = { 'DEFINES_MODULE' => 'YES' }
  s.swift_version    = '5.0'
end
