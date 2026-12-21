#ifndef MENUBAR_KIT_ICONS_H_
#define MENUBAR_KIT_ICONS_H_

#include <flutter_linux/flutter_linux.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include <string>

// An icon sent by the Dart side: a theme icon name (from an SF Symbol's
// linuxName), or an image.
class IconImage {
 public:
  IconImage() = default;
  IconImage(const IconImage& other);
  IconImage& operator=(const IconImage& other);
  ~IconImage();

  // Reads a map made by MenubarIcon.toMap(). Returns false for an icon that
  // cannot be shown on Linux (an SF Symbol without linuxName, or image data
  // GdkPixbuf cannot read, such as PDF).
  bool Decode(FlValue* map);

  bool IsEmpty() const { return theme_name_.empty() && pixbuf_ == nullptr; }
  const std::string& theme_name() const { return theme_name_; }

  // The image as StatusNotifierItem pixmaps (a(iiay), ARGB32 in network byte
  // order) at a few heights. Template images are drawn in `template_rgb`.
  // Returns an empty array when the icon is a theme name.
  GVariant* ToPixmaps(guint32 template_rgb) const;

  // The image as PNG bytes `height` pixels tall, or nullptr.
  GBytes* ToPng(int height, guint32 template_rgb) const;

 private:
  GdkPixbuf* Render(int height, guint32 template_rgb) const;

  std::string theme_name_;
  GdkPixbuf* pixbuf_ = nullptr;
  bool template_ = true;
};

// The color for template images in menus: white for dark GTK themes, black
// otherwise.
guint32 MenuTemplateColor();

#endif  // MENUBAR_KIT_ICONS_H_
