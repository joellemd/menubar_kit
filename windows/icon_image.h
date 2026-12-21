#ifndef MENUBAR_KIT_ICON_IMAGE_H_
#define MENUBAR_KIT_ICON_IMAGE_H_

#include <flutter/encodable_value.h>
#include <windows.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace menubar_kit {

// An icon sent by the Dart side, decoded once. SF Symbols do not exist on
// Windows: they decode to an empty icon.
class IconImage {
 public:
  // Reads a map made by MenubarIcon.toMap(). Returns false when there is no
  // image Windows can show (an SF Symbol, or data WIC cannot read, such as
  // PDF or SVG).
  bool Decode(const flutter::EncodableValue* map);

  bool IsEmpty() const { return pixels_ == nullptr; }

  // A `size` x `size` icon, the image fitted and centered. Template images
  // are drawn in `tint`. Returns nullptr when empty. The caller destroys it.
  HICON CreateIcon(int size, COLORREF tint) const;

  // The same image as a 32-bit premultiplied bitmap for a menu entry.
  HBITMAP CreateMenuBitmap(int size, COLORREF tint) const;

 private:
  // `size` x `size` premultiplied BGRA pixels.
  std::vector<uint8_t> Render(int size, COLORREF tint) const;

  // Decoded image: premultiplied BGRA, shared between copies.
  std::shared_ptr<const std::vector<uint8_t>> pixels_;
  UINT width_ = 0;
  UINT height_ = 0;
  bool template_ = true;
};

// The app's own icon (the runner's IDI_APP_ICON), for items whose icon
// Windows cannot show.
HICON CreateAppIcon(int size);

// White when the taskbar is dark, black when it is light.
COLORREF TaskbarTemplateColor();

}  // namespace menubar_kit

#endif  // MENUBAR_KIT_ICON_IMAGE_H_
