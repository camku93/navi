/* See LICENSE file for copyright and license details.
 *
 * dynamic window manager is designed like any other X client as well. It is
 * driven through handling X events. In contrast to other X clients, a window
 * manager selects for SubstructureRedirectMask on the root window, to receive
 * events about window (dis-)appearance. Only one X connection at a time is
 * allowed to select for this event mask.
 *
 * The event handlers of dwm are organized in an array which is accessed
 * whenever a new event has been fetched. This allows event dispatching
 * in O(1) time.
 *
 * Each child of the root window is called a client, except windows which have
 * set the override_redirect flag. Clients are organized in a linked client
 * list on each monitor, the focus history is remembered through a stack list
 * on each monitor. Each client contains a bit array to indicate the tags of a
 * client.
 *
 * Keys and tagging rules are organized as arrays and defined in config.h.
 *
 * To understand everything else, start reading main().
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <locale.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xresource.h>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <X11/extensions/XInput2.h>
#ifdef XINERAMA
#include <X11/extensions/Xinerama.h>
#endif /* XINERAMA */
#include <X11/Xft/Xft.h>
#include <X11/extensions/Xrender.h>
#include <Imlib2.h>

#include "drw.h"
#include "util.h"

/* macros */
#define BUTTONMASK              (ButtonPressMask|ButtonReleaseMask)
#define CLEANMASK(mask)         (mask & ~(numlockmask|LockMask) & (ShiftMask|ControlMask|Mod1Mask|Mod2Mask|Mod3Mask|Mod4Mask|Mod5Mask))
#define INTERSECT(x,y,w,h,m)    (MAX(0, MIN((x)+(w),(m)->wx+(m)->ww) - MAX((x),(m)->wx)) \
                               * MAX(0, MIN((y)+(h),(m)->wy+(m)->wh) - MAX((y),(m)->wy)))
#define ISVISIBLE(C)            ((C->tags & C->mon->tagset[C->mon->seltags]))
#define MOUSEMASK               (BUTTONMASK|PointerMotionMask)
#define WIDTH(X)                ((X)->w + 2 * (X)->bw)
#define HEIGHT(X)               ((X)->h + 2 * (X)->bw)
#define TAGMASK                 ((1 << LENGTH(tags)) - 1)
#define TEXTW(X)                (drw_fontset_getwidth(drw, (X)) + lrpad)
#define TAGNAME(I)              (usetagicons ? tagicons[I] : tags[I])
#define BARPAD                  (floatbar ? gappx : 0)
#define OPAQUE                  0xffU

/* enums */
enum { CurNormal, CurResize, CurMove, CurLast }; /* cursor */
enum { SchemeNorm, SchemeSel, SchemeLt }; /* color schemes */
enum { NetSupported, NetWMName, NetWMState, NetWMCheck,
       NetWMFullscreen, NetActiveWindow, NetWMWindowType,
       NetWMWindowTypeDialog, NetClientList, NetLast }; /* EWMH atoms */
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMChangeState, WMLast }; /* default atoms */
enum { ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle,
       ClkClientWin, ClkRootWin, ClkLast }; /* clicks */

typedef union {
	int i;
	unsigned int ui;
	float f;
	const void *v;
} Arg;

typedef struct {
	unsigned int click;
	unsigned int mask;
	unsigned int button;
	void (*func)(const Arg *arg);
	const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct Client Client;
struct Client {
	char name[256];
	float mina, maxa;
	int x, y, w, h;
	int oldx, oldy, oldw, oldh;
	int basew, baseh, incw, inch, maxw, maxh, minw, minh, hintsvalid;
	int bw, oldbw;
	unsigned int tags;
	int isfixed, isfloating, isurgent, neverfocus, oldstate, isfullscreen, iconic;
	int isscratch;
	pid_t pid;
	Client *next;
	Client *snext;
	Monitor *mon;
	Window win;
};

typedef struct {
	unsigned int mod;
	KeySym keysym;
	void (*func)(const Arg *);
	const Arg arg;
} Key;

enum { IconNone, IconTile, IconCenter, IconDwindle, IconSpiral, IconFloat, IconMonocle };

typedef struct {
	const char *symbol;
	void (*arrange)(Monitor *);
	int icon;
} Layout;

struct Monitor {
	char ltsymbol[16];
	float mfact;
	int nmaster;
	int num;
	int by;               /* bar geometry */
	int mx, my, mw, mh;   /* screen size */
	int wx, wy, ww, wh;   /* window area  */
	unsigned int seltags;
	unsigned int sellt;
	unsigned int tagset[2];
	int showbar;
	int topbar;
	Client *clients;
	Client *sel;
	Client *stack;
	Monitor *next;
	Window barwin;
	Window tagwin;
	Pixmap *tagmap;
	int previewtag;
	const Layout *lt[2];
};

typedef struct {
	const char *class;
	const char *instance;
	const char *title;
	unsigned int tags;
	int isfloating;
	int monitor;
} Rule;

typedef struct {
	const char *match;
	unsigned int tag;
} IconRule;

/* function declarations */
static void applyrules(Client *c);
static int applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact);
static void arrange(Monitor *m);
static void arrangemon(Monitor *m);
static void attach(Client *c);
static void attachstack(Client *c);
static void buttonpress(XEvent *e);
static void centeredmaster(Monitor *m);
static void checkotherwm(void);
static void cleanup(void);
static void cleanupmon(Monitor *mon);
static void clientmessage(XEvent *e);
static void configure(Client *c);
static void configurenotify(XEvent *e);
static void configurerequest(XEvent *e);
static Monitor *createmon(void);
static void destroynotify(XEvent *e);
static void detach(Client *c);
static void detachstack(Client *c);
static Monitor *dirtomon(int dir);
static void drawbar(Monitor *m);
static void drawbars(void);
static int statustextw(const char *stext);
static int statuscolor(Clr *dest, const char *s);
static int statusdrawtext(int x, int bh, char *stext);
static void enternotify(XEvent *e);
static void hidetagpreview(Monitor *m);
static void leavenotify(XEvent *e);
static void expose(XEvent *e);
static void focus(Client *c);
static void focusin(XEvent *e);
static void focusmon(const Arg *arg);
static void cyclelayout(const Arg *arg);
static void focusstack(const Arg *arg);
static Atom getatomprop(Client *c, Atom prop);
static int getrootptr(int *x, int *y);
static long getstate(Window w);
static pid_t getstatusbarpid(void);
static int gettextprop(Window w, Atom atom, char *text, unsigned int size);
static void grabbuttons(Client *c, int focused);
static void grabkeys(void);
static void incnmaster(const Arg *arg);
static void keypress(XEvent *e);
static void keyrelease(XEvent *e);
static void genericevent(XEvent *e);
static void menukey(XIRawEvent *re);
static int procs(const char *name, int sig, const char *env);
static void killclient(const Arg *arg);
static void manage(Window w, XWindowAttributes *wa);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void monocle(Monitor *m);
static void dwindle(Monitor *m);
static void spiral(Monitor *m);
static int ltwidth(Monitor *m);
static void drawlticon(Monitor *m, int x, int icon);
static void motionnotify(XEvent *e);
static void showtagpreview(Monitor *m, int i);
static void takepreview(void);
static int tagatx(Monitor *m, int x);
static void movemouse(const Arg *arg);
static void movestack(const Arg *arg);
static Client *nexttiled(Client *c);
static void pop(Client *c);
static void propertynotify(XEvent *e);
static Monitor *recttomon(int x, int y, int w, int h);
static void resize(Client *c, int x, int y, int w, int h, int interact);
static void resizeclient(Client *c, int x, int y, int w, int h);
static void resizemouse(const Arg *arg);
static void restack(Monitor *m);
static void run(void);
static void scan(void);
static int sendevent(Client *c, Atom proto);
static void sendmon(Client *c, Monitor *m);
static void setclientstate(Client *c, long state);
static void setfocus(Client *c);
static void setfullscreen(Client *c, int fullscreen);
static void togglefullscr(const Arg *arg);
static void resetlayout(const Arg *arg);
static void peektag(const Arg *arg);
static void setlayout(const Arg *arg);
static void shiftview(const Arg *arg);
static void setmfact(const Arg *arg);
static void setup(void);
static void seturgent(Client *c, int urg);
static void showhide(Client *c);
static void sigstatusbar(const Arg *arg);
static void spawn(const Arg *arg);
static void tag(const Arg *arg);
static void tagmon(const Arg *arg);
static void tile(Monitor *m);
static void togglescratch(const Arg *arg);
static void togglebar(const Arg *arg);
static void togglefloating(const Arg *arg);
static void toggletag(const Arg *arg);
static void toggleview(const Arg *arg);
static void unfocus(Client *c, int setfocus);
static void unmanage(Client *c, int destroyed);
static void unmapnotify(XEvent *e);
static void updatebarpos(Monitor *m);
static void loadbarpos(void);
static void loadtagicons(void);
static void launchplace(Client *c);
static int isgame(Window w);
static void warp(int x, int y);
static Monitor *motionmon;
static pid_t winpid(Window w);
static int iconskipped(const char *title);
static int matchname(const char *s, const char *pat);
static void savebarpos(void);
static int tagshown(Monitor *m, unsigned int occ, unsigned int i);
static void toggletagicons(const Arg *arg);
static void togglebarpos(const Arg *arg);
static void togglebarfloat(const Arg *arg);
static void resizebarwin(Monitor *m);
static void xinitvisual(void);
static void updatebars(void);
static void updateclientlist(void);
static int updategeom(void);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void loadxrdb(void);
static void reloadcolors(void);
static void updatestatus(void);
static void updatetitle(Client *c);
static int checkfullscreenatom(Client *c);
static void updatewindowtype(Client *c);
static void updatewmhints(Client *c);
static void view(const Arg *arg);
static Client *wintoclient(Window w);
static Monitor *wintomon(Window w);
static int xerror(Display *dpy, XErrorEvent *ee);
static int xerrordummy(Display *dpy, XErrorEvent *ee);
static int xerrorstart(Display *dpy, XErrorEvent *ee);
static void zoom(const Arg *arg);

/* variables */
static const char broken[] = "broken";
static char stext[1024];
static int statusw;
static Visual *visual;
static int depth;
static Colormap cmap;
static int statussig;
static pid_t statuspid = -1;
static int screen;
static int sw, sh;           /* X display screen geometry width, height */
static int bh;               /* bar height */
static int lrpad;            /* sum of left and right padding for text */
static int (*xerrorxlib)(Display *, XErrorEvent *);
static unsigned int numlockmask = 0;
static void (*handler[LASTEvent]) (XEvent *) = {
	[ButtonPress] = buttonpress,
	[ClientMessage] = clientmessage,
	[ConfigureRequest] = configurerequest,
	[ConfigureNotify] = configurenotify,
	[DestroyNotify] = destroynotify,
	[EnterNotify] = enternotify,
	[LeaveNotify] = leavenotify,
	[Expose] = expose,
	[FocusIn] = focusin,
	[GenericEvent] = genericevent,
	[KeyPress] = keypress,
	[KeyRelease] = keyrelease,
	[MappingNotify] = mappingnotify,
	[MapRequest] = maprequest,
	[MotionNotify] = motionnotify,
	[PropertyNotify] = propertynotify,
	[UnmapNotify] = unmapnotify
};
static Atom wmatom[WMLast], netatom[NetLast];
static int running = 1;
static int xi2opcode = -1;
static Cur *cursor[CurLast];
static Clr **scheme;
static Display *dpy;
static Drw *drw;
static Monitor *mons, *selmon;
static Window root, wmcheckwin;
static int previewhidden = 0;
static unsigned int peekkey = 0;
static int usetagicons = 0;
static Atom wmpidatom;
static unsigned int launchid = 1;
static struct { unsigned int id; int mon; unsigned int tags; time_t time; int used; } launches[32];

/* configuration, allows nested code to access above variables */
typedef struct {
	const char *name;
	char *dst;
} XrdbColor;

#include "config.h"

static const Key *lastspawn;
static unsigned int lastlaunch;

/* compile-time check if all tags fit into an unsigned int bit array. */
struct NumTags { char limitexceeded[LENGTH(tags) > 31 ? -1 : 1]; char iconcount[LENGTH(tagicons) == LENGTH(tags) ? 1 : -1]; };

/* function implementations */
void
applyrules(Client *c)
{
	const char *class, *instance;
	unsigned int i;
	const Rule *r;
	Monitor *m;
	XClassHint ch = { NULL, NULL };

	/* rule matching */
	c->isfloating = 0;
	c->tags = 0;
	launchplace(c);
	XGetClassHint(dpy, c->win, &ch);
	class    = ch.res_class ? ch.res_class : broken;
	instance = ch.res_name  ? ch.res_name  : broken;

	for (i = 0; i < LENGTH(rules); i++) {
		r = &rules[i];
		if ((!r->title || strstr(c->name, r->title))
		&& (!r->class || strstr(class, r->class))
		&& (!r->instance || strstr(instance, r->instance)))
		{
			c->isfloating = r->isfloating;
			c->tags |= r->tags;
			for (m = mons; m && m->num != r->monitor; m = m->next);
			if (m)
				c->mon = m;
		}
	}
	if (usetagicons && !iconskipped(c->name))
		for (i = 0; i < LENGTH(iconrules); i++) {
			if (!matchname(class, iconrules[i].match) && !matchname(instance, iconrules[i].match))
				continue;
			c->tags = 1 << (iconrules[i].tag - 1);
			if (c->mon == selmon && !(c->tags & selmon->tagset[selmon->seltags])) {
				Arg a = { .ui = c->tags };
				view(&a);
			}
			break;
		}
	if (strcmp(instance, "masterterm") == 0) {
		c->isscratch = 1;
		c->isfloating = 1;
	}
	if (ch.res_class)
		XFree(ch.res_class);
	if (ch.res_name)
		XFree(ch.res_name);
	c->tags = c->tags & TAGMASK ? c->tags & TAGMASK : c->mon->tagset[c->mon->seltags];
}

