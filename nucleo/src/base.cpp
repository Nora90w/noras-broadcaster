#include "base.h"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <psapi.h>
#else
#include <ctime>
#include <pthread.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

static std::mutex out_lock;
static FILE *wire = stdout;
/// Los mensajes a la app salen por su propio canal. Lo que una biblioteca escriba por su cuenta va al de errores y no los rompe.
void open_wire()
{
	fflush(stdout);
	if (int mine = dup(fileno(stdout)); mine >= 0) {
#ifdef _WIN32
		_setmode(mine, _O_BINARY);
#endif
		if (FILE *f = fdopen(mine, "wb"))
			wire = f;
		dup2(fileno(stderr), fileno(stdout));
	}
}
void emit(const json &d)
{
	Str s = d.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
	std::lock_guard<std::mutex> l(out_lock);
	fwrite(s.data(), 1, s.size(), wire);
	fflush(wire);
}
void event(const char *name, json d)
{
	d["ev"] = name;
	emit(d);
}
void note(Level level, const char *format, ...)
{
	char s[4096];
	va_list a;
	va_start(a, format);
	vsnprintf(s, sizeof s, format, a);
	va_end(a);
	event("registro", {{"nivel", int(level)}, {"texto", s}});
}

#ifdef _WIN32
uint64_t now_ns()
{
	static const LARGE_INTEGER hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
	LARGE_INTEGER c;
	QueryPerformanceCounter(&c);
	return uint64_t(c.QuadPart / hz.QuadPart) * SEC + uint64_t(c.QuadPart % hz.QuadPart) * SEC / uint64_t(hz.QuadPart);
}
void sleep_ms(uint32_t ms) { Sleep(ms); }
/// Reloj fino de Windows 10; en los anteriores no existe.
static HANDLE fine_timer()
{
	thread_local HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2, TIMER_ALL_ACCESS);
	return timer;
}
void nap_until(uint64_t ns)
{
	uint64_t now = now_ns();
	if (ns <= now)
		return;
	HANDLE timer = fine_timer();
	if (!timer) {
		Sleep(DWORD((ns - now + 999999) / 1000000));
		return;
	}
	LARGE_INTEGER t;
	t.QuadPart = -int64_t((ns - now + 99) / 100);
	SetWaitableTimerEx(timer, &t, 0, nullptr, nullptr, nullptr, 0);
	WaitForSingleObject(timer, 1000);
}
void sleep_until(uint64_t ns)
{
	HANDLE timer = fine_timer();
	uint64_t now = now_ns();
	if (ns <= now)
		return;
	if (timer && ns - now > 600000) {
		LARGE_INTEGER t;
		t.QuadPart = -int64_t((ns - now - 500000) / 100);
		SetWaitableTimerEx(timer, &t, 0, nullptr, nullptr, nullptr, 0);
		WaitForSingleObject(timer, 1000);
	} else if (!timer && ns - now > 2000000)
		Sleep(DWORD((ns - now) / 1000000 - 1));
	while (now_ns() < ns)
		YieldProcessor();
}
void name_thread(const char *name)
{
	// No está en los Windows 10 más viejos.
	static auto set = reinterpret_cast<HRESULT(WINAPI *)(HANDLE, PCWSTR)>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"));
	if (set)
		set(GetCurrentThread(), std::wstring(name, name + strlen(name)).c_str());
}
static uint64_t cpu_time()
{
	FILETIME a, b, k, u;
	GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
	auto v = [](FILETIME f) { return uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime; };
	return (v(k) + v(u)) * 100;
}
double ram_mb()
{
	// La memoria propia en uso, la misma que muestra el Administrador de tareas. Sale de la lista de procesos del sistema (5).
	using Ask = LONG(__stdcall *)(ULONG, void *, ULONG, ULONG *);
	static auto ask = reinterpret_cast<Ask>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
	std::vector<uint64_t> b(1 << 16);
	ULONG n = 0;
	while (ask && ask(5, b.data(), ULONG(b.size() * 8), &n) != 0) {
		if (b.size() > 1 << 22)
			return 0;
		b.resize(std::max<size_t>(n / 8 + 8192, b.size() * 2));
	}
	for (size_t at = 0; ask && at / 8 + 11 <= b.size();) {
		const uint64_t *p = &b[at / 8];
		if (p[10] == GetCurrentProcessId())
			return double(p[1]) / 1048576;
		if (!uint32_t(p[0]))
			break;
		at += uint32_t(p[0]);
	}
	return 0;
}
#else
uint64_t now_ns()
{
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return uint64_t(t.tv_sec) * SEC + uint64_t(t.tv_nsec);
}
void sleep_ms(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void sleep_until(uint64_t ns)
{
	timespec t = {time_t(ns / SEC), long(ns % SEC)};
	while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) == EINTR) {}
}
void nap_until(uint64_t ns) { sleep_until(ns); }
void name_thread(const char *name) { pthread_setname_np(pthread_self(), name); }
static uint64_t cpu_time()
{
	rusage r;
	getrusage(RUSAGE_SELF, &r);
	return uint64_t(r.ru_utime.tv_sec + r.ru_stime.tv_sec) * SEC + uint64_t(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1000;
}
double ram_mb()
{
	long all = 0, mine = 0;
	if (FILE *f = fopen("/proc/self/statm", "r")) {
		if (fscanf(f, "%ld %ld", &all, &mine) != 2)
			mine = 0;
		fclose(f);
	}
	return double(mine) * double(sysconf(_SC_PAGESIZE)) / 1048576;
}
#endif
double cpu_percent()
{
	static uint64_t used = cpu_time(), at = now_ns();
	uint64_t u = cpu_time(), t = now_ns();
	double r = t > at ? double(u - used) * 100 / double(t - at) / std::max(1u, std::thread::hardware_concurrency()) : 0;
	used = u, at = t;
	return r;
}
