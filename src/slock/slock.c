/* See LICENSE file for license details. */
#define _XOPEN_SOURCE 500
#if HAVE_SHADOW_H
#include <shadow.h>
#endif

#include <ctype.h>
#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/types.h>
#include <time.h>
#include <Imlib2.h>
#include <X11/Xft/Xft.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/Xinerama.h>
#include <X11/keysym.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xresource.h>

#include "util.h"

char *argv0;

enum {
	INIT,
	INPUT,
	FAILED,
	NUMCOLS
};

struct lock {
	int screen;
	Window root, win;
	Pixmap pmap, bg, frame;
	int w, h;
	GC gc;
	XftDraw *draw;
	XftColor colors[NUMCOLS], text, dim;
};

enum { PROMPT, TYPING, WRONG };

static XftFont *clockfont, *datefont, *promptfont;
static int use24h;

struct xrandr {
	int active;
	int evbase;
	int errbase;
};

#define FONTCHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._+"

#include "config.h"

static void
die(const char *errstr, ...)
{
	va_list ap;

	va_start(ap, errstr);
	vfprintf(stderr, errstr, ap);
	va_end(ap);
	exit(1);
}

#ifdef __linux__
#include <fcntl.h>
#include <linux/oom.h>

static void
dontkillme(void)
{
	FILE *f;
	const char oomfile[] = "/proc/self/oom_score_adj";

	if (!(f = fopen(oomfile, "w"))) {
		if (errno == ENOENT)
			return;
		die("slock: fopen %s: %s\n", oomfile, strerror(errno));
	}
	fprintf(f, "%d", OOM_SCORE_ADJ_MIN);
	if (fclose(f)) {
		if (errno == EACCES)
			die("slock: unable to disable OOM killer. "
			    "Make sure to suid or sgid slock.\n");
		else
			die("slock: fclose %s: %s\n", oomfile, strerror(errno));
	}
}
#endif

static void
centertext(Display *dpy, struct lock *lock, XftFont *font, XftColor *col,
           int cx, int y, const char *str)
{
	XGlyphInfo ext;

	if (!font)
		return;
	XftTextExtentsUtf8(dpy, font, (const FcChar8 *)str, strlen(str), &ext);
	XftDrawStringUtf8(lock->draw, col, font, cx - ext.xOff / 2, y,
	                  (const FcChar8 *)str, strlen(str));
}

static int
textwidth(Display *dpy, XftFont *font, const char *str)
{
	XGlyphInfo ext;

	if (!font)
		return 0;
	XftTextExtentsUtf8(dpy, font, (const FcChar8 *)str, strlen(str), &ext);
	return ext.xOff;
}

static void
drawmonitor(Display *dpy, struct lock *lock, int mx, int my, int mw, int mh, int state)
{
	char clock[32], date[64];
	const char *msg;
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);
	int cx = mx + mw / 2, cy = my + mh / 2, lw, gap;
	size_t n;
	XftColor *col;

	strftime(clock, sizeof(clock), use24h ? "%H:%M" : "%I:%M", tm);
	if (!use24h && clock[0] == '0')
		memmove(clock, clock + 1, strlen(clock));
	n = strftime(date, sizeof(date), "%A, %B ", tm);
	snprintf(date + n, sizeof(date) - n, "%d", tm->tm_mday);
	msg = state == WRONG ? failmessage : message;
	col = state == WRONG ? &lock->colors[FAILED] : &lock->text;
	gap = promptfont ? promptfont->height : 20;

	centertext(dpy, lock, clockfont, &lock->text, cx, cy - gap * 2, clock);
	centertext(dpy, lock, datefont, &lock->dim, cx, cy - gap * 2 + (datefont ? datefont->height : 20) + gap / 2, date);
	centertext(dpy, lock, promptfont, col, cx, cy + gap * 3, msg);

	lw = textwidth(dpy, promptfont, message);
	if (textwidth(dpy, promptfont, failmessage) > lw)
		lw = textwidth(dpy, promptfont, failmessage);
	lw += gap * 2;
	XftDrawRect(lock->draw,
	            state == TYPING ? &lock->colors[INPUT] :
	            state == WRONG ? &lock->colors[FAILED] : &lock->colors[INIT],
	            cx - lw / 2, cy + gap * 3 + gap / 2, lw, gap > 30 ? 4 : 3);
}

