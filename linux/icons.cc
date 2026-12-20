#include "icons.h"

#include <gtk/gtk.h>

#include <cmath>
#include <cstring>

namespace {

const char* LookupString(FlValue* map, const char* key) {
  FlValue* value = fl_value_lookup_string(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_STRING) {
    return nullptr;
  }
  return fl_value_get_string(value);
}

bool LookupBool(FlValue* map, const char* key, bool fallback) {
  FlValue* value = fl_value_lookup_string(map, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_BOOL) {
    return fallback;
  }
  return fl_value_get_bool(value);
}

GdkPixbuf* PixbufFromBytes(const uint8_t* data, size_t length) {
  GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
  GdkPixbuf* result = nullptr;
  if (gdk_pixbuf_loader_write(loader, data, length, nullptr) &&
      gdk_pixbuf_loader_close(loader, nullptr)) {
    GdkPixbuf* pixbuf = gdk_pixbuf_loader_get_pixbuf(loader);
    if (pixbuf != nullptr) result = GDK_PIXBUF(g_object_ref(pixbuf));
  } else {
    gdk_pixbuf_loader_close(loader, nullptr);
  }
  g_object_unref(loader);
  return result;
}

}  // namespace

IconImage::IconImage(const IconImage& other)
    : theme_name_(other.theme_name_),
      pixbuf_(other.pixbuf_ ? GDK_PIXBUF(g_object_ref(other.pixbuf_))
                            : nullptr),
      template_(other.template_) {}

IconImage& IconImage::operator=(const IconImage& other) {
  if (this == &other) return *this;
  if (pixbuf_ != nullptr) g_object_unref(pixbuf_);
  theme_name_ = other.theme_name_;
  pixbuf_ = other.pixbuf_ ? GDK_PIXBUF(g_object_ref(other.pixbuf_)) : nullptr;
  template_ = other.template_;
  return *this;
}

IconImage::~IconImage() {
  if (pixbuf_ != nullptr) g_object_unref(pixbuf_);
}

bool IconImage::Decode(FlValue* map) {
  if (map == nullptr || fl_value_get_type(map) != FL_VALUE_TYPE_MAP) {
    return false;
  }
  const char* type = LookupString(map, "type");
  if (type == nullptr) return false;

  if (strcmp(type, "sfSymbol") == 0) {
    const char* linux_name = LookupString(map, "linuxName");
    if (linux_name == nullptr || linux_name[0] == '\0') return false;
    theme_name_ = linux_name;
    return true;
  }

  if (strcmp(type, "bytes") == 0) {
    FlValue* data = fl_value_lookup_string(map, "data");
    if (data == nullptr ||
        fl_value_get_type(data) != FL_VALUE_TYPE_UINT8_LIST) {
      return false;
    }
    pixbuf_ = PixbufFromBytes(fl_value_get_uint8_list(data),
                              fl_value_get_length(data));
    template_ = LookupBool(map, "template", true);
    return pixbuf_ != nullptr;
  }
  return false;
}

GdkPixbuf* IconImage::Render(int height, guint32 template_rgb) const {
  if (pixbuf_ == nullptr || height <= 0) return nullptr;
  int source_width = gdk_pixbuf_get_width(pixbuf_);
  int source_height = gdk_pixbuf_get_height(pixbuf_);
  if (source_width <= 0 || source_height <= 0) return nullptr;

  int width = static_cast<int>(
      std::lround(static_cast<double>(source_width) * height / source_height));
  if (width < 1) width = 1;

  GdkPixbuf* scaled =
      gdk_pixbuf_scale_simple(pixbuf_, width, height, GDK_INTERP_BILINEAR);
  if (scaled == nullptr) return nullptr;
  GdkPixbuf* rgba = gdk_pixbuf_add_alpha(scaled, FALSE, 0, 0, 0);
  g_object_unref(scaled);
  if (rgba == nullptr) return nullptr;

  // A template image is a shape: keep its transparency and paint it in one
  // color, the way macOS paints template images to match the menu bar.
  if (template_) {
    guchar red = (template_rgb >> 16) & 0xff;
    guchar green = (template_rgb >> 8) & 0xff;
    guchar blue = template_rgb & 0xff;
    int rowstride = gdk_pixbuf_get_rowstride(rgba);
    guchar* pixels = gdk_pixbuf_get_pixels(rgba);
    for (int y = 0; y < height; y++) {
      guchar* row = pixels + y * rowstride;
      for (int x = 0; x < width; x++) {
        row[x * 4 + 0] = red;
        row[x * 4 + 1] = green;
        row[x * 4 + 2] = blue;
      }
    }
  }
  return rgba;
}

GVariant* IconImage::ToPixmaps(guint32 template_rgb) const {
  GVariantBuilder builder;
  g_variant_builder_init(&builder, G_VARIANT_TYPE("a(iiay)"));
  if (pixbuf_ != nullptr) {
    // Hosts pick the size that fits their panel best.
    const int heights[] = {16, 22, 24, 32, 48, 64};
    for (int height : heights) {
      GdkPixbuf* image = Render(height, template_rgb);
      if (image == nullptr) continue;
      int width = gdk_pixbuf_get_width(image);
      int rowstride = gdk_pixbuf_get_rowstride(image);
      const guchar* pixels = gdk_pixbuf_read_pixels(image);

      gsize size = static_cast<gsize>(width) * height * 4;
      guchar* argb = static_cast<guchar*>(g_malloc(size));
      for (int y = 0; y < height; y++) {
        const guchar* row = pixels + y * rowstride;
        for (int x = 0; x < width; x++) {
          guchar* out = argb + (static_cast<gsize>(y) * width + x) * 4;
          out[0] = row[x * 4 + 3];
          out[1] = row[x * 4 + 0];
          out[2] = row[x * 4 + 1];
          out[3] = row[x * 4 + 2];
        }
      }
      GVariant* bytes = g_variant_new_from_data(G_VARIANT_TYPE_BYTESTRING,
                                                argb, size, TRUE, g_free, argb);
      g_variant_builder_add(&builder, "(ii@ay)", width, height, bytes);
      g_object_unref(image);
    }
  }
  return g_variant_builder_end(&builder);
}

GBytes* IconImage::ToPng(int height, guint32 template_rgb) const {
  GdkPixbuf* image = Render(height, template_rgb);
  if (image == nullptr) return nullptr;
  gchar* buffer = nullptr;
  gsize size = 0;
  GBytes* result = nullptr;
  if (gdk_pixbuf_save_to_buffer(image, &buffer, &size, "png", nullptr,
                                nullptr)) {
    result = g_bytes_new_take(buffer, size);
  }
  g_object_unref(image);
  return result;
}

guint32 MenuTemplateColor() {
  GtkSettings* settings = gtk_settings_get_default();
  if (settings == nullptr) return 0x000000;
  gboolean prefer_dark = FALSE;
  gchar* theme = nullptr;
  g_object_get(settings, "gtk-application-prefer-dark-theme", &prefer_dark,
               "gtk-theme-name", &theme, nullptr);
  bool dark = prefer_dark;
  if (theme != nullptr) {
    gchar* lower = g_ascii_strdown(theme, -1);
    if (strstr(lower, "dark") != nullptr) dark = true;
    g_free(lower);
    g_free(theme);
  }
  return dark ? 0xffffff : 0x000000;
}
