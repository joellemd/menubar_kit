import 'package:flutter_test/flutter_test.dart';
import 'package:menubar_kit/menubar_kit.dart';

void main() {
  test('menu actions get automatic ids and keep their callbacks', () async {
    var stopped = false;
    final encoder = MenuEncoder();
    final map = await MenubarMenuAction(
      'Stop primary',
      onSelected: () => stopped = true,
      shortcut: const MenubarShortcut('s'),
    ).encode(encoder);

    expect(map['title'], 'Stop primary');
    expect(map['enabled'], true);
    expect(map['shortcut'], {'key': 's', 'modifiers': ['command']});

    encoder.actions[map['id'] as String]!();
    expect(stopped, isTrue);
  });
}
