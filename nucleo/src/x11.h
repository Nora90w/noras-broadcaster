#pragma once
#ifndef _WIN32
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#undef None
#undef Bool
#undef Status
#undef Success
/// Conexión que comparten la tarjeta y las capturas. Se usa con XInitThreads.
Display *x_display();
#endif
