// Lo poco que `cola.cpp` y `rtmp.cpp` piden a libobs, para usarlos también sin libobs.
#pragma once
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
inline size_t os_utf8_to_wcs_ptr(const char *s, size_t, wchar_t **out)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
	*out = static_cast<wchar_t *>(malloc(size_t(n) * sizeof(wchar_t)));
	return size_t(MultiByteToWideChar(CP_UTF8, 0, s, -1, *out, n));
}
inline void *os_dlopen(const char *name)
{
	wchar_t *w = nullptr;
	os_utf8_to_wcs_ptr(name, 0, &w);
	void *h = reinterpret_cast<void *>(LoadLibraryW(w));
	free(w);
	return h;
}
inline void *os_dlsym(void *h, const char *name) { return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(h), name)); }
#else
#include <dlfcn.h>
inline void *os_dlopen(const char *name) { return dlopen(name, RTLD_LAZY); }
inline void *os_dlsym(void *h, const char *name) { return dlsym(h, name); }
#endif
