#ifndef MENUBAR_KIT_UTIL_H_
#define MENUBAR_KIT_UTIL_H_

#include <flutter/encodable_value.h>
#include <windows.h>

#include <string>

namespace menubar_kit {

// UTF-8 (Dart strings) to UTF-16 (Win32).
std::wstring Widen(const std::string& text);

// Map lookups on values sent by the Dart side.
const flutter::EncodableValue* Lookup(const flutter::EncodableValue* map,
                                      const char* key);
const std::string* LookupString(const flutter::EncodableValue* map,
                                const char* key);
std::string StringOr(const flutter::EncodableValue* map, const char* key,
                     const std::string& fallback);
bool BoolOr(const flutter::EncodableValue* map, const char* key,
            bool fallback);
double DoubleOr(const flutter::EncodableValue* map, const char* key,
                double fallback);

// DPI of the monitor that holds `point`, 96 at 100% scale.
UINT DpiForPoint(POINT point);

// Prints a "[menubar_kit]" line to the debugger and the console when the
// app runs with MENUBAR_KIT_LOG=1.
void Log(const char* format, ...);

}  // namespace menubar_kit

#endif  // MENUBAR_KIT_UTIL_H_