int
applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact)
{
	int baseismin;
	Monitor *m = c->mon;

	/* set minimum possible */
	*w = MAX(1, *w);
	*h = MAX(1, *h);
	if (interact) {
		if (*x > sw)
			*x = sw - WIDTH(c);
		if (*y > sh)
			*y = sh - HEIGHT(c);
		if (*x + *w + 2 * c->bw < 0)
			*x = 0;
		if (*y + *h + 2 * c->bw < 0)
			*y = 0;
	} else {
		if (*x >= m->wx + m->ww)
			*x = m->wx + m->ww - WIDTH(c);
		if (*y >= m->wy + m->wh)
			*y = m->wy + m->wh - HEIGHT(c);
		if (*x + *w + 2 * c->bw <= m->wx)
			*x = m->wx;
		if (*y + *h + 2 * c->bw <= m->wy)
			*y = m->wy;
	}
	if (*h < bh)
		*h = bh;
	if (*w < bh)
		*w = bh;
	if (resizehints || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
		if (!c->hintsvalid)
			updatesizehints(c);
		/* see last two sentences in ICCCM 4.1.2.3 */
		baseismin = c->basew == c->minw && c->baseh == c->minh;
		if (!baseismin) { /* temporarily remove base dimensions */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for aspect limits */
		if (c->mina > 0 && c->maxa > 0) {
			if (c->maxa < (float)*w / *h)
				*w = *h * c->maxa + 0.5;
			else if (c->mina < (float)*h / *w)
				*h = *w * c->mina + 0.5;
		}
		if (baseismin) { /* increment calculation requires this */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for increment value */
		if (c->incw)
			*w -= *w % c->incw;
		if (c->inch)
			*h -= *h % c->inch;
		/* restore base dimensions */
		*w = MAX(*w + c->basew, c->minw);
		*h = MAX(*h + c->baseh, c->minh);
		if (c->maxw)
			*w = MIN(*w, c->maxw);
		if (c->maxh)
			*h = MIN(*h, c->maxh);
	}
	return *x != c->x || *y != c->y || *w != c->w || *h != c->h;
}

void
arrange(Monitor *m)
{
	if (m)
		showhide(m->stack);
	else for (m = mons; m; m = m->next)
		showhide(m->stack);
	if (m) {
		arrangemon(m);
		restack(m);
	} else for (m = mons; m; m = m->next)
		arrangemon(m);
}

void
arrangemon(Monitor *m)
{
	strncpy(m->ltsymbol, m->lt[m->sellt]->symbol, sizeof m->ltsymbol);
	if (m->lt[m->sellt]->arrange)
		m->lt[m->sellt]->arrange(m);
}

void
attach(Client *c)
{
	c->next = c->mon->clients;
	c->mon->clients = c;
}

void
attachstack(Client *c)
{
	c->snext = c->mon->stack;
	c->mon->stack = c;
}

void
buttonpress(XEvent *e)
{
	unsigned int i, x, click;
	Arg arg = {0};
	Client *c;
	Monitor *m;
	XButtonPressedEvent *ev = &e->xbutton;
	char *text, *s, ch;

	click = ClkRootWin;
	/* focus monitor if necessary */
	if ((m = wintomon(ev->window)) && m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	if (ev->window == selmon->barwin) {
		unsigned int occ = 0;
		hidetagpreview(selmon);
		for (c = selmon->clients; c; c = c->next)
			occ |= c->tags;
		i = x = 0;
		do {
			if (!tagshown(selmon, occ, i))
				continue;
			x += TEXTW(TAGNAME(i));
		} while (ev->x >= x && ++i < LENGTH(tags));
		if (i < LENGTH(tags)) {
			click = ClkTagBar;
			arg.ui = 1 << i;
		} else if (ev->x < x + ltwidth(selmon))
                        click = ClkLtSymbol;
                else if (ev->x > selmon->ww - 2 * BARPAD - statusw) {
                        x = selmon->ww - 2 * BARPAD - statusw;
                        click = ClkStatusText;
                        statussig = 0;
                        for (text = s = stext; *s && x <= ev->x; s++) {
                                if ((unsigned char)(*s) < ' ') {
                                        ch = *s;
                                        *s = '\0';
                                        x += statustextw(text);
                                        *s = ch;
                                        text = s + 1;
                                        if (x >= ev->x)
                                                break;
                                        if (statussig == ch)
                                                statussig = 0;
                                        else
                                                statussig = ch;
                                }
                        }
                } else
                        click = ClkWinTitle;


	} else if ((c = wintoclient(ev->window))) {
		focus(c);
		restack(selmon);
		XAllowEvents(dpy, ReplayPointer, CurrentTime);
		click = ClkClientWin;
	}
	for (i = 0; i < LENGTH(buttons); i++)
		if (click == buttons[i].click && buttons[i].func && buttons[i].button == ev->button
		&& CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
			buttons[i].func(click == ClkTagBar && buttons[i].arg.i == 0 ? &arg : &buttons[i].arg);
}

void
centeredmaster(Monitor *m)
{
	unsigned int i, n, h, mw, mx, my, oty, ety, tw;
	int ax = m->wx + gappx, ay = m->wy + gappx, aw = m->ww - gappx, ah = m->wh - gappx;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	mw = aw;
	mx = my = oty = ety = 0;
	tw = mw;
	if (n > m->nmaster) {
		mw = m->nmaster ? aw * m->mfact : 0;
		tw = aw - mw;
		if (n - m->nmaster > 1) {
			mx = (aw - mw) / 2;
			tw = (aw - mw) / 2;
		}
	}
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++)
		if (i < m->nmaster) {
			h = (ah - my) / (MIN(n, m->nmaster) - i);
			resize(c, ax + mx, ay + my, mw - gappx - 2 * c->bw, h - gappx - 2 * c->bw, 0);
			my += HEIGHT(c) + gappx;
		} else if ((i - m->nmaster) % 2) {
			h = (ah - ety) / ((1 + n - i) / 2);
			resize(c, ax, ay + ety, tw - gappx - 2 * c->bw, h - gappx - 2 * c->bw, 0);
			ety += HEIGHT(c) + gappx;
		} else {
			h = (ah - oty) / ((1 + n - i) / 2);
			resize(c, ax + mx + mw, ay + oty, tw - gappx - 2 * c->bw, h - gappx - 2 * c->bw, 0);
			oty += HEIGHT(c) + gappx;
		}
}

void
checkotherwm(void)
{
	xerrorxlib = XSetErrorHandler(xerrorstart);
	/* this causes an error if some other window manager is running */
	XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	XSync(dpy, False);
}

void
cleanup(void)
{
	Arg a = {.ui = ~0};
	Layout foo = { "", NULL };
	Monitor *m;
	size_t i;

	view(&a);
	selmon->lt[selmon->sellt] = &foo;
	for (m = mons; m; m = m->next)
		while (m->stack)
			unmanage(m->stack, 0);
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	while (mons)
		cleanupmon(mons);
	for (i = 0; i < CurLast; i++)
		drw_cur_free(drw, cursor[i]);
	for (i = 0; i < LENGTH(colors) + 1; i++)
		drw_scm_free(drw, scheme[i], 3);
	free(scheme);
	XDestroyWindow(dpy, wmcheckwin);
	drw_free(drw);
	XSync(dpy, False);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
}

void
cleanupmon(Monitor *mon)
{
	Monitor *m;
	unsigned int i;

	if (mon == mons)
		mons = mons->next;
	else {
		for (m = mons; m && m->next != mon; m = m->next);
		m->next = mon->next;
	}
	XUnmapWindow(dpy, mon->barwin);
	XDestroyWindow(dpy, mon->barwin);
	for (i = 0; i < LENGTH(tags); i++)
		if (mon->tagmap[i])
			XFreePixmap(dpy, mon->tagmap[i]);
	XDestroyWindow(dpy, mon->tagwin);
	free(mon->tagmap);
	free(mon);
}

void
clientmessage(XEvent *e)
{
	XClientMessageEvent *cme = &e->xclient;
	Client *c = wintoclient(cme->window);

	if (!c)
		return;
	if (cme->message_type == netatom[NetWMState]) {
		if (cme->data.l[1] == netatom[NetWMFullscreen]
		|| cme->data.l[2] == netatom[NetWMFullscreen])
			setfullscreen(c, (cme->data.l[0] == 1 /* _NET_WM_STATE_ADD    */
				|| (cme->data.l[0] == 2 /* _NET_WM_STATE_TOGGLE */ && !c->isfullscreen)));
	} else if (cme->message_type == netatom[NetActiveWindow]) {
		if (c != selmon->sel && !c->isurgent)
			seturgent(c, 1);
	} else if (cme->message_type == wmatom[WMChangeState] && cme->data.l[0] == IconicState) {
		c->iconic = 1;
		setclientstate(c, IconicState);
		grabbuttons(c, 0);
	}
}

void
configure(Client *c)
{
	XConfigureEvent ce;

	ce.type = ConfigureNotify;
	ce.display = dpy;
	ce.event = c->win;
	ce.window = c->win;
	ce.x = c->x;
	ce.y = c->y;
	ce.width = c->w;
	ce.height = c->h;
	ce.border_width = c->bw;
	ce.above = None;
	ce.override_redirect = False;
	XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}

void
configurenotify(XEvent *e)
{
	Monitor *m;
	Client *c;
	XConfigureEvent *ev = &e->xconfigure;
	int dirty;

	/* TODO: updategeom handling sucks, needs to be simplified */
	if (ev->window == root) {
		dirty = (sw != ev->width || sh != ev->height);
		sw = ev->width;
		sh = ev->height;
		if (updategeom() || dirty) {
			drw_resize(drw, sw, bh);
			updatebars();
			for (m = mons; m; m = m->next) {
				for (c = m->clients; c; c = c->next)
					if (c->isfullscreen)
						resizeclient(c, m->mx, m->my, m->mw, m->mh);
				resizebarwin(m);
			}
			focus(NULL);
			arrange(NULL);
		}
	}
}

void
configurerequest(XEvent *e)
{
	Client *c;
	Monitor *m;
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	XWindowChanges wc;

	if ((c = wintoclient(ev->window))) {
		if (ev->value_mask & CWBorderWidth)
			c->bw = ev->border_width;
		else if (c->isfullscreen)
			configure(c);
		else if (c->isfloating || !selmon->lt[selmon->sellt]->arrange) {
			m = c->mon;
			if (ev->value_mask & CWX) {
				c->oldx = c->x;
				c->x = ev->x;
			}
			if (ev->value_mask & CWY) {
				c->oldy = c->y;
				c->y = ev->y;
			}
			if (ev->value_mask & CWWidth) {
				c->oldw = c->w;
				c->w = ev->width;
			}
			if (ev->value_mask & CWHeight) {
				c->oldh = c->h;
				c->h = ev->height;
			}
			if ((c->x < m->mx || (c->x + c->w) > m->mx + m->mw) && c->isfloating)
				c->x = m->mx + (m->mw / 2 - WIDTH(c) / 2); /* center in x direction */
			if ((c->y < m->my || (c->y + c->h) > m->my + m->mh) && c->isfloating)
				c->y = m->my + (m->mh / 2 - HEIGHT(c) / 2); /* center in y direction */
			if ((ev->value_mask & (CWX|CWY)) && !(ev->value_mask & (CWWidth|CWHeight)))
				configure(c);
			if (ISVISIBLE(c))
				XMoveResizeWindow(dpy, c->win, c->x, c->y, c->w, c->h);
		} else
			configure(c);
	} else {
		wc.x = ev->x;
		wc.y = ev->y;
		wc.width = ev->width;
		wc.height = ev->height;
		wc.border_width = ev->border_width;
		wc.sibling = ev->above;
		wc.stack_mode = ev->detail;
		XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
	}
	XSync(dpy, False);
}

Monitor *
createmon(void)
{
	Monitor *m;

	m = ecalloc(1, sizeof(Monitor));
	m->tagset[0] = m->tagset[1] = 1;
	m->mfact = mfact;
	m->nmaster = nmaster;
	m->showbar = showbar;
	m->topbar = topbar;
	m->lt[0] = &layouts[0];
	m->lt[1] = &layouts[1 % LENGTH(layouts)];
	strncpy(m->ltsymbol, layouts[0].symbol, sizeof m->ltsymbol);
	m->tagmap = ecalloc(LENGTH(tags), sizeof(Pixmap));
	m->previewtag = -1;
	return m;
}

void
destroynotify(XEvent *e)
{
	Client *c;
	XDestroyWindowEvent *ev = &e->xdestroywindow;

	if ((c = wintoclient(ev->window)))
		unmanage(c, 1);
}

void
detach(Client *c)
{
	Client **tc;

	for (tc = &c->mon->clients; *tc && *tc != c; tc = &(*tc)->next);
	*tc = c->next;
}

void
detachstack(Client *c)
{
	Client **tc, *t;

	for (tc = &c->mon->stack; *tc && *tc != c; tc = &(*tc)->snext);
	*tc = c->snext;

	if (c == c->mon->sel) {
		for (t = c->mon->stack; t && !ISVISIBLE(t); t = t->snext);
		c->mon->sel = t;
	}
}

Monitor *
dirtomon(int dir)
{
	Monitor *m = NULL;

	if (dir > 0) {
		if (!(m = selmon->next))
			m = mons;
	} else if (selmon == mons)
		for (m = mons; m->next; m = m->next);
	else
		for (m = mons; m->next != selmon; m = m->next);
	return m;
}

int
statustextw(const char *stext)
{
        int w = 0, i;
        short isCode = 0;
        char *text, *p;
        int len = strlen(stext) + 1;

        if (!(text = (char*) malloc(sizeof(char)*len)))
                die("malloc");
        p = text;
        memcpy(text, stext, len);

        i = -1;
        while (text[++i]) {
                if (text[i] == '^') {
                        if (!isCode) {
                                isCode = 1;
                                text[i] = '\0';
                                w += TEXTW(text) - lrpad;
                                text[i] = '^';
                                if (text[++i] == 'f')
                                        w += atoi(text + ++i);
                        } else {
                                isCode = 0;
                                text = text + i + 1;
                                i = -1;
                        }
                }
        }
        if (!isCode)
                w += TEXTW(text) - lrpad;

        free(p);
        return w;
}

int
statuscolor(Clr *dest, const char *s)
{
        char buf[8];
        Clr c;
        int n = strcspn(s, "^");

        if (n != 7)
                return n;
        memcpy(buf, s, 7);
        buf[7] = '\0';
        if (XftColorAllocName(drw->dpy, drw->visual, drw->cmap, buf, &c)) {
                c.pixel |= OPAQUE << 24;
                *dest = c;
        }
        return n;
}

int
statusdrawtext(int x, int bh, char *stext)
{
        int i, w;
        short isCode = 0;
        char *text, *p;
        int len = strlen(stext) + 1;

        if (!(text = (char*) malloc(sizeof(char)*len)))
                die("malloc");
        p = text;
        memcpy(text, stext, len);

        drw->scheme[ColFg] = scheme[SchemeNorm][ColFg];
        drw->scheme[ColBg] = scheme[SchemeNorm][ColBg];

        i = -1;
        while (text[++i]) {
                if (text[i] == '^' && !isCode) {
                        isCode = 1;

                        text[i] = '\0';
                        w = TEXTW(text) - lrpad;
                        drw_text(drw, x, 0, w, bh, 0, text, 0);

                        x += w;

                        if (!strchr(text + i + 1, '^'))
                                break;
                        while (text[++i] != '^') {
                                if (text[i] == 'c') {
                                        i += statuscolor(&drw->scheme[ColFg], text + i + 1);
                                } else if (text[i] == 'b') {
                                        i += statuscolor(&drw->scheme[ColBg], text + i + 1);
                                } else if (text[i] == 'd') {
                                        drw->scheme[ColFg] = scheme[SchemeNorm][ColFg];
                                        drw->scheme[ColBg] = scheme[SchemeNorm][ColBg];
                                } else if (text[i] == 'r') {
                                        int rx, ry, rw, rh;

                                        if (sscanf(text + i + 1, "%d,%d,%d,%d", &rx, &ry, &rw, &rh) == 4)
                                                drw_rect(drw, rx + x, ry, rw, rh, 1, 0);
                                        i += strcspn(text + i + 1, "^");
                                } else if (text[i] == 'f') {
                                        x += atoi(text + ++i);
                                }
                        }

                        text = text + i + 1;
                        i = -1;
                        isCode = 0;
                }
        }

        if (!isCode) {
                w = TEXTW(text) - lrpad;
                drw_text(drw, x, 0, w, bh, 0, text, 0);
                x += w;
        }

        free(p);
        return x;
}

void
drawbar(Monitor *m)
{
	int x, w, tw = 0;
	int boxs = drw->fonts->h / 9;
	int boxw = drw->fonts->h / 6 + 2;
	unsigned int i, occ = 0, urg = 0;
	Client *c;

	if (!m->showbar)
		return;

	/* draw status first so it can be overdrawn by tags later */
	if (m == selmon || 1) { /* status is only drawn on selected monitor */
                char *text, *s, ch;
                int segx, sx;
                drw_setscheme(drw, scheme[LENGTH(colors)]);

                x = 0;
                for (text = s = stext; *s; s++) {
                        if ((unsigned char)(*s) < ' ') {
                                ch = *s;
                                *s = '\0';
                                segx = m->ww - 2 * BARPAD - statusw + x;
                                sx = statusdrawtext(segx, bh, text);
                                x += sx - segx;
                                *s = ch;
                                text = s + 1;
                        }
                }
                segx = m->ww - 2 * BARPAD - statusw + x;
                statusdrawtext(segx, bh, text);
                tw = statusw;
                drw_setscheme(drw, scheme[SchemeNorm]);
        }

	for (c = m->clients; c; c = c->next) {
		occ |= c->tags;
		if (c->isurgent)
			urg |= c->tags;
	}
	x = 0;
	for (i = 0; i < LENGTH(tags); i++) {
		if (!tagshown(m, occ, i))
			continue;
		w = TEXTW(TAGNAME(i));
		drw_setscheme(drw, scheme[m->tagset[m->seltags] & 1 << i ? SchemeSel : SchemeNorm]);
		drw_text(drw, x, 0, w, bh, lrpad / 2, TAGNAME(i), urg & 1 << i);
		if (usetagicons && occ & 1 << i)
			drw_rect(drw, x + boxs, boxs, boxw, boxw,
				m == selmon && selmon->sel && selmon->sel->tags & 1 << i,
				urg & 1 << i);
		x += w;
	}
	w = ltwidth(m);
	drw_setscheme(drw, scheme[SchemeLt]);
	if (m->lt[m->sellt]->icon) {
		drw_rect(drw, x, 0, w, bh, 1, 1);
		drawlticon(m, x + lrpad / 2, m->lt[m->sellt]->icon);
		x += w;
	} else
		x = drw_text(drw, x, 0, w, bh, lrpad / 2, m->ltsymbol, 0);

	if ((w = m->ww - 2 * BARPAD - tw - x) > bh) {
		if (m->sel) {
			drw_setscheme(drw, scheme[SchemeNorm]);
			drw_text(drw, x, 0, w, bh, lrpad / 2, m->sel->name, 0);
			if (m->sel->isfloating)
				drw_rect(drw, x + boxs, boxs, boxw, boxw, m->sel->isfixed, 0);
		} else {
			drw_setscheme(drw, scheme[SchemeNorm]);
			drw_rect(drw, x, 0, w, bh, 1, 1);
		}
	}
	drw_map(drw, m->barwin, 0, 0, m->ww - 2 * BARPAD, bh);
}

void
drawbars(void)
{
	Monitor *m;

	for (m = mons; m; m = m->next)
		drawbar(m);
}

void
enternotify(XEvent *e)
{
	Client *c;
	Monitor *m;
	XCrossingEvent *ev = &e->xcrossing;

	if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
		return;
	c = wintoclient(ev->window);
	m = c ? c->mon : wintomon(ev->window);
	if (m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
	} else if (!c || c == selmon->sel)
		return;
	focus(c);
}

void
expose(XEvent *e)
{
	Monitor *m;
	XExposeEvent *ev = &e->xexpose;

	if (ev->count == 0 && (m = wintomon(ev->window)))
		drawbar(m);
}

void
focus(Client *c)
{
	if (!c || !ISVISIBLE(c))
		for (c = selmon->stack; c && !ISVISIBLE(c); c = c->snext);
	if (selmon->sel && selmon->sel != c)
		unfocus(selmon->sel, 0);
	if (c) {
		if (c->mon != selmon)
			selmon = c->mon;
		if (c->isurgent)
			seturgent(c, 0);
		detachstack(c);
		attachstack(c);
		grabbuttons(c, 1);
		XSetWindowBorder(dpy, c->win, scheme[SchemeSel][ColBorder].pixel);
		if (c->iconic) {
			c->iconic = 0;
			setclientstate(c, NormalState);
		}
		setfocus(c);
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
	selmon->sel = c;
	drawbars();
}

/* there are some broken focus acquiring clients needing extra handling */
void
focusin(XEvent *e)
{
	XFocusChangeEvent *ev = &e->xfocus;

	if (selmon->sel && ev->window != selmon->sel->win)
		setfocus(selmon->sel);
}

void
focusmon(const Arg *arg)
{
	Monitor *m;

	if (!mons->next)
		return;
	if ((m = dirtomon(arg->i)) == selmon)
		return;
	unfocus(selmon->sel, 0);
	selmon = m;
	focus(NULL);
	if (m->sel)
		warp(m->sel->x + WIDTH(m->sel) / 2, m->sel->y + HEIGHT(m->sel) / 2);
	else
		warp(m->mx + m->mw / 2, m->my + m->mh / 2);
}

void
cyclelayout(const Arg *arg)
{
	int i, n = LENGTH(layouts);

	for (i = 0; i < n && &layouts[i] != selmon->lt[selmon->sellt]; i++);
	setlayout(&(Arg){ .v = &layouts[(i + arg->i + n) % n] });
}

void
focusstack(const Arg *arg)
{
	Client *c = NULL, *i;

	if (!selmon->sel || (selmon->sel->isfullscreen && lockfullscreen))
		return;
	if (arg->i > 0) {
		for (c = selmon->sel->next; c && !ISVISIBLE(c); c = c->next);
		if (!c)
			for (c = selmon->clients; c && !ISVISIBLE(c); c = c->next);
	} else {
		for (i = selmon->clients; i != selmon->sel; i = i->next)
			if (ISVISIBLE(i))
				c = i;
		if (!c)
			for (; i; i = i->next)
				if (ISVISIBLE(i))
					c = i;
	}
	if (c) {
		focus(c);
		restack(selmon);
	}
}

Atom
getatomprop(Client *c, Atom prop)
{
	int format;
	unsigned long nitems, dl;
	unsigned char *p = NULL;
	Atom da, atom = None;

	if (XGetWindowProperty(dpy, c->win, prop, 0L, sizeof atom, False, XA_ATOM,
		&da, &format, &nitems, &dl, &p) == Success && p) {
		if (nitems > 0 && format == 32)
			atom = *(long *)p;
		XFree(p);
	}
	return atom;
}

pid_t
getstatusbarpid(void)
{
	char buf[32], *str = buf, *c;
	FILE *fp;

	if (statuspid > 0) {
		snprintf(buf, sizeof(buf), "/proc/%u/cmdline", statuspid);
		if ((fp = fopen(buf, "r"))) {
			fgets(buf, sizeof(buf), fp);
			while ((c = strchr(str, '/')))
				str = c + 1;
			fclose(fp);
			if (!strcmp(str, STATUSBAR))
				return statuspid;
		}
	}
	if (!(fp = popen("pidof -s "STATUSBAR, "r")))
		return -1;
	fgets(buf, sizeof(buf), fp);
	pclose(fp);
	return strtol(buf, NULL, 10);
}

int
getrootptr(int *x, int *y)
{
	int di;
	unsigned int dui;
	Window dummy;

	return XQueryPointer(dpy, root, &dummy, &dummy, x, y, &di, &di, &dui);
}

long
getstate(Window w)
{
	int format;
	long result = -1;
	unsigned char *p = NULL;
	unsigned long n, extra;
	Atom real;

	if (XGetWindowProperty(dpy, w, wmatom[WMState], 0L, 2L, False, wmatom[WMState],
		&real, &format, &n, &extra, &p) != Success)
		return -1;
	if (n != 0 && format == 32)
		result = *(long *)p;
	XFree(p);
	return result;
}

int
gettextprop(Window w, Atom atom, char *text, unsigned int size)
{
	char **list = NULL;
	int n;
	XTextProperty name;

	if (!text || size == 0)
		return 0;
	text[0] = '\0';
	if (!XGetTextProperty(dpy, w, &name, atom) || !name.nitems)
		return 0;
	if (name.encoding == XA_STRING) {
		strncpy(text, (char *)name.value, size - 1);
	} else if (XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success && n > 0 && *list) {
		strncpy(text, *list, size - 1);
		XFreeStringList(list);
	}
	text[size - 1] = '\0';
	XFree(name.value);
	return 1;
}

void
grabbuttons(Client *c, int focused)
{
	updatenumlockmask();
	{
		unsigned int i, j;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		if (!focused)
			XGrabButton(dpy, AnyButton, AnyModifier, c->win, False,
				BUTTONMASK, GrabModeSync, GrabModeSync, None, None);
		for (i = 0; i < LENGTH(buttons); i++)
			if (buttons[i].click == ClkClientWin)
				for (j = 0; j < LENGTH(modifiers); j++)
					XGrabButton(dpy, buttons[i].button,
						buttons[i].mask | modifiers[j],
						c->win, False, BUTTONMASK,
						GrabModeAsync, GrabModeSync, None, None);
	}
}

void
grabkeys(void)
{
	updatenumlockmask();
	{
		unsigned int i, j, k;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		int start, end, skip;
		KeySym *syms;

		XUngrabKey(dpy, AnyKey, AnyModifier, root);
		XDisplayKeycodes(dpy, &start, &end);
		syms = XGetKeyboardMapping(dpy, start, end - start + 1, &skip);
		if (!syms)
			return;
		for (k = start; k <= end; k++)
			for (i = 0; i < LENGTH(keys); i++)
				/* skip modifier codes, we do that ourselves */
				if (keys[i].keysym == (k == 49 ? XK_grave : syms[(k - start) * skip]))
					for (j = 0; j < LENGTH(modifiers); j++)
						XGrabKey(dpy, k,
							 keys[i].mod | modifiers[j],
							 root, True,
							 GrabModeAsync, GrabModeAsync);
		XFree(syms);
	}
}

void
incnmaster(const Arg *arg)
{
	selmon->nmaster = MAX(selmon->nmaster + arg->i, 0);
	arrange(selmon);
}

#ifdef XINERAMA
static int
isuniquegeom(XineramaScreenInfo *unique, size_t n, XineramaScreenInfo *info)
{
	while (n--)
		if (unique[n].x_org == info->x_org && unique[n].y_org == info->y_org
		&& unique[n].width == info->width && unique[n].height == info->height)
			return 0;
	return 1;
}
#endif /* XINERAMA */

void
keypress(XEvent *e)
{
	unsigned int i;
	KeySym keysym;
	XKeyEvent *ev;

	ev = &e->xkey;
	keysym = ev->keycode == 49 ? XK_grave : XKeycodeToKeysym(dpy, (KeyCode)ev->keycode, 0);
	for (i = 0; i < LENGTH(keys); i++)
		if (keysym == keys[i].keysym
		&& CLEANMASK(keys[i].mod) == CLEANMASK(ev->state)
		&& keys[i].func) {
			if (keys[i].func == peektag)
				peekkey = ev->keycode;
			if (keys[i].func == spawn) {
				lastspawn = &keys[i];
				lastlaunch = launchid;
			}
			keys[i].func(&(keys[i].arg));
		}
}

void
genericevent(XEvent *e)
{
	XGenericEventCookie *c = &e->xcookie;

	if (c->extension != xi2opcode || !XGetEventData(dpy, c))
		return;
	if (c->evtype == XI_RawKeyPress)
		menukey(c->data);
	XFreeEventData(dpy, c);
}

void
menukey(XIRawEvent *re)
{
	char down[32], launch[32];
	XModifierKeymap *mm;
	KeyCode kc;
	KeySym keysym;
	unsigned int i, j, state = 0;
	const Key *k = NULL;

	if (re->flags & XIKeyRepeat)
		return;
	keysym = re->detail == 49 ? XK_grave : XKeycodeToKeysym(dpy, (KeyCode)re->detail, 0);
	for (i = 0; i < LENGTH(keys) && keys[i].keysym != keysym; i++);
	if (i == LENGTH(keys))
		return;
	XQueryKeymap(dpy, down);
	mm = XGetModifierMapping(dpy);
	for (i = 0; i < 8; i++)
		for (j = 0; j < mm->max_keypermod; j++) {
			kc = mm->modifiermap[i * mm->max_keypermod + j];
			if (kc && (down[kc / 8] & (1 << (kc % 8))))
				state |= 1 << i;
		}
	XFreeModifiermap(mm);
	for (i = 0; i < LENGTH(keys) && !k; i++)
		if (keysym == keys[i].keysym
		&& CLEANMASK(keys[i].mod) == CLEANMASK(state)
		&& keys[i].func && keys[i].func != peektag)
			k = &keys[i];
	if (!k || !procs("rofi", 0, NULL) || procs("slock", 0, NULL))
		return;
	if (k->mod & Mod4Mask) {
		snprintf(launch, sizeof(launch), "NAVI_LAUNCH=%u", lastlaunch);
		if (k == lastspawn && procs("rofi", 0, launch)) {
			procs("rofi", SIGTERM, NULL);
			lastspawn = NULL;
			return;
		}
		procs("rofi", SIGTERM, NULL);
	}
	if (k->func == spawn) {
		lastspawn = k;
		lastlaunch = launchid;
	}
	k->func(&k->arg);
}

int
procs(const char *name, int sig, const char *env)
{
	DIR *d;
	struct dirent *de;
	FILE *f;
	char path[300], comm[32], buf[32768], *p;
	size_t len;
	int n = 0, ok;

	if (!(d = opendir("/proc")))
		return 0;
	while ((de = readdir(d))) {
		if (!isdigit((unsigned char)de->d_name[0]))
			continue;
		snprintf(path, sizeof(path), "/proc/%s/comm", de->d_name);
		if (!(f = fopen(path, "r")))
			continue;
		if (fgets(comm, sizeof(comm), f)) {
			comm[strcspn(comm, "\n")] = '\0';
			ok = !strcmp(comm, name);
			if (ok && env) {
				fclose(f);
				snprintf(path, sizeof(path), "/proc/%s/environ", de->d_name);
				ok = 0;
				if ((f = fopen(path, "r"))) {
					len = fread(buf, 1, sizeof(buf) - 1, f);
					buf[len] = '\0';
					for (p = buf; p < buf + len; p += strlen(p) + 1)
						if (!strcmp(p, env))
							ok = 1;
				} else {
					continue;
				}
			}
			if (ok) {
				n++;
				if (sig)
					kill(atoi(de->d_name), sig);
			}
		}
		fclose(f);
	}
	closedir(d);
	return n;
}

void
keyrelease(XEvent *e)
{
	if (!peekkey || e->xkey.keycode != peekkey)
		return;
	peekkey = 0;
	hidetagpreview(selmon);
}

void
killclient(const Arg *arg)
{
	if (!selmon->sel)
		return;
	if (!sendevent(selmon->sel, wmatom[WMDelete])) {
		XGrabServer(dpy);
		XSetErrorHandler(xerrordummy);
		XSetCloseDownMode(dpy, DestroyAll);
		XKillClient(dpy, selmon->sel->win);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
}

void
manage(Window w, XWindowAttributes *wa)
{
	Client *c, *t = NULL;
	Monitor *m;
	Window trans = None;
	XWindowChanges wc;
	int game = 0;

	c = ecalloc(1, sizeof(Client));
	c->win = w;
	c->pid = winpid(w);
	/* geometry */
	c->x = c->oldx = wa->x;
	c->y = c->oldy = wa->y;
	c->w = c->oldw = wa->width;
	c->h = c->oldh = wa->height;
	c->oldbw = wa->border_width;

	updatetitle(c);
	if (XGetTransientForHint(dpy, w, &trans) && (t = wintoclient(trans))) {
		c->mon = t->mon;
		c->tags = t->tags;
	} else {
		c->mon = selmon;
		applyrules(c);
		if ((game = isgame(w)) && (m = recttomon(wa->x, wa->y, wa->width, wa->height)) != c->mon) {
			c->mon = m;
			c->tags = m->tagset[m->seltags];
		}
	}

	if (c->x + WIDTH(c) > c->mon->wx + c->mon->ww)
		c->x = c->mon->wx + c->mon->ww - WIDTH(c);
	if (c->y + HEIGHT(c) > c->mon->wy + c->mon->wh)
		c->y = c->mon->wy + c->mon->wh - HEIGHT(c);
	c->x = MAX(c->x, c->mon->wx);
	c->y = MAX(c->y, c->mon->wy);
	c->bw = borderpx;

	wc.border_width = c->bw;
	XConfigureWindow(dpy, w, CWBorderWidth, &wc);
	XSetWindowBorder(dpy, w, scheme[SchemeNorm][ColBorder].pixel);
	configure(c); /* propagates border_width, if size doesn't change */
	updatewindowtype(c);
	updatesizehints(c);
	updatewmhints(c);
	XSelectInput(dpy, w, EnterWindowMask|FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
	if (c->isscratch) {
		c->w = c->mon->ww * 75 / 100 - 2 * c->bw;
		c->h = c->mon->wh * 70 / 100 - 2 * c->bw;
		c->x = c->mon->wx + (c->mon->ww - WIDTH(c)) / 2;
		c->y = c->mon->wy + (c->mon->wh - HEIGHT(c)) / 2;
	}
	grabbuttons(c, 0);
	if (!c->isfloating)
		c->isfloating = c->oldstate = trans != None || c->isfixed;
	if (c->isfloating)
		XRaiseWindow(dpy, c->win);
	attach(c);
	attachstack(c);
	XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32, PropModeAppend,
		(unsigned char *) &(c->win), 1);
	XMoveResizeWindow(dpy, c->win, c->x + 2 * sw, c->y, c->w, c->h); /* some windows require this */
	setclientstate(c, NormalState);
	if (game && c->mon != selmon) {
		unfocus(selmon->sel, 0);
		selmon = c->mon;
	}
	if (c->mon == selmon)
		unfocus(selmon->sel, 0);
	c->mon->sel = c;
	arrange(c->mon);
	XMapWindow(dpy, c->win);
	focus(NULL);
	if (game && selmon->sel == c)
		warp(c->x + WIDTH(c) / 2, c->y + HEIGHT(c) / 2);
}

void
mappingnotify(XEvent *e)
{
	XMappingEvent *ev = &e->xmapping;

	XRefreshKeyboardMapping(ev);
	if (ev->request == MappingKeyboard)
		grabkeys();
}

void
maprequest(XEvent *e)
{
	static XWindowAttributes wa;
	XMapRequestEvent *ev = &e->xmaprequest;

	if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect)
		return;
	if (!wintoclient(ev->window))
		manage(ev->window, &wa);
}

static XGlyphInfo iconref;
static int iconh, icong;
static XftFont *iconfont;
static void iconrect(int x, int y, int w, int h);

static void
iconfontopen(void)
{
	FcPattern *p;
	FcResult r;
	FcPattern *m;

	if (iconfont || !drw->fonts->pattern || !(p = FcPatternDuplicate(drw->fonts->pattern)))
		return;
	FcPatternDel(p, FC_SIZE);
	FcPatternDel(p, FC_PIXEL_SIZE);
	FcPatternAddDouble(p, FC_PIXEL_SIZE, iconh * 0.8);
	FcPatternDel(p, FC_WEIGHT);
	FcPatternAddInteger(p, FC_WEIGHT, FC_WEIGHT_BOLD);
	if ((m = XftFontMatch(drw->dpy, screen, p, &r)))
		iconfont = XftFontOpenPattern(drw->dpy, m);
	FcPatternDestroy(p);
}

static int
icontextwidth(const char *t)
{
	XGlyphInfo e;

	iconfontopen();
	if (!iconfont)
		return TEXTW(t) - lrpad;
	XftTextExtentsUtf8(drw->dpy, iconfont, (const FcChar8 *)t, strlen(t), &e);
	return e.width;
}

static void
icontext(int x, int y, int w, int h, const char *t)
{
	XGlyphInfo e;
	XftDraw *d;

	if (!iconfont) {
		drw_text(drw, x, y, w, h, MAX(0, (w - icontextwidth(t)) / 2), t, 1);
		return;
	}
	iconrect(x, y, w, h);
	XftTextExtentsUtf8(drw->dpy, iconfont, (const FcChar8 *)t, strlen(t), &e);
	d = XftDrawCreate(drw->dpy, drw->drawable, drw->visual, drw->cmap);
	XftDrawStringUtf8(d, &drw->scheme[ColBg], iconfont,
	                  x + (w - e.width) / 2 + e.x, y + (h - e.height) / 2 + e.y,
	                  (const FcChar8 *)t, strlen(t));
	XftDrawDestroy(d);
}

static void
iconmetrics(void)
{
	const char *ref = "\U000f003d";
	int h, d, best = 0;

	if (iconh)
		return;
	XftTextExtentsUtf8(drw->dpy, drw->fonts->xfont, (const FcChar8 *)ref, strlen(ref), &iconref);
	if (!iconref.height) {
		iconref.height = drw->fonts->h * 3 / 5;
		iconref.y = drw->fonts->xfont->ascent * 4 / 5;
	}
	icong = MAX(1, iconref.height / 9);
	for (d = 0; d < 7 && !best; d++) {
		h = iconref.height + (d % 2 ? -(d + 1) / 2 : d / 2);
		if (h > 3 * icong && (h - 2 * icong) % 3 == 0 && (h - icong) % 2 == 0)
			best = h;
	}
	iconh = best ? best : iconref.height;
}

static int
iconwidth(Monitor *m)
{
	int w = iconh * 4 / 3;

	if (m->lt[m->sellt]->icon == IconMonocle && *m->ltsymbol)
		w = MAX(w, icontextwidth(m->ltsymbol) + 2 * icong + 4);
	return w;
}

int
ltwidth(Monitor *m)
{
	if (!m->lt[m->sellt]->icon)
		return TEXTW(m->ltsymbol);
	iconmetrics();
	return iconwidth(m) + lrpad;
}

static void
iconrect(int x, int y, int w, int h)
{
	if (w > 0 && h > 0)
		drw_rect(drw, x, y, w, h, 1, 0);
}

void
drawlticon(Monitor *m, int x, int icon)
{
	int g, H, W, y, mw, rw, th, lh, a, b, i, s3, sh;

	iconmetrics();
	g = icong;
	H = iconh;
	W = iconwidth(m);
	y = (bh - (int)drw->fonts->h) / 2 + drw->fonts->xfont->ascent - iconref.y - (H - (int)iconref.height) / 2;
	mw = W * 9 / 20;
	if ((W - mw - 2 * g) % 2)
		mw++;
	rw = W - mw - g;
	th = (H - g) / 2;
	lh = H - g - th;
	if ((lh - g) % 2 && (icon == IconDwindle || icon == IconSpiral)) {
		lh++;
		th--;
	}
	a = (rw - g) / 2;
	b = rw - g - a;
	sh = (lh - g) / 2;
	switch (icon) {
	case IconTile:
		iconrect(x, y, mw, H);
		s3 = (H - 2 * g) / 3;
		for (i = 0; i < 3; i++)
			iconrect(x + mw + g, y + i * (s3 + g), rw, i < 2 ? s3 : H - 2 * (s3 + g));
		break;
	case IconCenter:
		a = W * 2 / 5;
		if ((W - a - 2 * g) % 2)
			a++;
		b = (W - a - 2 * g) / 2;
		iconrect(x, y, b, H);
		iconrect(x + b + g, y, a, H);
		iconrect(x + b + g + a + g, y, b, H);
		break;
	case IconDwindle:
		iconrect(x, y, mw, H);
		iconrect(x + mw + g, y, rw, th);
		iconrect(x + mw + g, y + th + g, a, lh);
		iconrect(x + mw + g + a + g, y + th + g, b, sh);
		iconrect(x + mw + g + a + g, y + th + g + sh + g, b, lh - sh - g);
		break;
	case IconSpiral:
		iconrect(x, y, mw, H);
		iconrect(x + mw + g, y, rw, th);
		iconrect(x + mw + g + a + g, y + th + g, b, lh);
		iconrect(x + mw + g, y + th + g, a, sh);
		iconrect(x + mw + g, y + th + g + sh + g, a, lh - sh - g);
		break;
	case IconFloat:
		a = W * 5 / 8;
		b = H * 2 / 3;
		iconrect(x, y, a, b);
		drw_rect(drw, x + W - a - g, y + H - b - g, a + g, b + g, 1, 1);
		iconrect(x + W - a, y + H - b, a, b);
		break;
	case IconMonocle:
		if (!*m->ltsymbol) {
			iconrect(x, y, W, H);
			break;
		}
		icontext(x, y, W, H, m->ltsymbol);
		break;
	}
}

void
dwindle(Monitor *m)
{
	unsigned int n, i;
	int x = m->wx + gappx, y = m->wy + gappx, w = m->ww - 2 * gappx, h = m->wh - 2 * gappx, part;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		if (i + 1 == n) {
			resize(c, x, y, w - 2 * c->bw, h - 2 * c->bw, 0);
		} else if (w >= h) {
			part = i ? w / 2 : w * m->mfact;
			resize(c, x, y, part - gappx - 2 * c->bw, h - 2 * c->bw, 0);
			x += part;
			w -= part;
		} else {
			part = h / 2;
			resize(c, x, y, w - 2 * c->bw, part - gappx - 2 * c->bw, 0);
			y += part;
			h -= part;
		}
	}
}

void
spiral(Monitor *m)
{
	unsigned int n, i;
	int x = m->wx + gappx, y = m->wy + gappx, w = m->ww - 2 * gappx, h = m->wh - 2 * gappx, part;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		if (i + 1 == n) {
			resize(c, x, y, w - 2 * c->bw, h - 2 * c->bw, 0);
			break;
		}
		switch (i % 4) {
		case 0:
			part = i ? w / 2 : w * m->mfact;
			resize(c, x, y, part - gappx - 2 * c->bw, h - 2 * c->bw, 0);
			x += part;
			w -= part;
			break;
		case 1:
			part = h / 2;
			resize(c, x, y, w - 2 * c->bw, part - gappx - 2 * c->bw, 0);
			y += part;
			h -= part;
			break;
		case 2:
			part = w / 2;
			resize(c, x + w - part + gappx, y, part - gappx - 2 * c->bw, h - 2 * c->bw, 0);
			w -= part;
			break;
		case 3:
			part = h / 2;
			resize(c, x, y + h - part + gappx, w - 2 * c->bw, part - gappx - 2 * c->bw, 0);
			h -= part;
			break;
		}
	}
}

void
monocle(Monitor *m)
{
	unsigned int n = 0;
	Client *c;

	for (c = m->clients; c; c = c->next)
		if (ISVISIBLE(c))
			n++;
	if (n > 9)
		snprintf(m->ltsymbol, sizeof m->ltsymbol, "9+");
	else if (n > 0)
		snprintf(m->ltsymbol, sizeof m->ltsymbol, "%u", n);
	for (c = nexttiled(m->clients); c; c = nexttiled(c->next))
		resize(c, m->wx + gappx, m->wy + gappx, m->ww - 2 * gappx - 2 * c->bw, m->wh - 2 * gappx - 2 * c->bw, 0);
}

void
motionnotify(XEvent *e)
{
	Monitor *m;
	XMotionEvent *ev = &e->xmotion;

	for (m = mons; m; m = m->next)
		if (ev->window == m->barwin) {
			int i = tagatx(m, ev->x);
			if (i < 0)
				hidetagpreview(m);
			else if (i != m->previewtag)
				showtagpreview(m, i);
			return;
		}
	if (ev->window != root)
		return;
	if ((m = recttomon(ev->x_root, ev->y_root, 1, 1)) != motionmon && motionmon && m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	motionmon = m;
}

void
warp(int x, int y)
{
	XEvent ev;

	XWarpPointer(dpy, None, root, 0, 0, 0, 0, x, y);
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask|PointerMotionMask, &ev));
	motionmon = recttomon(x, y, 1, 1);
}

void
movestack(const Arg *arg)
{
	Client *c = NULL, *p = NULL, *pc = NULL, *i, *t;

	if (!selmon->sel || selmon->sel->isfloating)
		return;
	if (arg->i > 0) {
		for (c = selmon->sel->next; c && (!ISVISIBLE(c) || c->isfloating); c = c->next);
		if (!c)
			for (c = selmon->clients; c && (!ISVISIBLE(c) || c->isfloating); c = c->next);
	} else {
		for (i = selmon->clients; i != selmon->sel; i = i->next)
			if (ISVISIBLE(i) && !i->isfloating)
				c = i;
		if (!c)
			for (; i; i = i->next)
				if (ISVISIBLE(i) && !i->isfloating)
					c = i;
	}
	if (!c || c == selmon->sel)
		return;
	for (i = selmon->clients; i && (!p || !pc); i = i->next) {
		if (i->next == selmon->sel)
			p = i;
		if (i->next == c)
			pc = i;
	}
	t = selmon->sel->next == c ? selmon->sel : selmon->sel->next;
	selmon->sel->next = c->next == selmon->sel ? c : c->next;
	c->next = t;
	if (p && p != c)
		p->next = c;
	if (pc && pc != selmon->sel)
		pc->next = selmon->sel;
	if (selmon->sel == selmon->clients)
		selmon->clients = c;
	else if (c == selmon->clients)
		selmon->clients = selmon->sel;
	arrange(selmon);
}

void
movemouse(const Arg *arg)
{
	int x, y, ocx, ocy, nx, ny;
	Client *c;
	Monitor *m;
	XEvent ev;
	Time lasttime = 0;

	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support moving fullscreen windows by mouse */
		return;
	restack(selmon);
	ocx = c->x;
	ocy = c->y;
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, cursor[CurMove]->cursor, CurrentTime) != GrabSuccess)
		return;
	if (!getrootptr(&x, &y))
		return;
	do {
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nx = ocx + (ev.xmotion.x - x);
			ny = ocy + (ev.xmotion.y - y);
			if (abs(selmon->wx - nx) < snap)
				nx = selmon->wx;
			else if (abs((selmon->wx + selmon->ww) - (nx + WIDTH(c))) < snap)
				nx = selmon->wx + selmon->ww - WIDTH(c);
			if (abs(selmon->wy - ny) < snap)
				ny = selmon->wy;
			else if (abs((selmon->wy + selmon->wh) - (ny + HEIGHT(c))) < snap)
				ny = selmon->wy + selmon->wh - HEIGHT(c);
			if (!c->isfloating && selmon->lt[selmon->sellt]->arrange
			&& (abs(nx - c->x) > snap || abs(ny - c->y) > snap))
				togglefloating(NULL);
			if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
				resize(c, nx, ny, c->w, c->h, 1);
			break;
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

Client *
nexttiled(Client *c)
{
	for (; c && (c->isfloating || !ISVISIBLE(c)); c = c->next);
	return c;
}

void
pop(Client *c)
{
	detach(c);
	attach(c);
	focus(c);
	arrange(c->mon);
}

void
propertynotify(XEvent *e)
{
	Client *c;
	Window trans;
	XPropertyEvent *ev = &e->xproperty;

	if ((ev->window == root) && (ev->atom == XA_WM_NAME))
		updatestatus();
	else if ((ev->window == root) && (ev->atom == XA_RESOURCE_MANAGER))
		reloadcolors();
	else if (ev->state == PropertyDelete)
		return; /* ignore */
	else if ((c = wintoclient(ev->window))) {
		switch(ev->atom) {
		default: break;
		case XA_WM_TRANSIENT_FOR:
			if (!c->isfloating && (XGetTransientForHint(dpy, c->win, &trans)) &&
				(c->isfloating = (wintoclient(trans)) != NULL))
				arrange(c->mon);
			break;
		case XA_WM_NORMAL_HINTS:
			c->hintsvalid = 0;
			break;
		case XA_WM_HINTS:
			updatewmhints(c);
			drawbars();
			break;
		}
		if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) {
			updatetitle(c);
			if (c == c->mon->sel)
				drawbar(c->mon);
		}
		if (ev->atom == netatom[NetWMWindowType])
			updatewindowtype(c);
	}
}