static void
drawlock(Display *dpy, struct lock *lock, int state)
{
	XineramaScreenInfo *xsi = NULL;
	int i, n = 0;

	XCopyArea(dpy, lock->bg, lock->frame, lock->gc, 0, 0, lock->w, lock->h, 0, 0);
	if (XineramaIsActive(dpy) && (xsi = XineramaQueryScreens(dpy, &n)) && n > 0) {
		for (i = 0; i < n; i++)
			drawmonitor(dpy, lock, xsi[i].x_org, xsi[i].y_org,
			            xsi[i].width, xsi[i].height, state);
	} else {
		drawmonitor(dpy, lock, 0, 0, lock->w, lock->h, state);
	}
	if (xsi)
		XFree(xsi);
	XCopyArea(dpy, lock->frame, lock->win, lock->gc, 0, 0, lock->w, lock->h, 0, 0);
	XFlush(dpy);
}

static void
makebackground(Display *dpy, struct lock *lock)
{
	Imlib_Image shot, small, big;
	XRenderColor base;
	XftColor tint;
	int sw, sh, depth = DefaultDepth(dpy, lock->screen);

	lock->bg = XCreatePixmap(dpy, lock->root, lock->w, lock->h, depth);
	lock->frame = XCreatePixmap(dpy, lock->root, lock->w, lock->h, depth);
	lock->gc = XCreateGC(dpy, lock->root, 0, NULL);

	XftColorAllocName(dpy, DefaultVisual(dpy, lock->screen),
	                  DefaultColormap(dpy, lock->screen), base_color, &tint);
	XSetForeground(dpy, lock->gc, tint.pixel);
	XFillRectangle(dpy, lock->bg, lock->gc, 0, 0, lock->w, lock->h);

	imlib_context_set_display(dpy);
	imlib_context_set_visual(DefaultVisual(dpy, lock->screen));
	imlib_context_set_colormap(DefaultColormap(dpy, lock->screen));
	imlib_context_set_drawable(lock->root);
	if (!(shot = imlib_create_image_from_drawable(0, 0, 0, lock->w, lock->h, 1)))
		return;

	sw = lock->w / blur_scale > 0 ? lock->w / blur_scale : 1;
	sh = lock->h / blur_scale > 0 ? lock->h / blur_scale : 1;
	imlib_context_set_image(shot);
	imlib_context_set_anti_alias(1);
	small = imlib_create_cropped_scaled_image(0, 0, lock->w, lock->h, sw, sh);
	imlib_free_image();
	if (!small)
		return;
	imlib_context_set_image(small);
	imlib_image_blur(blur_radius);
	big = imlib_create_cropped_scaled_image(0, 0, sw, sh, lock->w, lock->h);
	imlib_free_image();
	if (!big)
		return;
	imlib_context_set_image(big);
	imlib_image_blur(blur_radius);

	base = tint.color;
	imlib_context_set_blend(1);
	imlib_context_set_color(base.red >> 8, base.green >> 8, base.blue >> 8, darken);
	imlib_image_fill_rectangle(0, 0, lock->w, lock->h);

	imlib_context_set_drawable(lock->bg);
	imlib_render_image_on_drawable(0, 0);
	imlib_free_image();
}

static const char *
gethash(void)
{
	const char *hash;
	struct passwd *pw;

	/* Check if the current user has a password entry */
	errno = 0;
	if (!(pw = getpwuid(getuid()))) {
		if (errno)
			die("slock: getpwuid: %s\n", strerror(errno));
		else
			die("slock: cannot retrieve password entry\n");
	}
	hash = pw->pw_passwd;

#if HAVE_SHADOW_H
	if (!strcmp(hash, "x")) {
		struct spwd *sp;
		if (!(sp = getspnam(pw->pw_name)))
			die("slock: getspnam: cannot retrieve shadow entry. "
			    "Make sure to suid or sgid slock.\n");
		hash = sp->sp_pwdp;
	}
#else
	if (!strcmp(hash, "*")) {
#ifdef __OpenBSD__
		if (!(pw = getpwuid_shadow(getuid())))
			die("slock: getpwnam_shadow: cannot retrieve shadow entry. "
			    "Make sure to suid or sgid slock.\n");
		hash = pw->pw_passwd;
#else
		die("slock: getpwuid: cannot retrieve shadow entry. "
		    "Make sure to suid or sgid slock.\n");
#endif /* __OpenBSD__ */
	}
#endif /* HAVE_SHADOW_H */

	return hash;
}

