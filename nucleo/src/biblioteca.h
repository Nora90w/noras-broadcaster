// Abrir una biblioteca del sistema mientras el motor corre, en Windows y en Linux. Los nombres van en UTF-8.
#pragma once
#include <string>
#ifdef _WIN32
#include <windows.h>
inline std::wstring wide_name(const std::string &s)
{
	std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0)), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), int(w.size()));
	return w;
}
inline void *open_library(const char *name) { return reinterpret_cast<void *>(LoadLibraryW(wide_name(name).c_str())); }
inline void *symbol(void *h, const char *name) { return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(h), name)); }
#else
#include <dlfcn.h>
inline void *open_library(const char *name) { return dlopen(name, RTLD_LAZY); }
inline void *symbol(void *h, const char *name) { return dlsym(h, name); }
#endif