Monitor *
recttomon(int x, int y, int w, int h)
{
	Monitor *m, *r = selmon;
	int a, area = 0;

	for (m = mons; m; m = m->next)
		if ((a = INTERSECT(x, y, w, h, m)) > area) {
			area = a;
			r = m;
		}
	return r;
}

void
resize(Client *c, int x, int y, int w, int h, int interact)
{
	if (applysizehints(c, &x, &y, &w, &h, interact))
		resizeclient(c, x, y, w, h);
}

void
resizeclient(Client *c, int x, int y, int w, int h)
{
	XWindowChanges wc;

	c->oldx = c->x; c->x = wc.x = x;
	c->oldy = c->y; c->y = wc.y = y;
	c->oldw = c->w; c->w = wc.width = w;
	c->oldh = c->h; c->h = wc.height = h;
	wc.border_width = c->bw;
	XConfigureWindow(dpy, c->win, CWX|CWY|CWWidth|CWHeight|CWBorderWidth, &wc);
	configure(c);
	XSync(dpy, False);
}

void
resizemouse(const Arg *arg)
{
	int ocx, ocy, nw, nh;
	int ocx2, ocy2, nx, ny;
	int horizcorner, vertcorner;
	int di;
	unsigned int dui;
	Window dummy;
	Client *c;
	Monitor *m;
	XEvent ev;
	Time lasttime = 0;

	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support resizing fullscreen windows by mouse */
		return;
	restack(selmon);
	ocx = c->x;
	ocy = c->y;
	ocx2 = c->x + c->w;
	ocy2 = c->y + c->h;
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, cursor[CurResize]->cursor, CurrentTime) != GrabSuccess)
		return;
	if (!XQueryPointer(dpy, c->win, &dummy, &dummy, &di, &di, &nx, &ny, &dui)) {
		XUngrabPointer(dpy, CurrentTime);
		return;
	}
	horizcorner = nx < c->w / 2;
	vertcorner = ny < c->h / 2;
	XWarpPointer(dpy, None, c->win, 0, 0, 0, 0,
		horizcorner ? -c->bw : c->w + c->bw - 1,
		vertcorner ? -c->bw : c->h + c->bw - 1);
	do {
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nx = horizcorner && ocx2 - ev.xmotion.x >= c->minw ? ev.xmotion.x : c->x;
			ny = vertcorner && ocy2 - ev.xmotion.y >= c->minh ? ev.xmotion.y : c->y;
			nw = MAX(horizcorner ? ocx2 - nx : ev.xmotion.x - ocx - 2 * c->bw + 1, 1);
			nh = MAX(vertcorner ? ocy2 - ny : ev.xmotion.y - ocy - 2 * c->bw + 1, 1);
			if (horizcorner && ev.xmotion.x > ocx2)
				nx = ocx2 - (nw = MAX(c->minw, 1));
			if (vertcorner && ev.xmotion.y > ocy2)
				ny = ocy2 - (nh = MAX(c->minh, 1));
			if (c->mon->wx + nw >= selmon->wx && c->mon->wx + nw <= selmon->wx + selmon->ww
			&& c->mon->wy + nh >= selmon->wy && c->mon->wy + nh <= selmon->wy + selmon->wh)
			{
				if (!c->isfloating && selmon->lt[selmon->sellt]->arrange
				&& (abs(nw - c->w) > snap || abs(nh - c->h) > snap))
					togglefloating(NULL);
			}
			if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
				resize(c, nx, ny, nw, nh, 1);
			break;
		}
	} while (ev.type != ButtonRelease);
	XWarpPointer(dpy, None, c->win, 0, 0, 0, 0,
		horizcorner ? -c->bw : c->w + c->bw - 1,
		vertcorner ? -c->bw : c->h + c->bw - 1);
	XUngrabPointer(dpy, CurrentTime);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