static void
redrawall(Display *dpy, struct lock **locks, int nscreens, int state)
{
	int screen;

	for (screen = 0; screen < nscreens; screen++)
		drawlock(dpy, locks[screen], state);
}

static void
readpw(Display *dpy, struct xrandr *rr, struct lock **locks, int nscreens,
       const char *hash)
{
	XRRScreenChangeNotifyEvent *rre;
	char buf[32], passwd[256], *inputhash;
	int num, screen, running, failure, oldstate, state, lastmin, fd;
	unsigned int len;
	KeySym ksym;
	XEvent ev;
	fd_set fds;
	struct timeval tv;
	time_t now;

	len = 0;
	running = 1;
	failure = 0;
	oldstate = PROMPT;
	fd = ConnectionNumber(dpy);
	now = time(NULL);
	lastmin = localtime(&now)->tm_min;

	while (running) {
		if (!XPending(dpy)) {
			FD_ZERO(&fds);
			FD_SET(fd, &fds);
			tv.tv_sec = 1;
			tv.tv_usec = 0;
			select(fd + 1, &fds, NULL, NULL, &tv);
			now = time(NULL);
			if (localtime(&now)->tm_min != lastmin) {
				lastmin = localtime(&now)->tm_min;
				redrawall(dpy, locks, nscreens, oldstate);
			}
			if (!XPending(dpy))
				continue;
		}
		XNextEvent(dpy, &ev);
		if (ev.type == KeyPress) {
			explicit_bzero(&buf, sizeof(buf));
			num = XLookupString(&ev.xkey, buf, sizeof(buf), &ksym, 0);
			if (IsKeypadKey(ksym)) {
				if (ksym == XK_KP_Enter)
					ksym = XK_Return;
				else if (ksym >= XK_KP_0 && ksym <= XK_KP_9)
					ksym = (ksym - XK_KP_0) + XK_0;
			}
			if (IsFunctionKey(ksym) ||
			    IsKeypadKey(ksym) ||
			    IsMiscFunctionKey(ksym) ||
			    IsPFKey(ksym) ||
			    IsPrivateKeypadKey(ksym))
				continue;
			switch (ksym) {
			case XK_Return:
				passwd[len] = '\0';
				errno = 0;
				if (!(inputhash = crypt(passwd, hash)))
					fprintf(stderr, "slock: crypt: %s\n", strerror(errno));
				else
					running = !!strcmp(inputhash, hash);
				if (running) {
					XBell(dpy, 100);
					failure = 1;
				}
				explicit_bzero(&passwd, sizeof(passwd));
				len = 0;
				break;
			case XK_Escape:
				explicit_bzero(&passwd, sizeof(passwd));
				len = 0;
				break;
			case XK_BackSpace:
				if (len)
					passwd[--len] = '\0';
				break;
			default:
				if (num && !iscntrl((unsigned char)buf[0]) &&
				    (len + num < sizeof(passwd))) {
					memcpy(passwd + len, buf, num);
					len += num;
					failure = 0;
				} else if (buf[0] == '\025') { /* ctrl-u clears input */
					explicit_bzero(&passwd, sizeof(passwd));
					len = 0;
				}
				break;
			}
			state = len ? TYPING : failure ? WRONG : PROMPT;
			if (running && oldstate != state) {
				redrawall(dpy, locks, nscreens, state);
				oldstate = state;
			}
		} else if (rr->active && ev.type == rr->evbase + RRScreenChangeNotify) {
			rre = (XRRScreenChangeNotifyEvent*)&ev;
			for (screen = 0; screen < nscreens; screen++) {
				if (locks[screen]->win == rre->window) {
					if (rre->rotation == RR_Rotate_90 ||
					    rre->rotation == RR_Rotate_270)
						XResizeWindow(dpy, locks[screen]->win,
						              rre->height, rre->width);
					else
						XResizeWindow(dpy, locks[screen]->win,
						              rre->width, rre->height);
					drawlock(dpy, locks[screen], oldstate);
					break;
				}
			}
		} else if (ev.type == Expose) {
			for (screen = 0; screen < nscreens; screen++)
				if (locks[screen]->win == ev.xexpose.window && ev.xexpose.count == 0)
					drawlock(dpy, locks[screen], oldstate);
		} else {
			for (screen = 0; screen < nscreens; screen++)
				XRaiseWindow(dpy, locks[screen]->win);
		}
	}
}

