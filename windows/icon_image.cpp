#include "icon_image.h"

#include <wincodec.h>

#include <algorithm>
#include <string>
#include <variant>

#include "util.h"

namespace menubar_kit {

namespace {

// Releases a COM pointer when it goes out of scope.
template <typename T>
class ComRef {
 public:
  ComRef() = default;
  ~ComRef() {
    if (pointer_ != nullptr) pointer_->Release();
  }
  ComRef(const ComRef&) = delete;
  ComRef& operator=(const ComRef&) = delete;

  T* get() const { return pointer_; }
  T* operator->() const { return pointer_; }
  T** put() { return &pointer_; }
  void** put_void() { return reinterpret_cast<void**>(&pointer_); }

 private:
  T* pointer_ = nullptr;
};

// Images larger than this are scaled down when decoded: tray and menu icons
// are small, and this keeps memory low.
constexpr UINT kMaxDecodedSize = 256;

IWICImagingFactory* Factory() {
  static IWICImagingFactory* factory = [] {
    IWICImagingFactory* created = nullptr;
    HRESULT result = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory, reinterpret_cast<void**>(&created));
    if (result == CO_E_NOTINITIALIZED) {
      // The Flutter runner initializes COM, but a custom runner may not.
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      result = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                reinterpret_cast<void**>(&created));
    }
    return SUCCEEDED(result) ? created : nullptr;
  }();
  return factory;
}

// Scales `source` to `width` x `height` premultiplied BGRA pixels.
bool Scale(IWICBitmapSource* source, UINT width, UINT height,
           std::vector<uint8_t>* out) {
  IWICImagingFactory* factory = Factory();
  if (factory == nullptr) return false;
  ComRef<IWICBitmapScaler> scaler;
  if (FAILED(factory->CreateBitmapScaler(scaler.put())) ||
      FAILED(scaler->Initialize(source, width, height,
                                WICBitmapInterpolationModeFant))) {
    return false;
  }
  out->assign(static_cast<size_t>(width) * height * 4, 0);
  return SUCCEEDED(scaler->CopyPixels(nullptr, width * 4,
                                      static_cast<UINT>(out->size()),
                                      out->data()));
}

HBITMAP CreateDib(int size, const std::vector<uint8_t>& pixels) {
  BITMAPV5HEADER header = {};
  header.bV5Size = sizeof(header);
  header.bV5Width = size;
  header.bV5Height = -size;  // Top-down rows.
  header.bV5Planes = 1;
  header.bV5BitCount = 32;
  header.bV5Compression = BI_BITFIELDS;
  header.bV5RedMask = 0x00FF0000;
  header.bV5GreenMask = 0x0000FF00;
  header.bV5BlueMask = 0x000000FF;
  header.bV5AlphaMask = 0xFF000000;

  void* bits = nullptr;
  HDC screen = GetDC(nullptr);
  HBITMAP bitmap =
      CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&header),
                       DIB_RGB_COLORS, &bits, nullptr, 0);
  ReleaseDC(nullptr, screen);
  if (bitmap == nullptr || bits == nullptr) return nullptr;
  std::copy(pixels.begin(), pixels.end(), static_cast<uint8_t*>(bits));
  return bitmap;
}

}  // namespace

bool IconImage::Decode(const flutter::EncodableValue* map) {
  pixels_.reset();
  width_ = 0;
  height_ = 0;
  if (StringOr(map, "type", "") != "bytes") return false;
  const flutter::EncodableValue* value = Lookup(map, "data");
  const auto* data =
      value != nullptr ? std::get_if<std::vector<uint8_t>>(value) : nullptr;
  if (data == nullptr || data->empty()) return false;
  template_ = BoolOr(map, "template", true);

  IWICImagingFactory* factory = Factory();
  if (factory == nullptr) return false;
  ComRef<IWICStream> stream;
  ComRef<IWICBitmapDecoder> decoder;
  ComRef<IWICBitmapFrameDecode> frame;
  ComRef<IWICFormatConverter> converter;
  if (FAILED(factory->CreateStream(stream.put())) ||
      FAILED(stream->InitializeFromMemory(
          const_cast<BYTE*>(data->data()), static_cast<DWORD>(data->size()))) ||
      FAILED(factory->CreateDecoderFromStream(
          stream.get(), nullptr, WICDecodeMetadataCacheOnDemand,
          decoder.put())) ||
      FAILED(decoder->GetFrame(0, frame.put())) ||
      FAILED(factory->CreateFormatConverter(converter.put())) ||
      FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom))) {
    Log("could not decode an icon (%zu bytes)", data->size());
    return false;
  }

  UINT width = 0;
  UINT height = 0;
  if (FAILED(converter->GetSize(&width, &height)) || width == 0 ||
      height == 0) {
    return false;
  }
  if (width > kMaxDecodedSize || height > kMaxDecodedSize) {
    double scale = static_cast<double>(kMaxDecodedSize) /
                   static_cast<double>(std::max(width, height));
    width = std::max(1u, static_cast<UINT>(width * scale));
    height = std::max(1u, static_cast<UINT>(height * scale));
  }
  auto pixels = std::make_shared<std::vector<uint8_t>>();
  if (!Scale(converter.get(), width, height, pixels.get())) return false;
  pixels_ = std::move(pixels);
  width_ = width;
  height_ = height;
  return true;
}