void
restack(Monitor *m)
{
	Client *c;
	XEvent ev;
	XWindowChanges wc;

	drawbar(m);
	if (!m->sel)
		return;
	if (m->sel->isfloating || !m->lt[m->sellt]->arrange)
		XRaiseWindow(dpy, m->sel->win);
	if (m->lt[m->sellt]->arrange) {
		wc.stack_mode = Below;
		wc.sibling = m->barwin;
		for (c = m->stack; c; c = c->snext)
			if (!c->isfloating && ISVISIBLE(c)) {
				XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
				wc.sibling = c->win;
			}
	}
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void
run(void)
{
	XEvent ev;
	/* main event loop */
	XSync(dpy, False);
	while (running && !XNextEvent(dpy, &ev))
		if (handler[ev.type])
			handler[ev.type](&ev); /* call handler */
}

void
scan(void)
{
	unsigned int i, num;
	Window d1, d2, *wins = NULL;
	XWindowAttributes wa;

	if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
		for (i = 0; i < num; i++) {
			if (!XGetWindowAttributes(dpy, wins[i], &wa)
			|| wa.override_redirect || XGetTransientForHint(dpy, wins[i], &d1))
				continue;
			if (wa.map_state == IsViewable || getstate(wins[i]) == IconicState)
				manage(wins[i], &wa);
		}
		for (i = 0; i < num; i++) { /* now the transients */
			if (!XGetWindowAttributes(dpy, wins[i], &wa))
				continue;
			if (XGetTransientForHint(dpy, wins[i], &d1)
			&& (wa.map_state == IsViewable || getstate(wins[i]) == IconicState))
				manage(wins[i], &wa);
		}
		if (wins)
			XFree(wins);
	}
}

