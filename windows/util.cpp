#include "util.h"

#include <flutter_windows.h>

#include <cstdarg>
#include <cstdio>
#include <variant>

namespace menubar_kit {

std::wstring Widen(const std::string& text) {
  if (text.empty()) return std::wstring();
  int length = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                   static_cast<int>(text.size()), nullptr, 0);
  if (length <= 0) return std::wstring();
  std::wstring result(static_cast<size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                      &result[0], length);
  return result;
}

const flutter::EncodableValue* Lookup(const flutter::EncodableValue* map,
                                      const char* key) {
  if (map == nullptr) return nullptr;
  const auto* entries = std::get_if<flutter::EncodableMap>(map);
  if (entries == nullptr) return nullptr;
  auto found = entries->find(flutter::EncodableValue(std::string(key)));
  if (found == entries->end()) return nullptr;
  return &found->second;
}

const std::string* LookupString(const flutter::EncodableValue* map,
                                const char* key) {
  const flutter::EncodableValue* value = Lookup(map, key);
  if (value == nullptr) return nullptr;
  return std::get_if<std::string>(value);
}

std::string StringOr(const flutter::EncodableValue* map, const char* key,
                     const std::string& fallback) {
  const std::string* value = LookupString(map, key);
  return value != nullptr ? *value : fallback;
}

bool BoolOr(const flutter::EncodableValue* map, const char* key,
            bool fallback) {
  const flutter::EncodableValue* value = Lookup(map, key);
  if (value == nullptr) return fallback;
  const bool* result = std::get_if<bool>(value);
  return result != nullptr ? *result : fallback;
}

double DoubleOr(const flutter::EncodableValue* map, const char* key,
                double fallback) {
  const flutter::EncodableValue* value = Lookup(map, key);
  if (value == nullptr) return fallback;
  if (const double* number = std::get_if<double>(value)) return *number;
  if (const int32_t* number = std::get_if<int32_t>(value)) {
    return static_cast<double>(*number);
  }
  if (const int64_t* number = std::get_if<int64_t>(value)) {
    return static_cast<double>(*number);
  }
  return fallback;
}

UINT DpiForPoint(POINT point) {
  HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTOPRIMARY);
  UINT dpi = FlutterDesktopGetDpiForMonitor(monitor);
  return dpi != 0 ? dpi : 96;
}

void Log(const char* format, ...) {
  static const bool enabled =
      GetEnvironmentVariableA("MENUBAR_KIT_LOG", nullptr, 0) > 0;
  if (!enabled) return;
  char message[512];
  va_list args;
  va_start(args, format);
  vsnprintf(message, sizeof(message), format, args);
  va_end(args);
  std::string line = std::string("[menubar_kit] ") + message + "\n";
  OutputDebugStringA(line.c_str());
  fputs(line.c_str(), stdout);
  fflush(stdout);
}

}  // namespace menubar_kit
