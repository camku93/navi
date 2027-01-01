#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shape.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failed;

static int
onerror(Display *dpy, XErrorEvent *e)
{
	failed = 1;
	return 0;
}

static double
now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static int
run(char **argv)
{
	pid_t pid = fork();
	int status = 0;

	if (!pid) {
		execvp(argv[0], argv);
		_exit(127);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0)
		return 1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static Pixmap
wallpaper(Display *dpy, Window root)
{
	Atom type;
	Pixmap pix = None;
	unsigned long n, left;
	unsigned char *data = NULL;
	int format;

	if (XGetWindowProperty(dpy, root, XInternAtom(dpy, "_XROOTPMAP_ID", False), 0, 1, False, XA_PIXMAP,
			&type, &format, &n, &left, &data) == Success && type == XA_PIXMAP && format == 32 && n)
		pix = *(Pixmap *)data;
	if (data)
		XFree(data);
	return pix;
}

static void
redraw(Display *dpy, Window root)
{
	Pixmap pix = wallpaper(dpy, root);

	XChangeProperty(dpy, root, XInternAtom(dpy, "_XROOTPMAP_ID", False), XA_PIXMAP, 32, PropModeReplace,
		(unsigned char *)&pix, 1);
	XSync(dpy, False);
}

int
main(int argc, char **argv)
{
	Display *dpy;
	Window root, win, other;
	Pixmap pix;
	XSetWindowAttributes wa = { .override_redirect = True };
	XserverRegion none;
	XEvent ev;
	Atom opacity, desktop;
	unsigned int w, h, border, depth;
	unsigned long value, motion = 1;
	double start, t;
	int x, y, screen, length, status;
	char name[32];

	if (argc < 3) {
		fprintf(stderr, "usage: navi-fade seconds command...\n");
		return 1;
	}
	length = atof(argv[1]) * 1000;
	argv += 2;
	if (length <= 0 || !(dpy = XOpenDisplay(NULL)))
		return run(argv);
	XSetErrorHandler(onerror);
	screen = DefaultScreen(dpy);
	root = RootWindow(dpy, screen);
	snprintf(name, sizeof name, "_NET_WM_CM_S%d", screen);
	pix = wallpaper(dpy, root);
	if (!pix || !XGetSelectionOwner(dpy, XInternAtom(dpy, name, False))
			|| !XGetGeometry(dpy, pix, &other, &x, &y, &w, &h, &border, &depth)
			|| (int)depth != DefaultDepth(dpy, screen))
		return run(argv);

	wa.background_pixmap = pix;
	wa.event_mask = StructureNotifyMask;
	win = XCreateWindow(dpy, root, 0, 0, DisplayWidth(dpy, screen), DisplayHeight(dpy, screen), 0, CopyFromParent,
		InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixmap | CWEventMask, &wa);
	XSetClassHint(dpy, win, &(XClassHint){ "navi-fade", "navi-fade" });
	desktop = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
	XChangeProperty(dpy, win, XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace,
		(unsigned char *)&desktop, 1);
	XChangeProperty(dpy, win, XInternAtom(dpy, "_NAVI_MOTION", False), XA_CARDINAL, 32, PropModeReplace,
		(unsigned char *)&motion, 1);
	none = XFixesCreateRegion(dpy, NULL, 0);
	XFixesSetWindowShapeRegion(dpy, win, ShapeInput, 0, 0, none);
	XFixesDestroyRegion(dpy, none);
	XLowerWindow(dpy, win);
	XMapWindow(dpy, win);
	redraw(dpy, root);
	if (failed)
		return run(argv);
	do
		XNextEvent(dpy, &ev);
	while (ev.type != MapNotify);
	usleep(100000);

	status = run(argv);
	XSync(dpy, False);
	usleep(50000);

	opacity = XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
	start = now();
	while (!status && (t = (now() - start) / length) < 1) {
		value = (1 - 0.992 * t * t * (3 - 2 * t)) * 0xffffffffUL;
		XChangeProperty(dpy, win, opacity, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&value, 1);
		XSync(dpy, False);
		usleep(6000);
	}
	usleep(20000);
	XDestroyWindow(dpy, win);
	redraw(dpy, root);
	XCloseDisplay(dpy);
	return status;
}