void
sendmon(Client *c, Monitor *m)
{
	if (c->mon == m)
		return;
	if (!c->isfullscreen)
		unfocus(c, 1);
	detach(c);
	detachstack(c);
	c->mon = m;
	c->tags = m->tagset[m->seltags]; /* assign tags of target monitor */
	attach(c);
	attachstack(c);
	if (c->isfullscreen) {
		resizeclient(c, m->mx, m->my, m->mw, m->mh);
		selmon = m;
		focus(c);
		warp(m->mx + m->mw / 2, m->my + m->mh / 2);
	} else
		focus(NULL);
	arrange(NULL);
}

void
setclientstate(Client *c, long state)
{
	long data[] = { state, None };

	XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
		PropModeReplace, (unsigned char *)data, 2);
}

int
sendevent(Client *c, Atom proto)
{
	int n;
	Atom *protocols;
	int exists = 0;
	XEvent ev;

	if (XGetWMProtocols(dpy, c->win, &protocols, &n)) {
		while (!exists && n--)
			exists = protocols[n] == proto;
		XFree(protocols);
	}
	if (exists) {
		ev.type = ClientMessage;
		ev.xclient.window = c->win;
		ev.xclient.message_type = wmatom[WMProtocols];
		ev.xclient.format = 32;
		ev.xclient.data.l[0] = proto;
		ev.xclient.data.l[1] = CurrentTime;
		XSendEvent(dpy, c->win, False, NoEventMask, &ev);
	}
	return exists;
}

