// Una hoja falsa para hoja.py: arriba un cuadro rojo quieto, abajo uno verde que se mueve. Escribe el id de su ventana.
#include <X11/Xlib.h>
#include <stdio.h>
#include <unistd.h>
int main(void)
{
	Display *d = XOpenDisplay(NULL);
	XSetWindowAttributes a = {.override_redirect = True, .background_pixel = 0x010101};
	Window w = XCreateWindow(d, DefaultRootWindow(d), 0, -2400, 1920, 2164, 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixel, &a);
	GC g = XCreateGC(d, w, 0, NULL);
	XMapWindow(d, w);
	XSync(d, False);
	printf("%lu\n", w);
	fflush(stdout);
	for (int n = 0;; n++) {
		XSetForeground(d, g, 0xff0000);
		XFillRectangle(d, w, g, 100, 100, 400, 400);
		XClearArea(d, w, 0, 1084, 1920, 1080, False);
		XSetForeground(d, g, 0x00ff00);
		XFillRectangle(d, w, g, 100 + n % 200, 1184, 400, 400);
		XSync(d, False);
		usleep(16000);
	}
}
