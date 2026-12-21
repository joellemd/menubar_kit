#ifndef MENUBAR_KIT_LOG_H_
#define MENUBAR_KIT_LOG_H_

#include <glib.h>

#include <cstdlib>

// Prints a "[menubar_kit]" line when the app runs with MENUBAR_KIT_LOG=1.
#define MENUBAR_LOG(...)                                   \
  do {                                                     \
    static const bool enabled = g_getenv("MENUBAR_KIT_LOG") != nullptr; \
    if (enabled) g_message("[menubar_kit] " __VA_ARGS__);  \
  } while (0)

#endif  // MENUBAR_KIT_LOG_H_