void
setfocus(Client *c)
{
	if (!c->neverfocus)
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
	XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *)&c->win, 1);
	sendevent(c, wmatom[WMTakeFocus]);
}

void
setfullscreen(Client *c, int fullscreen)
{
	if (fullscreen && !c->isfullscreen) {
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
			PropModeReplace, (unsigned char*)&netatom[NetWMFullscreen], 1);
		c->isfullscreen = 1;
		c->oldstate = c->isfloating;
		c->oldbw = c->bw;
		c->bw = 0;
		c->isfloating = 1;
		resizeclient(c, c->mon->mx, c->mon->my, c->mon->mw, c->mon->mh);
		XRaiseWindow(dpy, c->win);
	} else if (!fullscreen && c->isfullscreen){
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
			PropModeReplace, (unsigned char*)0, 0);
		c->isfullscreen = 0;
		c->isfloating = c->oldstate;
		c->bw = c->oldbw;
		c->x = c->oldx;
		c->y = c->oldy;
		c->w = c->oldw;
		c->h = c->oldh;
		resizeclient(c, c->x, c->y, c->w, c->h);
		arrange(c->mon);
	}
}

void
setlayout(const Arg *arg)
{
	if (!arg || !arg->v || arg->v != selmon->lt[selmon->sellt])
		selmon->sellt ^= 1;
	if (arg && arg->v)
		selmon->lt[selmon->sellt] = (Layout *)arg->v;
	strncpy(selmon->ltsymbol, selmon->lt[selmon->sellt]->symbol, sizeof selmon->ltsymbol);
	if (selmon->sel)
		arrange(selmon);
	else
		drawbar(selmon);
}

void
peektag(const Arg *arg)
{
	int i;

	for (i = 0; i < (int)LENGTH(tags) && !(arg->ui & 1 << i); i++);
	if (i < (int)LENGTH(tags))
		showtagpreview(selmon, i);
}

void
resetlayout(const Arg *arg)
{
	if (arg->v != selmon->lt[selmon->sellt]) {
		setlayout(arg);
		return;
	}
	selmon->nmaster = nmaster;
	selmon->mfact = mfact;
	arrange(selmon);
}

/* arg > 1.0 will set mfact absolutely */
void
setmfact(const Arg *arg)
{
	float f;

	if (!arg || !selmon->lt[selmon->sellt]->arrange)
		return;
	f = arg->f < 1.0 ? arg->f + selmon->mfact : arg->f - 1.0;
	if (f < 0.05 || f > 0.95)
		return;
	selmon->mfact = f;
	arrange(selmon);
}

void
setup(void)
{
	int i;
	XSetWindowAttributes wa;
	Atom utf8string;
	struct sigaction sa;

	/* do not transform children into zombies when they terminate */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NOCLDSTOP | SA_NOCLDWAIT | SA_RESTART;
	sa.sa_handler = SIG_IGN;
	sigaction(SIGCHLD, &sa, NULL);

	/* clean up any zombies (inherited from .xinitrc etc) immediately */
	while (waitpid(-1, NULL, WNOHANG) > 0);

	/* init screen */
	screen = DefaultScreen(dpy);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	root = RootWindow(dpy, screen);
	xinitvisual();
	drw = drw_create(dpy, screen, root, sw, sh, visual, depth, cmap);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("no fonts could be loaded.");
	lrpad = drw->fonts->h;
	bh = drw->fonts->h * barheight;
	updategeom();
	/* init atoms */
	utf8string = XInternAtom(dpy, "UTF8_STRING", False);
	wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
	wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
	wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
	wmatom[WMChangeState] = XInternAtom(dpy, "WM_CHANGE_STATE", False);
	netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
	wmpidatom = XInternAtom(dpy, "_NET_WM_PID", False);
	netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
	netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
	netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
	netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
	netatom[NetWMFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
	netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
	netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
	netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
	/* init cursors */
	cursor[CurNormal] = drw_cur_create(drw, XC_left_ptr);
	cursor[CurResize] = drw_cur_create(drw, XC_sizing);
	cursor[CurMove] = drw_cur_create(drw, XC_fleur);
	/* init appearance */
	XrmInitialize();
	loadxrdb();
        scheme = ecalloc(LENGTH(colors) + 1, sizeof(Clr *));
        scheme[LENGTH(colors)] = drw_scm_create(drw, (const char **)colors[0], alphas[0], 3);
	for (i = 0; i < LENGTH(colors); i++)
		scheme[i] = drw_scm_create(drw, (const char **)colors[i], alphas[i], 3);
	/* init bars */
	updatebars();
	updatestatus();
	/* supporting window for NetWMCheck */
	wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], utf8string, 8,
		PropModeReplace, (unsigned char *) "dwm", 3);
	XChangeProperty(dpy, root, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	/* EWMH support per view */
	XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
		PropModeReplace, (unsigned char *) netatom, NetLast);
	XDeleteProperty(dpy, root, netatom[NetClientList]);
	/* select events */
	wa.cursor = cursor[CurNormal]->cursor;
	wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask
		|ButtonPressMask|PointerMotionMask|EnterWindowMask
		|LeaveWindowMask|StructureNotifyMask|PropertyChangeMask;
	XChangeWindowAttributes(dpy, root, CWEventMask|CWCursor, &wa);
	XSelectInput(dpy, root, wa.event_mask);
	XkbSetDetectableAutoRepeat(dpy, True, NULL);
	{
		int ev, err, major = 2, minor = 2;
		unsigned char m[XIMaskLen(XI_LASTEVENT)] = { 0 };
		XIEventMask em = { XIAllMasterDevices, sizeof(m), m };

		if (XQueryExtension(dpy, "XInputExtension", &xi2opcode, &ev, &err)
		&& XIQueryVersion(dpy, &major, &minor) == Success) {
			XISetMask(m, XI_RawKeyPress);
			XISelectEvents(dpy, root, &em, 1);
		} else {
			xi2opcode = -1;
		}
	}
	grabkeys();
	focus(NULL);
}

void
seturgent(Client *c, int urg)
{
	XWMHints *wmh;

	c->isurgent = urg;
	if (!(wmh = XGetWMHints(dpy, c->win)))
		return;
	wmh->flags = urg ? (wmh->flags | XUrgencyHint) : (wmh->flags & ~XUrgencyHint);
	XSetWMHints(dpy, c->win, wmh);
	XFree(wmh);
}

void
showhide(Client *c)
{
	if (!c)
		return;
	if (ISVISIBLE(c)) {
		/* show clients top down */
		XMoveWindow(dpy, c->win, c->x, c->y);
		if ((!c->mon->lt[c->mon->sellt]->arrange || c->isfloating) && !c->isfullscreen)
			resize(c, c->x, c->y, c->w, c->h, 0);
		showhide(c->snext);
	} else {
		/* hide clients bottom up */
		showhide(c->snext);
		XMoveWindow(dpy, c->win, WIDTH(c) * -2, c->y);
	}
}

void
sigstatusbar(const Arg *arg)
{
	union sigval sv;

	if (!statussig)
		return;
	sv.sival_int = arg->i;
	if ((statuspid = getstatusbarpid()) <= 0)
		return;

	sigqueue(statuspid, SIGRTMIN+statussig, sv);
}

void
spawn(const Arg *arg)
{
	struct sigaction sa;
	char id[16];
	unsigned int slot = launchid % LENGTH(launches);

	launches[slot].id = launchid;
	launches[slot].mon = selmon->num;
	launches[slot].tags = selmon->tagset[selmon->seltags];
	launches[slot].time = time(NULL);
	launches[slot].used = 0;
	snprintf(id, sizeof(id), "%u", launchid++);

	if (fork() == 0) {
		setenv("NAVI_LAUNCH", id, 1);
		if (dpy)
			close(ConnectionNumber(dpy));
		setsid();

		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		sa.sa_handler = SIG_DFL;
		sigaction(SIGCHLD, &sa, NULL);

		execvp(((char **)arg->v)[0], (char **)arg->v);
		die("dwm: execvp '%s' failed:", ((char **)arg->v)[0]);
	}
}

void
tag(const Arg *arg)
{
	if (selmon->sel && arg->ui & TAGMASK) {
		selmon->sel->tags = arg->ui & TAGMASK;
		focus(NULL);
		arrange(selmon);
	}
}

void
tagmon(const Arg *arg)
{
	if (!selmon->sel || !mons->next)
		return;
	sendmon(selmon->sel, dirtomon(arg->i));
}

void
togglescratch(const Arg *arg)
{
	Client *c;
	Monitor *m;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->isscratch)
				goto found;
	spawn(&(Arg){ .v = scratchcmd });
	return;
found:
	if (ISVISIBLE(c)) {
		c->tags = 0;
		focus(NULL);
		arrange(c->mon);
	} else {
		if (c->mon != selmon)
			sendmon(c, selmon);
		c->tags = selmon->tagset[selmon->seltags];
		arrange(c->mon);
		focus(c);
	}
}

void
tile(Monitor *m)
{
	unsigned int i, n, h, mw, my, ty;
	int ax = m->wx + gappx, ay = m->wy + gappx, aw = m->ww - gappx, ah = m->wh - gappx;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	if (n > m->nmaster)
		mw = m->nmaster ? aw * m->mfact : 0;
	else
		mw = aw;
	for (i = my = ty = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++)
		if (i < m->nmaster) {
			h = (ah - my) / (MIN(n, m->nmaster) - i);
			resize(c, ax, ay + my, mw - gappx - 2 * c->bw, h - gappx - 2 * c->bw, 0);
			if (my + HEIGHT(c) + gappx < ah)
				my += HEIGHT(c) + gappx;
		} else {
			h = (ah - ty) / (n - i);
			resize(c, ax + mw, ay + ty, aw - mw - gappx - 2 * c->bw, h - gappx - 2 * c->bw, 0);
			if (ty + HEIGHT(c) + gappx < ah)
				ty += HEIGHT(c) + gappx;
		}
}

void
togglebar(const Arg *arg)
{
	selmon->showbar = !selmon->showbar;
	updatebarpos(selmon);
	resizebarwin(selmon);
	arrange(selmon);
}

void
togglefloating(const Arg *arg)
{
	if (!selmon->sel)
		return;
	if (selmon->sel->isfullscreen) /* no support for fullscreen windows */
		return;
	selmon->sel->isfloating = !selmon->sel->isfloating || selmon->sel->isfixed;
	if (selmon->sel->isfloating)
		resize(selmon->sel, selmon->sel->x, selmon->sel->y,
			selmon->sel->w, selmon->sel->h, 0);
	arrange(selmon);
}

void
toggletag(const Arg *arg)
{
	unsigned int newtags;

	if (!selmon->sel)
		return;
	newtags = selmon->sel->tags ^ (arg->ui & TAGMASK);
	if (newtags) {
		selmon->sel->tags = newtags;
		focus(NULL);
		arrange(selmon);
	}
}