static struct lock *
lockscreen(Display *dpy, struct xrandr *rr, int screen)
{
	char curs[] = {0, 0, 0, 0, 0, 0, 0, 0};
	int i, ptgrab, kbgrab;
	struct lock *lock;
	XColor color = {0};
	XSetWindowAttributes wa;
	Cursor invisible;
	Visual *vis;
	Colormap cmap;

	if (dpy == NULL || screen < 0 || !(lock = malloc(sizeof(struct lock))))
		return NULL;

	lock->screen = screen;
	lock->root = RootWindow(dpy, lock->screen);
	lock->w = DisplayWidth(dpy, lock->screen);
	lock->h = DisplayHeight(dpy, lock->screen);
	vis = DefaultVisual(dpy, lock->screen);
	cmap = DefaultColormap(dpy, lock->screen);

	for (i = 0; i < NUMCOLS; i++)
		XftColorAllocName(dpy, vis, cmap, colorname[i], &lock->colors[i]);
	XftColorAllocName(dpy, vis, cmap, text_color, &lock->text);
	XftColorAllocName(dpy, vis, cmap, dim_color, &lock->dim);

	makebackground(dpy, lock);

	/* init */
	wa.override_redirect = 1;
	wa.background_pixmap = lock->bg;
	lock->win = XCreateWindow(dpy, lock->root, 0, 0, lock->w, lock->h,
	                          0, DefaultDepth(dpy, lock->screen),
	                          CopyFromParent, vis,
	                          CWOverrideRedirect | CWBackPixmap, &wa);
	lock->draw = XftDrawCreate(dpy, lock->frame, vis, cmap);
	lock->pmap = XCreateBitmapFromData(dpy, lock->win, curs, 8, 8);
	invisible = XCreatePixmapCursor(dpy, lock->pmap, lock->pmap,
	                                &color, &color, 0, 0);
	XDefineCursor(dpy, lock->win, invisible);

	/* Try to grab mouse pointer *and* keyboard for 600ms, else fail the lock */
	for (i = 0, ptgrab = kbgrab = -1; i < 6; i++) {
		if (ptgrab != GrabSuccess) {
			ptgrab = XGrabPointer(dpy, lock->root, False,
			                      ButtonPressMask | ButtonReleaseMask |
			                      PointerMotionMask, GrabModeAsync,
			                      GrabModeAsync, None, invisible, CurrentTime);
		}
		if (kbgrab != GrabSuccess) {
			kbgrab = XGrabKeyboard(dpy, lock->root, True,
			                       GrabModeAsync, GrabModeAsync, CurrentTime);
		}

		/* input is grabbed: we can lock the screen */
		if (ptgrab == GrabSuccess && kbgrab == GrabSuccess) {
			XMapRaised(dpy, lock->win);
			XSelectInput(dpy, lock->win, ExposureMask);
			if (rr->active)
				XRRSelectInput(dpy, lock->win, RRScreenChangeNotifyMask);

			XSelectInput(dpy, lock->root, SubstructureNotifyMask);
			return lock;
		}

		/* retry on AlreadyGrabbed but fail on other errors */
		if ((ptgrab != AlreadyGrabbed && ptgrab != GrabSuccess) ||
		    (kbgrab != AlreadyGrabbed && kbgrab != GrabSuccess))
			break;

		usleep(100000);
	}

	/* we couldn't grab all input: fail out */
	if (ptgrab != GrabSuccess)
		fprintf(stderr, "slock: unable to grab mouse pointer for screen %d\n",
		        screen);
	if (kbgrab != GrabSuccess)
		fprintf(stderr, "slock: unable to grab keyboard for screen %d\n",
		        screen);
	return NULL;
}

static void
usage(void)
{
	die("usage: slock [-v] [-m message]\n");
}

static const char *
themecolor(XrmDatabase db, const char *name, const char *fallback)
{
	char *type;
	XrmValue v;
	int i;

	if (!db || !XrmGetResource(db, name, name, &type, &v) || !v.addr
	    || v.addr[0] != '#' || strlen(v.addr) != 7)
		return fallback;
	for (i = 1; i < 7; i++)
		if (!isxdigit((unsigned char)v.addr[i]))
			return fallback;
	return v.addr;
}

