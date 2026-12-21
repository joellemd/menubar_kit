import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';

import 'events.dart';

/// A message sent between the app and a panel.
class MenubarMessage {
  const MenubarMessage(this.from, this.data);

  /// `app`, or the id of the panel that sent it.
  final String from;

  /// Any value the standard message codec supports: null, bool, num,
  /// String, Uint8List, List and Map of those.
  final Object? data;
}

/// Shared by the app engine and every panel engine: each engine has its own
/// copy of this object and of the channel.
class MenubarChannel {
  MenubarChannel._() {
    channel.setMethodCallHandler(_handle);
  }

  static final MenubarChannel instance = MenubarChannel._();

  final MethodChannel channel = const MethodChannel('menubar_kit');
  final _events = StreamController<MenubarEvent>.broadcast();
  final _messages = StreamController<MenubarMessage>.broadcast();

  /// In a panel: whether its popover is on screen.
  final ValueNotifier<bool> visible = ValueNotifier<bool>(true);

  Stream<MenubarEvent> get events => _events.stream;
  Stream<MenubarMessage> get messages => _messages.stream;

  Future<T?> invoke<T>(String method, [Map<String, Object?>? args]) =>
      channel.invokeMethod<T>(method, args);

  Future<void> _handle(MethodCall call) async {
    final args = call.arguments;
    switch (call.method) {
      case 'onEvent':
        final event = MenubarEvent.fromMap(args as Map<Object?, Object?>);
        if (event != null) _events.add(event);
      case 'setVisible':
        visible.value = args == true;
        // A panel shown again must draw a new frame: its window may have
        // kept no picture while it was hidden.
        if (visible.value) SchedulerBinding.instance.scheduleForcedFrame();
      case 'onMessage':
        final map = args as Map<Object?, Object?>;
        _messages.add(MenubarMessage(map['from'] as String, map['data']));
    }
  }
}
