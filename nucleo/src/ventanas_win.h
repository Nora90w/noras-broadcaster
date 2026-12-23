// Buscar y nombrar ventanas en Windows. Se guardan como «título:clase:programa», igual que OBS.
#pragma once
#ifdef _WIN32
#include "nucleo.h"
#include <windows.h>
/// `priority`: 0 por clase, 1 por título, 2 por programa. El título siempre desempata.
HWND find_window(const Str &value, int priority);
json window_options();
json priorities();
#endif