std::vector<uint8_t> IconImage::Render(int size, COLORREF tint) const {
  std::vector<uint8_t> canvas(static_cast<size_t>(size) * size * 4, 0);
  if (pixels_ == nullptr || size <= 0) return canvas;
  IWICImagingFactory* factory = Factory();
  if (factory == nullptr) return canvas;

  // Fit inside the square, keeping the aspect ratio.
  double scale = std::min(static_cast<double>(size) / width_,
                          static_cast<double>(size) / height_);
  UINT width = std::max(1u, static_cast<UINT>(width_ * scale + 0.5));
  UINT height = std::max(1u, static_cast<UINT>(height_ * scale + 0.5));
  width = std::min(width, static_cast<UINT>(size));
  height = std::min(height, static_cast<UINT>(size));

  ComRef<IWICBitmap> source;
  if (FAILED(factory->CreateBitmapFromMemory(
          width_, height_, GUID_WICPixelFormat32bppPBGRA, width_ * 4,
          static_cast<UINT>(pixels_->size()),
          const_cast<BYTE*>(pixels_->data()), source.put()))) {
    return canvas;
  }
  std::vector<uint8_t> scaled;
  if (!Scale(source.get(), width, height, &scaled)) return canvas;

  UINT left = (static_cast<UINT>(size) - width) / 2;
  UINT top = (static_cast<UINT>(size) - height) / 2;
  for (UINT y = 0; y < height; y++) {
    for (UINT x = 0; x < width; x++) {
      const uint8_t* from = &scaled[(static_cast<size_t>(y) * width + x) * 4];
      uint8_t* to =
          &canvas[(static_cast<size_t>(y + top) * size + x + left) * 4];
      uint8_t alpha = from[3];
      if (template_) {
        // A template image is a shape: keep its alpha, paint it `tint`.
        to[0] = static_cast<uint8_t>(GetBValue(tint) * alpha / 255);
        to[1] = static_cast<uint8_t>(GetGValue(tint) * alpha / 255);
        to[2] = static_cast<uint8_t>(GetRValue(tint) * alpha / 255);
      } else {
        to[0] = from[0];
        to[1] = from[1];
        to[2] = from[2];
      }
      to[3] = alpha;
    }
  }
  return canvas;
}

HICON IconImage::CreateIcon(int size, COLORREF tint) const {
  if (IsEmpty() || size <= 0) return nullptr;
  std::vector<uint8_t> pixels = Render(size, tint);
  // Icons take straight (not premultiplied) alpha.
  for (size_t i = 0; i < pixels.size(); i += 4) {
    uint8_t alpha = pixels[i + 3];
    if (alpha == 0 || alpha == 255) continue;
    for (size_t c = 0; c < 3; c++) {
      pixels[i + c] = static_cast<uint8_t>(
          std::min(255, pixels[i + c] * 255 / alpha));
    }
  }
  HBITMAP color = CreateDib(size, pixels);
  if (color == nullptr) return nullptr;
  // The mask is unused for 32-bit icons, but must exist.
  int mask_stride = ((size + 15) / 16) * 2;
  std::vector<uint8_t> mask_bits(static_cast<size_t>(mask_stride) * size, 0);
  HBITMAP mask = CreateBitmap(size, size, 1, 1, mask_bits.data());

  ICONINFO info = {};
  info.fIcon = TRUE;
  info.hbmMask = mask;
  info.hbmColor = color;
  HICON icon = CreateIconIndirect(&info);
  DeleteObject(color);
  if (mask != nullptr) DeleteObject(mask);
  return icon;
}

HBITMAP IconImage::CreateMenuBitmap(int size, COLORREF tint) const {
  if (IsEmpty() || size <= 0) return nullptr;
  return CreateDib(size, Render(size, tint));
}

HICON CreateAppIcon(int size) {
  // IDI_APP_ICON in the Flutter runner's resources.
  constexpr int kAppIconResource = 101;
  HANDLE icon = LoadImageW(GetModuleHandleW(nullptr),
                           MAKEINTRESOURCEW(kAppIconResource), IMAGE_ICON,
                           size, size, LR_DEFAULTCOLOR);
  if (icon != nullptr) return static_cast<HICON>(icon);
  HICON fallback = LoadIconW(nullptr, IDI_APPLICATION);
  // Shared system icons must not be destroyed: hand out a copy.
  return fallback != nullptr ? CopyIcon(fallback) : nullptr;
}

COLORREF TaskbarTemplateColor() {
  DWORD light = 0;
  DWORD size = sizeof(light);
  LSTATUS status = RegGetValueW(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
  bool light_taskbar = status == ERROR_SUCCESS && light != 0;
  return light_taskbar ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

}  // namespace menubar_kit