void
toggleview(const Arg *arg)
{
	unsigned int newtagset = selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK);

	if (newtagset) {
		takepreview();
		selmon->tagset[selmon->seltags] = newtagset;
		focus(NULL);
		arrange(selmon);
	}
}

void
unfocus(Client *c, int setfocus)
{
	if (!c)
		return;
	grabbuttons(c, 0);
	XSetWindowBorder(dpy, c->win, scheme[SchemeNorm][ColBorder].pixel);
	if (setfocus) {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
}

void
unmanage(Client *c, int destroyed)
{
	Monitor *m = c->mon;
	XWindowChanges wc;

	detach(c);
	detachstack(c);
	if (!destroyed) {
		wc.border_width = c->oldbw;
		XGrabServer(dpy); /* avoid race conditions */
		XSetErrorHandler(xerrordummy);
		XSelectInput(dpy, c->win, NoEventMask);
		XConfigureWindow(dpy, c->win, CWBorderWidth, &wc); /* restore border */
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		setclientstate(c, WithdrawnState);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
	free(c);
	focus(NULL);
	updateclientlist();
	arrange(m);
}

void
unmapnotify(XEvent *e)
{
	Client *c;
	XUnmapEvent *ev = &e->xunmap;

	if ((c = wintoclient(ev->window))) {
		if (ev->send_event)
			setclientstate(c, WithdrawnState);
		else
			unmanage(c, 0);
	}
}

void
updatebars(void)
{
	Monitor *m;
	XSetWindowAttributes wa = {
		.override_redirect = True,
		.background_pixel = 0,
		.border_pixel = 0,
		.colormap = cmap,
		.event_mask = ButtonPressMask|ExposureMask|PointerMotionMask|LeaveWindowMask
	};
	XSetWindowAttributes pa = {
		.override_redirect = True,
		.background_pixel = 0,
		.event_mask = 0
	};
	XClassHint ch = {"dwm", "dwm"};
	for (m = mons; m; m = m->next) {
		if (m->barwin)
			continue;
		m->barwin = XCreateWindow(dpy, root, m->wx + BARPAD, m->by, m->ww - 2 * BARPAD, bh, 0, depth,
				InputOutput, visual,
				CWOverrideRedirect|CWBackPixel|CWBorderPixel|CWColormap|CWEventMask, &wa);
		XDefineCursor(dpy, m->barwin, cursor[CurNormal]->cursor);
		XMapRaised(dpy, m->barwin);
		XSetClassHint(dpy, m->barwin, &ch);
		m->tagwin = XCreateWindow(dpy, root, m->wx, m->by + bh, 1, 1, 0, DefaultDepth(dpy, screen),
				CopyFromParent, DefaultVisual(dpy, screen),
				CWOverrideRedirect|CWBackPixel|CWEventMask, &pa);
		XSetClassHint(dpy, m->tagwin, &ch);
	}
}

void
updatebarpos(Monitor *m)
{
	m->wy = m->my;
	m->wh = m->mh;
	if (m->showbar) {
		m->wh -= bh + BARPAD;
		m->by = m->topbar ? m->wy + BARPAD : m->wy + m->wh;
		m->wy = m->topbar ? m->wy + bh + BARPAD : m->wy;
	} else
		m->by = -bh;
}

void
loadbarpos(void)
{
        FILE *f;
        char buf[8];
        char path[512];
        const char *home = getenv("HOME");
        if (!home)
                return;
        snprintf(path, sizeof(path), "%s/.cache/dwm-barpos", home);
        f = fopen(path, "r");
        if (!f)
                return;
        if (fgets(buf, sizeof(buf), f))
                sscanf(buf, "%d %d", &topbar, &floatbar);
        fclose(f);
}

void
savebarpos(void)
{
        FILE *f;
        char path[512];
        const char *home = getenv("HOME");
        if (!home)
                return;
        snprintf(path, sizeof(path), "%s/.cache/dwm-barpos", home);
        f = fopen(path, "w");
        if (!f)
                return;
        fprintf(f, "%d %d\n", topbar, floatbar);
        fclose(f);
}

void
loadtagicons(void)
{
	FILE *f;
	char path[512];
	const char *home = getenv("HOME");

	if (!home)
		return;
	snprintf(path, sizeof(path), "%s/.cache/dwm-tagicons", home);
	if (!(f = fopen(path, "r")))
		return;
	if (fscanf(f, "%d", &usetagicons) != 1)
		usetagicons = 0;
	fclose(f);
}

pid_t
winpid(Window w)
{
	Atom type;
	int format;
	unsigned long n, after;
	unsigned char *p = NULL;
	pid_t pid = 0;

	if (XGetWindowProperty(dpy, w, wmpidatom, 0, 1, False, XA_CARDINAL,
	    &type, &format, &n, &after, &p) == Success && p) {
		if (n == 1 && format == 32)
			pid = *(unsigned long *)p;
		XFree(p);
	}
	return pid;
}

static pid_t
parentpid(pid_t pid)
{
	char path[64], buf[512], *s;
	FILE *f;
	size_t n;
	int ppid = 0;

	snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
	if (!(f = fopen(path, "r")))
		return 0;
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';
	if ((s = strrchr(buf, ')')) && sscanf(s + 1, " %*c %d", &ppid) == 1)
		return ppid;
	return 0;
}

static unsigned int
launchof(pid_t pid)
{
	char path[64], *buf, *s;
	FILE *f;
	size_t n, size = 1 << 16;
	unsigned int id = 0;

	snprintf(path, sizeof(path), "/proc/%d/environ", (int)pid);
	if (!(f = fopen(path, "r")))
		return 0;
	buf = ecalloc(1, size + 1);
	n = fread(buf, 1, size, f);
	fclose(f);
	for (s = buf; s < buf + n; s += strlen(s) + 1)
		if (!strncmp(s, "NAVI_LAUNCH=", 12)) {
			id = strtoul(s + 12, NULL, 10);
			break;
		}
	free(buf);
	return id;
}

static unsigned int
freshlaunch(unsigned int after)
{
	unsigned int n, i;

	for (n = launchid - 1; n > after && n + LENGTH(launches) >= launchid; n--) {
		i = n % LENGTH(launches);
		if (launches[i].id != n || time(NULL) - launches[i].time > 30)
			break;
		if (!launches[i].used)
			return n;
	}
	return 0;
}

static int
haswindow(pid_t pid, Client *c)
{
	Monitor *m;
	Client *d;

	for (m = mons; m; m = m->next)
		for (d = m->clients; d; d = d->next)
			if (d != c && d->pid == pid)
				return 1;
	return 0;
}

int
isgame(Window w)
{
	XClassHint ch = { NULL, NULL };
	int r;

	if (!XGetClassHint(dpy, w, &ch))
		return 0;
	r = ch.res_class && !strncmp(ch.res_class, "steam_app_", 10);
	if (ch.res_class)
		XFree(ch.res_class);
	if (ch.res_name)
		XFree(ch.res_name);
	return r;
}

void
launchplace(Client *c)
{
	Monitor *m;
	Client *d;
	pid_t p = c->pid;
	unsigned int id, fresh, i;
	int depth;

	if (!p)
		return;
	id = launchof(p);
	if (haswindow(p, c)) {
		if ((fresh = freshlaunch(id)))
			id = fresh;
	} else {
		for (depth = 1, p = parentpid(p); p > 1 && depth < 8; depth++, p = parentpid(p)) {
			/* a program with several windows: use the focused one */
			if ((d = selmon->sel) && d->pid == p && !d->isscratch) {
				c->mon = d->mon;
				c->tags = d->tags;
				return;
			}
			for (m = mons; m; m = m->next)
				for (d = m->clients; d; d = d->next)
					if (d->pid == p && !d->isscratch) {
						c->mon = d->mon;
						c->tags = d->tags;
						return;
					}
		}
	}
	if (!id)
		return;
	i = id % LENGTH(launches);
	if (launches[i].id != id || time(NULL) - launches[i].time > 180)
		return;
	for (m = mons; m && m->num != launches[i].mon; m = m->next);
	if (!m)
		return;
	launches[i].used = 1;
	c->mon = m;
	c->tags = launches[i].tags & TAGMASK;
}

void
toggletagicons(const Arg *arg)
{
	FILE *f;
	char path[512];
	const char *home = getenv("HOME");

	usetagicons = !usetagicons;
	hidetagpreview(selmon);
	drawbars();
	if (!home)
		return;
	snprintf(path, sizeof(path), "%s/.cache/dwm-tagicons", home);
	if ((f = fopen(path, "w"))) {
		fprintf(f, "%d\n", usetagicons);
		fclose(f);
	}
}

int
tagshown(Monitor *m, unsigned int occ, unsigned int i)
{
	return usetagicons || occ & 1 << i || m->tagset[m->seltags] & 1 << i;
}

int
matchname(const char *s, const char *pat)
{
	size_t i;

	for (; *s; s++) {
		for (i = 0; pat[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)pat[i]); i++);
		if (!pat[i])
			return 1;
	}
	return 0;
}

int
iconskipped(const char *title)
{
	unsigned int i;

	for (i = 0; i < LENGTH(iconskip); i++)
		if (matchname(title, iconskip[i]))
			return 1;
	return 0;
}

void
togglebarpos(const Arg *arg)
{
        Monitor *m;
        topbar = !topbar;
        for (m = mons; m; m = m->next) {
                m->topbar = topbar;
                updatebarpos(m);
                resizebarwin(m);
        }
        savebarpos();
        arrange(NULL);
}

void
togglebarfloat(const Arg *arg)
{
	Monitor *m;

	floatbar = !floatbar;
	for (m = mons; m; m = m->next) {
		updatebarpos(m);
		resizebarwin(m);
	}
	savebarpos();
	arrange(NULL);
}

void
xinitvisual(void)
{
	XVisualInfo *infos;
	XRenderPictFormat *fmt;
	XVisualInfo tpl = { .screen = screen, .depth = 32, .class = TrueColor };
	long masks = VisualScreenMask|VisualDepthMask|VisualClassMask;
	int i, n;

	infos = XGetVisualInfo(dpy, masks, &tpl, &n);
	for (i = 0; i < n; i++) {
		fmt = XRenderFindVisualFormat(dpy, infos[i].visual);
		if (fmt && fmt->type == PictTypeDirect && fmt->direct.alphaMask) {
			visual = infos[i].visual;
			depth = infos[i].depth;
			cmap = XCreateColormap(dpy, root, visual, AllocNone);
			break;
		}
	}
	XFree(infos);
	if (!visual) {
		visual = DefaultVisual(dpy, screen);
		depth = DefaultDepth(dpy, screen);
		cmap = DefaultColormap(dpy, screen);
	}
}

void
resizebarwin(Monitor *m)
{
	XMoveResizeWindow(dpy, m->barwin, m->wx + BARPAD, m->by, m->ww - 2 * BARPAD, bh);
}


void
updateclientlist(void)
{
	Client *c;
	Monitor *m;

	XDeleteProperty(dpy, root, netatom[NetClientList]);
	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			XChangeProperty(dpy, root, netatom[NetClientList],
				XA_WINDOW, 32, PropModeAppend,
				(unsigned char *) &(c->win), 1);
}

int
updategeom(void)
{
	int dirty = 0;

#ifdef XINERAMA
	if (XineramaIsActive(dpy)) {
		int i, j, n, nn;
		Client *c;
		Monitor *m;
		XineramaScreenInfo *info = XineramaQueryScreens(dpy, &nn);
		XineramaScreenInfo *unique = NULL;

		for (n = 0, m = mons; m; m = m->next, n++);
		/* only consider unique geometries as separate screens */
		unique = ecalloc(nn, sizeof(XineramaScreenInfo));
		for (i = 0, j = 0; i < nn; i++)
			if (isuniquegeom(unique, j, &info[i]))
				memcpy(&unique[j++], &info[i], sizeof(XineramaScreenInfo));
		XFree(info);
		nn = j;

		/* new monitors if nn > n */
		for (i = n; i < nn; i++) {
			for (m = mons; m && m->next; m = m->next);
			if (m)
				m->next = createmon();
			else
				mons = createmon();
		}
		for (i = 0, m = mons; i < nn && m; m = m->next, i++)
			if (i >= n
			|| unique[i].x_org != m->mx || unique[i].y_org != m->my
			|| unique[i].width != m->mw || unique[i].height != m->mh)
			{
				dirty = 1;
				m->num = i;
				m->mx = m->wx = unique[i].x_org;
				m->my = m->wy = unique[i].y_org;
				m->mw = m->ww = unique[i].width;
				m->mh = m->wh = unique[i].height;
				updatebarpos(m);
			}
		/* removed monitors if n > nn */
		for (i = nn; i < n; i++) {
			for (m = mons; m && m->next; m = m->next);
			while ((c = m->clients)) {
				dirty = 1;
				m->clients = c->next;
				detachstack(c);
				c->mon = mons;
				attach(c);
				attachstack(c);
			}
			if (m == selmon)
				selmon = mons;
			cleanupmon(m);
		}
		free(unique);
	} else
#endif /* XINERAMA */
	{ /* default monitor setup */
		if (!mons)
			mons = createmon();
		if (mons->mw != sw || mons->mh != sh) {
			dirty = 1;
			mons->mw = mons->ww = sw;
			mons->mh = mons->wh = sh;
			updatebarpos(mons);
		}
	}
	if (dirty) {
		selmon = mons;
		selmon = wintomon(root);
	}
	return dirty;
}

void
updatenumlockmask(void)
{
	unsigned int i, j;
	XModifierKeymap *modmap;

	numlockmask = 0;
	modmap = XGetModifierMapping(dpy);
	for (i = 0; i < 8; i++)
		for (j = 0; j < modmap->max_keypermod; j++)
			if (modmap->modifiermap[i * modmap->max_keypermod + j]
				== XKeysymToKeycode(dpy, XK_Num_Lock))
				numlockmask = (1 << i);
	XFreeModifiermap(modmap);
}

void
updatesizehints(Client *c)
{
	long msize;
	XSizeHints size;

	if (!XGetWMNormalHints(dpy, c->win, &size, &msize))
		/* size is uninitialized, ensure that size.flags aren't used */
		size.flags = PSize;
	if (size.flags & PBaseSize) {
		c->basew = size.base_width;
		c->baseh = size.base_height;
	} else if (size.flags & PMinSize) {
		c->basew = size.min_width;
		c->baseh = size.min_height;
	} else
		c->basew = c->baseh = 0;
	if (size.flags & PResizeInc) {
		c->incw = size.width_inc;
		c->inch = size.height_inc;
	} else
		c->incw = c->inch = 0;
	if (size.flags & PMaxSize) {
		c->maxw = size.max_width;
		c->maxh = size.max_height;
	} else
		c->maxw = c->maxh = 0;
	if (size.flags & PMinSize) {
		c->minw = size.min_width;
		c->minh = size.min_height;
	} else if (size.flags & PBaseSize) {
		c->minw = size.base_width;
		c->minh = size.base_height;
	} else
		c->minw = c->minh = 0;
	if (size.flags & PAspect) {
		c->mina = (float)size.min_aspect.y / size.min_aspect.x;
		c->maxa = (float)size.max_aspect.x / size.max_aspect.y;
	} else
		c->maxa = c->mina = 0.0;
	c->isfixed = (c->maxw && c->maxh && c->maxw == c->minw && c->maxh == c->minh);
	c->hintsvalid = 1;
}

void
loadxrdb(void)
{
	Atom type;
	int fmt, j;
	unsigned long n, after;
	unsigned char *p = NULL;
	char name[64], *rtype;
	unsigned int i;
	XrmDatabase db;
	XrmValue v;

	if (XGetWindowProperty(dpy, root, XA_RESOURCE_MANAGER, 0, 1 << 20, False,
	    XA_STRING, &type, &fmt, &n, &after, &p) != Success || !p)
		return;
	if ((db = XrmGetStringDatabase((char *)p))) {
		for (i = 0; i < LENGTH(xrdbcolors); i++) {
			snprintf(name, sizeof name, "dwm.%s", xrdbcolors[i].name);
			if (!XrmGetResource(db, name, name, &rtype, &v) || !v.addr
			    || v.addr[0] != '#' || strlen(v.addr) != 7)
				continue;
			for (j = 1; j < 7 && isxdigit((unsigned char)v.addr[j]); j++);
			if (j == 7)
				memcpy(xrdbcolors[i].dst, v.addr, 8);
		}
		XrmDestroyDatabase(db);
	}
	XFree(p);
}

void
reloadcolors(void)
{
	Clr **old = scheme;
	Monitor *m;
	Client *c;
	int i;

	loadxrdb();
	scheme = ecalloc(LENGTH(colors) + 1, sizeof(Clr *));
	scheme[LENGTH(colors)] = drw_scm_create(drw, (const char **)colors[0], alphas[0], 3);
	for (i = 0; i < LENGTH(colors); i++)
		scheme[i] = drw_scm_create(drw, (const char **)colors[i], alphas[i], 3);
	for (i = 0; i < LENGTH(colors) + 1; i++)
		drw_scm_free(drw, old[i], 3);
	free(old);
	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			XSetWindowBorder(dpy, c->win,
				scheme[c == selmon->sel ? SchemeSel : SchemeNorm][ColBorder].pixel);
	drawbars();
}

void
updatestatus(void)
{
	if (!gettextprop(root, XA_WM_NAME, stext, sizeof(stext))) {
		strcpy(stext, "dwm-"VERSION);
		statusw = TEXTW(stext) - lrpad + 2;
	} else {
		char *text, *s, ch;

		statusw  = 0;
		for (text = s = stext; *s; s++) {
			if ((unsigned char)(*s) < ' ') {
				ch = *s;
				*s = '\0';
				statusw += statustextw(text);
				*s = ch;
				text = s + 1;
			}
		}
		statusw += statustextw(text);

	}
	Monitor *m;
	for (m = mons; m; m = m->next)
		drawbar(m);
}

void
updatetitle(Client *c)
{
	if (!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
		gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
	if (c->name[0] == '\0') /* hack to mark broken clients */
		strcpy(c->name, broken);
}

int
checkfullscreenatom(Client *c)
{
	Atom actual;
	int format;
	unsigned long n, extra;
	unsigned char *data = NULL;
	int result = 0;

	if (XGetWindowProperty(dpy, c->win, netatom[NetWMState], 0L, LONG_MAX, False,
	    XA_ATOM, &actual, &format, &n, &extra, &data) == Success && data) {
		Atom *atoms = (Atom *)data;
		for (unsigned long i = 0; i < n; i++) {
			if (atoms[i] == netatom[NetWMFullscreen]) {
				result = 1;
				break;
			}
		}
		XFree(data);
	}
	return result;
}

void
updatewindowtype(Client *c)
{
	Atom wtype = getatomprop(c, netatom[NetWMWindowType]);

	if (checkfullscreenatom(c))
		setfullscreen(c, 1);
	if (wtype == netatom[NetWMWindowTypeDialog])
		c->isfloating = 1;
}


void
updatewmhints(Client *c)
{
	XWMHints *wmh;

	if ((wmh = XGetWMHints(dpy, c->win))) {
		if (c == selmon->sel && wmh->flags & XUrgencyHint) {
			wmh->flags &= ~XUrgencyHint;
			XSetWMHints(dpy, c->win, wmh);
		} else
			c->isurgent = (wmh->flags & XUrgencyHint) ? 1 : 0;
		if (wmh->flags & InputHint)
			c->neverfocus = !wmh->input;
		else
			c->neverfocus = 0;
		XFree(wmh);
	}
}

void
hidetagpreview(Monitor *m)
{
	if (m->previewtag < 0)
		return;
	XUnmapWindow(dpy, m->tagwin);
	m->previewtag = -1;
	previewhidden = 1;
}

void
leavenotify(XEvent *e)
{
	Monitor *m;

	for (m = mons; m; m = m->next)
		if (e->xcrossing.window == m->barwin)
			hidetagpreview(m);
}

int
tagatx(Monitor *m, int x)
{
	unsigned int i, occ = 0, tx = 0;
	Client *c;

	for (c = m->clients; c; c = c->next)
		occ |= c->tags;
	for (i = 0; i < LENGTH(tags); i++) {
		if (!tagshown(m, occ, i))
			continue;
		tx += TEXTW(TAGNAME(i));
		if (x < (int)tx)
			return i;
	}
	return -1;
}

void
showtagpreview(Monitor *m, int i)
{
	unsigned int j, x = 0, occ = 0;
	int w, h, y;
	Client *c;

	if (!m->tagmap[i] || m->tagset[m->seltags] & 1 << i) {
		hidetagpreview(m);
		return;
	}
	for (c = m->clients; c; c = c->next)
		occ |= c->tags;
	for (j = 0; j < (unsigned int)i; j++)
		if (tagshown(m, occ, j))
			x += TEXTW(TAGNAME(j));
	w = (previewbar ? m->mw : m->ww) / scalepreview;
	h = (previewbar ? m->mh : m->wh) / scalepreview;
	y = m->topbar ? m->by + bh : m->by - h;
	x += m->mx + BARPAD;
	if (x + w > m->mx + m->mw)
		x = m->mx + m->mw - w;
	XSetWindowBackgroundPixmap(dpy, m->tagwin, m->tagmap[i]);
	XMoveResizeWindow(dpy, m->tagwin, x, y, w, h);
	XClearWindow(dpy, m->tagwin);
	XMapRaised(dpy, m->tagwin);
	m->previewtag = i;
}

void
takepreview(void)
{
	Monitor *m = selmon;
	Client *c;
	Imlib_Image image;
	struct timespec settle = { 0, 100000000 };
	unsigned int i, occ = 0;
	int x, y, w, h, pw, ph;

	hidetagpreview(m);
	XSync(dpy, False);
	if (previewhidden) {
		nanosleep(&settle, NULL);
		previewhidden = 0;
	}
	for (c = m->clients; c; c = c->next)
		occ |= c->tags;
	if (previewbar) {
		x = m->mx; y = m->my; w = m->mw; h = m->mh;
	} else {
		x = m->wx; y = m->wy; w = m->ww; h = m->wh;
	}
	pw = w / scalepreview;
	ph = h / scalepreview;
	if (pw < 1 || ph < 1)
		return;
	for (i = 0; i < LENGTH(tags); i++) {
		if (!(m->tagset[m->seltags] & occ & 1 << i))
			continue;
		if (m->tagmap[i]) {
			XFreePixmap(dpy, m->tagmap[i]);
			m->tagmap[i] = 0;
		}
		imlib_context_set_display(dpy);
		imlib_context_set_visual(DefaultVisual(dpy, screen));
		imlib_context_set_colormap(DefaultColormap(dpy, screen));
		imlib_context_set_drawable(root);
		if (!(image = imlib_create_image_from_drawable(0, x, y, w, h, 1)))
			continue;
		imlib_context_set_image(image);
		imlib_context_set_anti_alias(1);
		m->tagmap[i] = XCreatePixmap(dpy, root, pw, ph, DefaultDepth(dpy, screen));
		imlib_context_set_drawable(m->tagmap[i]);
		imlib_render_image_part_on_drawable_at_size(0, 0, w, h, 0, 0, pw, ph);
		imlib_free_image();
	}
}

void
shiftview(const Arg *arg)
{
	unsigned int cur = selmon->tagset[selmon->seltags];
	int i, n = LENGTH(tags);

	for (i = 0; i < n && !(cur & 1 << i); i++);
	if (i == n)
		i = 0;
	view(&(Arg){ .ui = 1 << ((i + arg->i + n) % n) });
}

void
view(const Arg *arg)
{
	if ((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
		return;
	takepreview();
	selmon->seltags ^= 1; /* toggle sel tagset */
	if (arg->ui & TAGMASK)
		selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
	focus(NULL);
	arrange(selmon);
}

Client *
wintoclient(Window w)
{
	Client *c;
	Monitor *m;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->win == w)
				return c;
	return NULL;
}

Monitor *
wintomon(Window w)
{
	int x, y;
	Client *c;
	Monitor *m;

	if (w == root && getrootptr(&x, &y))
		return recttomon(x, y, 1, 1);
	for (m = mons; m; m = m->next)
		if (w == m->barwin)
			return m;
	if ((c = wintoclient(w)))
		return c->mon;
	return selmon;
}

/* There's no way to check accesses to destroyed windows, thus those cases are
 * ignored (especially on UnmapNotify's). Other types of errors call Xlibs
 * default error handler, which may call exit. */
int
xerror(Display *dpy, XErrorEvent *ee)
{
	if (ee->error_code == BadWindow
	|| (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch)
	|| (ee->request_code == X_PolyText8 && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolyFillRectangle && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolySegment && ee->error_code == BadDrawable)
	|| (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch)
	|| (ee->request_code == X_GrabButton && ee->error_code == BadAccess)
	|| (ee->request_code == X_GrabKey && ee->error_code == BadAccess)
	|| (ee->request_code == X_CopyArea && ee->error_code == BadDrawable))
		return 0;
	fprintf(stderr, "dwm: fatal error: request code=%d, error code=%d\n",
		ee->request_code, ee->error_code);
	return xerrorxlib(dpy, ee); /* may call exit */
}

int
xerrordummy(Display *dpy, XErrorEvent *ee)
{
	return 0;
}

/* Startup Error handler to check if another window manager
 * is already running. */
int
xerrorstart(Display *dpy, XErrorEvent *ee)
{
	die("dwm: another window manager is already running");
	return -1;
}

void
zoom(const Arg *arg)
{
	Client *c = selmon->sel;

	if (!selmon->lt[selmon->sellt]->arrange || !c || c->isfloating)
		return;
	if (c == nexttiled(selmon->clients) && !(c = nexttiled(c->next)))
		return;
	pop(c);
}

int
main(int argc, char *argv[])
{
	if (argc == 2 && !strcmp("-v", argv[1]))
		die("dwm-"VERSION);
	else if (argc != 1)
		die("usage: dwm [-v]");
	if (!setlocale(LC_CTYPE, "") || !XSupportsLocale())
		fputs("warning: no locale support\n", stderr);
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm: cannot open display");
	checkotherwm();
	loadbarpos();
	loadtagicons();
	setup();
#ifdef __OpenBSD__
	if (pledge("stdio rpath proc exec", NULL) == -1)
		die("pledge");
#endif /* __OpenBSD__ */
	scan();
	run();
	cleanup();
	XCloseDisplay(dpy);
	return EXIT_SUCCESS;
}

void
togglefullscr(const Arg *arg)
{
	if (selmon->sel)
		setfullscreen(selmon->sel, !selmon->sel->isfullscreen);
}