static const char *
themefont(XrmDatabase db, const char *fallback)
{
	char *type, *name;
	const char *rest = fallback + strcspn(fallback, ":");
	size_t len;
	XrmValue v;

	if (!XrmGetResource(db, "slock.font", "slock.font", &type, &v) || !v.addr
	    || !strcmp(v.addr, "default") || strlen(v.addr) > 120
	    || v.addr[strspn(v.addr, FONTCHARS)])
		return fallback;
	len = strlen(v.addr) + strlen(rest) + 1;
	if (!(name = malloc(len)))
		return fallback;
	snprintf(name, len, "%s%s", v.addr, rest);
	return name;
}

static void
loadtheme(Display *dpy)
{
	char *resm;
	XrmDatabase db;

	XrmInitialize();
	if (!(resm = XResourceManagerString(dpy)) || !(db = XrmGetStringDatabase(resm)))
		return;
	colorname[INPUT] = themecolor(db, "slock.input", colorname[INPUT]);
	colorname[FAILED] = themecolor(db, "slock.failed", colorname[FAILED]);
	text_color = themecolor(db, "slock.text", text_color);
	dim_color = themecolor(db, "slock.dim", dim_color);
	colorname[INIT] = dim_color;
	base_color = themecolor(db, "slock.base", base_color);
	clock_font = themefont(db, clock_font);
	date_font = themefont(db, date_font);
	prompt_font = themefont(db, prompt_font);
}

static void
loadclock(void)
{
	char path[512];
	const char *home = getenv("HOME");
	FILE *f;
	int v = 12;

	if (!home)
		return;
	snprintf(path, sizeof(path), "%s/.config/navi/clock", home);
	if ((f = fopen(path, "r"))) {
		if (fscanf(f, "%d", &v) != 1)
			v = 12;
		fclose(f);
	}
	use24h = v == 24;
}

int
main(int argc, char **argv) {
	struct xrandr rr;
	struct lock **locks;
	struct passwd *pwd;
	struct group *grp;
	uid_t duid;
	gid_t dgid;
	const char *hash;
	Display *dpy;
	int i, s, nlocks, nscreens;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-v")) {
			puts("slock-"VERSION);
			return 0;
		} else if (!strcmp(argv[i], "-m") && i + 1 < argc) {
			message = argv[++i];
		} else {
			usage();
		}
	}

	/* validate drop-user and -group */
	errno = 0;
	if (!(pwd = getpwnam(user)))
		die("slock: getpwnam %s: %s\n", user,
		    errno ? strerror(errno) : "user entry not found");
	duid = pwd->pw_uid;
	errno = 0;
	if (!(grp = getgrnam(group)))
		die("slock: getgrnam %s: %s\n", group,
		    errno ? strerror(errno) : "group entry not found");
	dgid = grp->gr_gid;

#ifdef __linux__
	dontkillme();
#endif

	hash = gethash();
	errno = 0;
	if (!crypt("", hash))
		die("slock: crypt: %s\n", strerror(errno));

	if (!(dpy = XOpenDisplay(NULL)))
		die("slock: cannot open display\n");
	loadtheme(dpy);
	loadclock();
	clockfont = XftFontOpenName(dpy, DefaultScreen(dpy), clock_font);
	datefont = XftFontOpenName(dpy, DefaultScreen(dpy), date_font);
	promptfont = XftFontOpenName(dpy, DefaultScreen(dpy), prompt_font);

	/* drop privileges */
	if (setgroups(0, NULL) < 0)
		die("slock: setgroups: %s\n", strerror(errno));
	if (setgid(dgid) < 0)
		die("slock: setgid: %s\n", strerror(errno));
	if (setuid(duid) < 0)
		die("slock: setuid: %s\n", strerror(errno));

	/* check for Xrandr support */
	rr.active = XRRQueryExtension(dpy, &rr.evbase, &rr.errbase);

	/* get number of screens in display "dpy" and blank them */
	nscreens = ScreenCount(dpy);
	if (!(locks = calloc(nscreens, sizeof(struct lock *))))
		die("slock: out of memory\n");
	for (nlocks = 0, s = 0; s < nscreens; s++) {
		if ((locks[s] = lockscreen(dpy, &rr, s)) != NULL) {
			drawlock(dpy, locks[s], PROMPT);
			nlocks++;
		} else {
			break;
		}
	}
	XSync(dpy, 0);

	/* did we manage to lock everything? */
	if (nlocks != nscreens)
		return 1;

	/* everything is now blank. Wait for the correct password */
	readpw(dpy, &rr, locks, nscreens, hash);

	return 0;
}
