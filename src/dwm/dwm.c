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
#include <poll.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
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
#include <X11/Xcursor/Xcursor.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xfixes.h>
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
#define BARPAD                  (floatbar ? bargap : 0)
#define OPAQUE                  0xffU
#define MENUPATH                "/usr/local/lib/navi"

/* enums */
enum { CurNormal, CurResize, CurMove, CurLast }; /* cursor */
enum { SchemeNorm, SchemeSel, SchemeLt }; /* color schemes */
enum { NetSupported, NetWMName, NetWMState, NetWMCheck,
       NetWMFullscreen, NetActiveWindow, NetWMWindowType,
       NetWMWindowTypeDialog, NetClientList, NetLast }; /* EWMH atoms */
enum { TagNumbers, TagIcons, TagDots, TagHollow, TagStretched, TagRoman, TagNumberIcon };
enum { MarkBlock, MarkRounded, MarkOutline, MarkUnder, MarkTop, MarkColor, MarkArrow };
enum { PlaceLeft, PlaceMiddle, PlaceRight, PlaceOff };
enum { OpenWithIcons, OpenAlways, OpenNever };
enum { SpaceFilled, SpaceGone, SpaceShort };
enum { LightInstant, LightSlide, LightFade, LightStretch };
enum { TagBack = 1, TagText = 2 };
enum { AlertOff, AlertTag, AlertWindow, AlertBoth };
enum { RightDefault, RightDots, RightLines, RightSpaces, RightBoxes, RightArrows };
enum { SigTitle = 0, SigDivider = 31 };
enum { MotionNormal, MotionNone, MotionShow, MotionNext, MotionPrev, MotionHide, MotionHideNext, MotionHidePrev, MotionWait, MotionOpen, MotionRoom };
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMChangeState, WMLast }; /* default atoms */
enum { ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle,
       ClkClientWin, ClkRootWin, ClkLast }; /* clicks */

#define CONTROLS "\001\002\003\004\005\006\007\010\011\012\013\014\015\016\017" \
	"\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037"

typedef struct {
	char *text;
	int sig, x, w;
} Segment;

typedef struct {
	char text[4096];
	Segment seg[64];
	int n, w, style, cut, cutx;
} Side;

typedef struct {
	int tags, tagw, lt, ltw;
	int left, middle, midw, right, title, titlew, full, inside;
} Spots;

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
	int shown, motion, waiting;
	long long due, alerted;
	Damage damage;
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
	int bx, by, bw;       /* bar geometry */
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
	XRectangle shape[5];
	int shapes;
	unsigned int lit;
	int litx, litw, fromx, fromw, sliding;
	int parts[32], from[32];
	double progress, lead, trail;
	long long litstart, litframe, closing;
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
static int closedue(int left);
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
static void drawmark(int x, int w, int part);
static void drawtag(Monitor *m, unsigned int i, int x, int w, int after, int occupied, int urgent, int part, int draw);
static void blendcolor(Clr *dst, Clr *a, Clr *b, int part);
static double ease(double t);
static int nextframe(int left);
static int tagpart(Monitor *m, unsigned int i);
static int stretch(Monitor *m, unsigned int i);
static void updatelight(Monitor *m);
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
static void menupath(void);
static int procs(const char *name, int sig, const char *env);
static void killclient(const Arg *arg);
static void manage(Window w, XWindowAttributes *wa);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void monocle(Monitor *m);
static void dwindle(Monitor *m);
static void spiral(Monitor *m);
static int ltshift(void);
static int ltwidth(Monitor *m);
static void drawlticon(Monitor *m, int x, int icon);
static void motionnotify(XEvent *e);
static void showtagpreview(Monitor *m, int i);
static void takepreview(void);
static int tagatx(Monitor *m, int x);
static void movemouse(const Arg *arg);
static void movestack(const Arg *arg);
static void damagenotify(XEvent *e);
static int hold(Client *c);
static void dropdamage(Client *c);
static long long msec(void);
static void release(Client *c);
static int releasedue(void);
static Spots barspots(Monitor *m);
static void mixcolor(Clr *dst, Clr *a, Clr *b, int part);
static int brightness(Clr *c);
static Clr *readable(Clr *back);
static double contrast(Clr *text, Clr *back);
static void legible(Clr *text, Clr *back);
static void drawside(int place, int x0, int titlew);
static int titleinside(int place);
static void settitle(Spots *at, int place, int group, int tw);
static int sidewidth(Spots *at, int place);
static void addsegment(int place, Segment *g, Segment *divider, int *used);
static int hasdot(Segment *g);
static void dropdot(Segment *g);
static void splitside(int place);
static int placeof(int sig);
static int sidesig(int place, int x, int titlew);
static void shapebar(Monitor *m, Spots *at);
static void statustext(int x, int w, int bh, const char *text);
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
static void setmotion(Client *c, int motion);
static void settle(Monitor *m, int wait);
static void setup(void);
static void seturgent(Client *c, int urg);
static void setalert(Client *c, int urg);
static int taghop(Monitor *m, unsigned int i);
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
static void tagback(Monitor *m, unsigned int i, int urgent, int part, Clr *back);
static int tagdot(void);
static int taglook(void);
static const char *tagname(unsigned int i);
static int tagshown(Monitor *m, unsigned int occ, unsigned int i);
static int tagtip(void);
static int tagwidth(Monitor *m, unsigned int i);
static void toggletagicons(const Arg *arg);
static void togglebarpos(const Arg *arg);
static void togglebarfloat(const Arg *arg);
static void resizebarwin(Monitor *m);
static void setround(Window w, long round);
static void xinitvisual(void);
static void updatebars(void);
static void updateclientlist(void);
static int updategeom(void);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void loadxrdb(void);
static void loadfonts(void);
static void resizebars(void);
static void resizeborders(void);
static void stacktiled(Monitor *m);
static int resourcenumber(XrmDatabase db, const char *name, int fallback, int min, int max);
static int resourcechoice(XrmDatabase db, const char *name, const char **choices, int n);
static void reloadcolors(void);
static void reloadcursors(void);
static void watchpointer(void);
static int idlepointer(int left);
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
static char stext[4096];
static Side sides[3];
static Clr *statusflat;
static int barright = RightDefault;
static const char *rights[] = { "default", "dots", "lines", "spaces", "colored-boxes", "arrows" };
static const char *separators[] = { "", " · ", " | ", "  ", "", "" };
static unsigned int hiddensigs, leftsigs = 1, middlesigs;
static int glow, light, lighttime = 300;
static double easing[4] = { 0.35, 0, 0.25, 1 };
static int alerts, lift;
static const char *alertnames[] = { "off", "tag", "window", "both" };
static const char *lights[] = { "instant", "slide", "fade", "stretch" };
static int order[64], orders;
static int barspace, layouticon = 1, tagplace = PlaceLeft;
static int opentags = OpenWithIcons;
static const char *opens[] = { "with-icons", "always", "never" };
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
static char cursorkey[160], cursortheme[64];
static int cursorsize, hidecursor, hidden;
static long long moved;
static Cur *cursor[CurLast];
static Clr **scheme;
static Display *dpy;
static Drw *drw;
static Monitor *mons, *selmon;
static Window root, wmcheckwin;
static int previewhidden = 0;
static int viewmotion = MotionShow;
static Client *arriving = NULL, *measured = NULL;
static int damagebase, animated, closetime, leavetime, moving;
static Client *dragged;
static unsigned int peekkey = 0;
static int usetagicons = 0;
static XGlyphInfo iconref;
static int iconh, icong;
static XftFont *iconfont;
static char barfont[128];
static Fnt *basefont;
static int gaps, border, bargap, barsize = 100, bartext = 100;
static const char *spaces[] = { "filled", "gone", "short" };
static const char *places[] = { "left", "middle", "right", "hidden" };
static const char *layouticons[] = { "off", "on" };
static int tagstyle = TagNumbers, tagmark = MarkBlock;
static const char *tagstyles[] = { "numbers", "icons", "dots", "filled-and-hollow-dots", "stretched-dot", "roman-numerals", "number-and-icon" };
static const char *tagmarks[] = { "block", "rounded", "outline", "line-under", "line-on-top", "color-only", "arrows" };
static const char *romans[] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX" };
static Atom wmpidatom, motionatom, roundatom, focusatom, alertatom, attentionatom, compositoratom;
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
	if ((opentags == OpenAlways || (opentags == OpenWithIcons && usetagicons)) && !iconskipped(c->name))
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
	if (m) {
		m->closing = 0;
		showhide(m->stack);
	} else for (m = mons; m; m = m->next) {
		m->closing = 0;
		showhide(m->stack);
	}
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
	unsigned int i, click;
	Arg arg = {0};
	Client *c;
	Monitor *m;
	XButtonPressedEvent *ev = &e->xbutton;

	click = ClkRootWin;
	/* focus monitor if necessary */
	if ((m = wintomon(ev->window)) && m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	if (ev->window == selmon->barwin) {
		Spots at = barspots(selmon);
		hidetagpreview(selmon);
		if ((int)(i = tagatx(selmon, ev->x)) >= 0) {
			click = ClkTagBar;
			arg.ui = 1 << i;
		} else if (layouticon && ev->x >= at.lt && ev->x < at.lt + at.ltw)
                        click = ClkLtSymbol;
                else if (at.titlew && ev->x >= at.title && ev->x < at.title + at.titlew)
                        click = ClkWinTitle;
                else if (ev->x >= at.left && ev->x < at.left + sidewidth(&at, PlaceLeft)) {
                        click = ClkStatusText;
                        statussig = sidesig(PlaceLeft, ev->x - at.left, at.inside == PlaceLeft ? at.titlew : 0);
                } else if (at.midw && ev->x >= at.middle && ev->x < at.middle + sidewidth(&at, PlaceMiddle)) {
                        click = ClkStatusText;
                        statussig = sidesig(PlaceMiddle, ev->x - at.middle, at.inside == PlaceMiddle ? at.titlew : 0);
                } else if (ev->x > at.right) {
                        click = ClkStatusText;
                        statussig = sidesig(PlaceRight, ev->x - at.right, at.inside == PlaceRight ? at.titlew : 0);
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
	int ax = m->wx + gaps, ay = m->wy + gaps, aw = m->ww - gaps, ah = m->wh - gaps;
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
			resize(c, ax + mx, ay + my, mw - gaps - 2 * c->bw, h - gaps - 2 * c->bw, 0);
			my += HEIGHT(c) + gaps;
		} else if ((i - m->nmaster) % 2) {
			h = (ah - ety) / ((1 + n - i) / 2);
			resize(c, ax, ay + ety, tw - gaps - 2 * c->bw, h - gaps - 2 * c->bw, 0);
			ety += HEIGHT(c) + gaps;
		} else {
			h = (ah - oty) / ((1 + n - i) / 2);
			resize(c, ax + mx + mw, ay + oty, tw - gaps - 2 * c->bw, h - gaps - 2 * c->bw, 0);
			oty += HEIGHT(c) + gaps;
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

int
closedue(int left)
{
	Monitor *m;
	int wait;

	for (m = mons; m; m = m->next) {
		if (!m->closing)
			continue;
		if ((wait = m->closing - msec()) <= 0)
			arrange(m);
		else
			left = left < 0 ? wait : MIN(left, wait);
	}
	return left;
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
		if (alerts && c != selmon->sel && ((Atom)cme->data.l[1] == attentionatom || (Atom)cme->data.l[2] == attentionatom)) {
			seturgent(c, cme->data.l[0] == 1 || (cme->data.l[0] == 2 && !c->isurgent));
			drawbar(c->mon);
		}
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
				XMoveResizeWindow(dpy, c->win, c->x + (c->waiting ? 2 * sw : 0), c->y, c->w, c->h);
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

void
statustext(int x, int w, int bh, const char *text)
{
	int inset = MAX(bh / 7, 2);

	if (barright == RightBoxes && !statusflat && drw->scheme[ColBg].pixel != scheme[SchemeNorm][ColBg].pixel && w > 0) {
		legible(&drw->scheme[ColFg], &drw->scheme[ColBg]);
		XSetForeground(dpy, drw->gc, scheme[SchemeNorm][ColBg].pixel);
		XFillRectangle(dpy, drw->drawable, drw->gc, x, 0, w, bh);
		XSetForeground(dpy, drw->gc, drw->scheme[ColBg].pixel);
		XFillRectangle(dpy, drw->drawable, drw->gc, x, inset, w, bh - 2 * inset);
		drw->overlay = 1;
	}
	drw_text(drw, x, 0, w, bh, 0, text, 0);
	drw->overlay = 0;
}

int
statusdrawtext(int x, int bh, char *stext)
{
        int i, w;
        Clr *base = statusflat ? statusflat : scheme[SchemeNorm], ignored;
        short isCode = 0;
        char *text, *p;
        int len = strlen(stext) + 1;

        if (!(text = (char*) malloc(sizeof(char)*len)))
                die("malloc");
        p = text;
        memcpy(text, stext, len);

        drw->scheme[ColFg] = base[ColFg];
        drw->scheme[ColBg] = base[ColBg];

        i = -1;
        while (text[++i]) {
                if (text[i] == '^' && !isCode) {
                        isCode = 1;

                        text[i] = '\0';
                        w = TEXTW(text) - lrpad;
                        statustext(x, w, bh, text);

                        x += w;

                        if (!strchr(text + i + 1, '^'))
                                break;
                        while (text[++i] != '^') {
                                if (text[i] == 'c') {
                                        i += statuscolor(statusflat ? &ignored : &drw->scheme[ColFg], text + i + 1);
                                } else if (text[i] == 'b') {
                                        i += statuscolor(statusflat ? &ignored : &drw->scheme[ColBg], text + i + 1);
                                } else if (text[i] == 'd') {
                                        drw->scheme[ColFg] = base[ColFg];
                                        drw->scheme[ColBg] = base[ColBg];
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
                statustext(x, w, bh, text);
                x += w;
        }

        free(p);
        return x;
}

void
drawbar(Monitor *m)
{
	int x, w, tx;
	int boxs = basefont->h / 9;
	int boxw = basefont->h / 6 + 2;
	unsigned int i, occ = 0, urg = 0;
	Client *c;
	Spots at;
	Clr back, last, edge;
	int part, lastpart = 0, faint, over, right, end, litx = 0, litw = 0;

	if (!m->showbar) {
		m->lit = m->litstart = 0;
		return;
	}

	updatelight(m);
	at = barspots(m);
	if (at.full != m->bw)
		resizebarwin(m);
	drw_setscheme(drw, scheme[SchemeNorm]);
	drw_rect(drw, 0, 0, at.full, bh, 1, 1);
	drawside(PlaceRight, at.right, at.inside == PlaceRight ? at.titlew : 0);

	for (c = m->clients; c; c = c->next) {
		occ |= c->tags;
		if (c->isurgent)
			urg |= c->tags;
	}
	for (i = x = 0; i < LENGTH(tags) && at.tagw; i++) {
		if (!tagshown(m, occ, i))
			continue;
		w = tagwidth(m, i);
		if (m->tagset[m->seltags] == 1u << i) {
			litx = x;
			litw = w + (taglook() == TagStretched ? 2 * tagdot() - stretch(m, i) : 0);
		}
		x += w;
	}
	if (!litw)
		m->sliding = 0;
	if (m->sliding) {
		x = m->fromx - m->bx - at.tags;
		right = litx > x;
		w = MIN(litw, m->fromw);
		end = x + m->fromw + (litx + litw - x - m->fromw) * (right ? m->lead : m->trail);
		litx = x + (litx - x) * (right ? m->trail : m->lead);
		if (end - litx < w && right)
			litx = end - w;
		litw = MIN(MAX(end - litx, w), at.tagw);
		litx = MAX(MIN(litx, at.tagw - litw), 0);
	}
	m->litx = m->bx + at.tags + litx;
	m->litw = litw;
	x = at.tags;
	for (i = 0; i < LENGTH(tags) && at.tagw; i++) {
		if (!tagshown(m, occ, i))
			continue;
		w = tagwidth(m, i);
		part = m->sliding ? 0 : tagpart(m, i);
		lift = taghop(m, i);
		drawtag(m, i, x, w, x > at.tags, occ & 1 << i, urg & 1 << i, part, m->sliding ? TagBack : TagBack|TagText);
		if (!m->sliding && usetagicons && tagmark == MarkBlock && occ & 1 << i)
			drw_rect(drw, x + boxs, boxs, boxw, boxw,
				m == selmon && selmon->sel && selmon->sel->tags & 1 << i,
				urg & 1 << i);
		if (tagmark == MarkArrow) {
			tagback(m, i, urg & 1 << i, part, &back);
			faint = MAX(part, lastpart);
			if (x > at.tags && (back.pixel == last.pixel || (faint > 0 && faint < 100))) {
				mixcolor(&edge, &back, readable(&back), 40 * (100 - (faint < 100 ? faint : 0)) / 100);
				drw_arrow(drw, x, 0, bh / 2, bh, 1, &edge);
				drw_arrow(drw, x - MAX(bh / 16, 1), 0, bh / 2, bh, 1, &last);
			} else if (x > at.tags)
				drw_arrow(drw, x, 0, bh / 2, bh, 1, &last);
			last = back;
			lastpart = part;
		}
		x += w;
	}
	w = at.ltw;
	drw_setscheme(drw, scheme[SchemeLt]);
	if (!layouticon)
		drw_rect(drw, x, 0, w, bh, 1, 1);
	else if (m->lt[m->sellt]->icon) {
		drw_rect(drw, x, 0, w, bh, 1, 1);
		drawlticon(m, x + lrpad / 2 + ltshift(), m->lt[m->sellt]->icon);
	} else
		drw_text(drw, x, 0, w, bh, lrpad / 2 + ltshift(), m->ltsymbol, 0);
	if (tagmark == MarkArrow && at.tagw)
		drw_arrow(drw, x, 0, bh / 2, bh, 1, &last);
	if (m->sliding) {
		if (tagmark != MarkColor)
			drawmark(at.tags + litx, litw, 100);
		if (tagmark == MarkArrow) {
			mixcolor(&back, &scheme[SchemeNorm][ColBg], &scheme[SchemeSel][ColBg], 30);
			drw_arrow(drw, at.tags + litx, 0, MIN(litx, bh / 2), bh, 1, &back);
			drw_arrow(drw, at.tags + litx + litw, 0, bh / 2, bh, 1, &scheme[SchemeSel][ColBg]);
		}
		for (i = x = 0; i < LENGTH(tags); i++) {
			if (!tagshown(m, occ, i))
				continue;
			w = tagwidth(m, i);
			over = MAX(MIN(x + w, litx + litw) - MAX(x, litx), 0);
			if (tagmark != MarkColor || x + (w - tagdot()) / 2 < litx + lrpad / 2 - 1 || x + (w + tagdot()) / 2 > litx + litw - lrpad / 2 + 1)
				drawtag(m, i, at.tags + x, w, x > 0, occ & 1 << i, urg & 1 << i, tagmark == MarkColor ? 0 : 100 * over / w, TagText);
			if (usetagicons && tagmark == MarkBlock && occ & 1 << i)
				drw_rect(drw, at.tags + x + boxs, boxs, boxw, boxw,
					m == selmon && selmon->sel && selmon->sel->tags & 1 << i,
					urg & 1 << i);
			x += w;
		}
		if (tagmark == MarkColor)
			drw_round(drw, at.tags + litx + lrpad / 2, (bh - tagdot()) / 2, litw - lrpad, tagdot(), 0, &scheme[SchemeLt][ColFg]);
	}

	drawside(PlaceLeft, at.left, at.inside == PlaceLeft ? at.titlew : 0);
	if (at.midw)
		drawside(PlaceMiddle, at.middle, at.inside == PlaceMiddle ? at.titlew : 0);
	if (at.titlew) {
		tx = lrpad / 2;
		if (placeof(SigTitle) == PlaceRight)
			tx = MAX(tx, at.titlew - (int)TEXTW(m->sel->name) + lrpad / 2);
		drw_setscheme(drw, scheme[SchemeNorm]);
		drw_text(drw, at.title, 0, at.titlew, bh, tx, m->sel->name, 0);
		if (m->sel->isfloating)
			drw_rect(drw, at.title + boxs, boxs, boxw, boxw, m->sel->isfixed, 0);
	}
	shapebar(m, &at);
	drw_map(drw, m->barwin, 0, 0, at.full, bh);
}

void
drawmark(int x, int w, int part)
{
	int line = MAX(basefont->h / 6, 2), gap = MAX(bh / 10, 2);
	int full = tagmark <= MarkRounded || tagmark == MarkArrow;
	Clr clr;

	blendcolor(&clr, &scheme[SchemeNorm][ColBg], full ? &scheme[SchemeSel][ColBg] : &scheme[SchemeLt][ColFg], part);
	if (tagmark == MarkRounded || tagmark == MarkOutline)
		drw_round(drw, x + gap / 2, gap, w - gap, bh - 2 * gap, tagmark == MarkOutline ? MAX(basefont->h / 8, 1) : 0, &clr);
	else if (tagmark != MarkColor) {
		XSetForeground(dpy, drw->gc, clr.pixel);
		XFillRectangle(dpy, drw->drawable, drw->gc, x, tagmark == MarkUnder ? bh - line : 0, w, full ? bh : line);
	}
}

void
drawtag(Monitor *m, unsigned int i, int x, int w, int after, int occupied, int urgent, int part, int draw)
{
	int look = taglook(), sel = m->tagset[m->seltags] & 1 << i, gap = MAX(bh / 10, 2), d, line, wide;
	int soft = tagmark == MarkRounded || tagmark == MarkOutline;
	static Clr pair[3];
	Clr back, text, *lit;

	tagback(m, i, urgent, tagmark == MarkArrow ? part : 0, &back);
	if (draw & TagBack) {
		XSetForeground(dpy, drw->gc, urgent && soft ? scheme[SchemeNorm][ColBg].pixel : back.pixel);
		XFillRectangle(dpy, drw->drawable, drw->gc, x, 0, w, bh);
		if (urgent && soft)
			drw_round(drw, x + gap / 2, gap, w - gap, bh - 2 * gap, 0, &back);
		else if (!urgent && part && tagmark != MarkArrow)
			drawmark(x, w, part);
	}
	if (!(draw & TagText))
		return;

	tagback(m, i, urgent, 0, &back);
	if (urgent)
		text = scheme[sel ? SchemeSel : SchemeNorm][ColBg];
	else {
		text = scheme[SchemeNorm][ColFg];
		if (tagmark == MarkArrow)
			legible(&text, &back);
		if (usetagicons && tagmark != MarkBlock && !occupied)
			mixcolor(&text, &text, &back, 60);
		if (tagmark <= MarkRounded || tagmark == MarkArrow)
			lit = &scheme[SchemeSel][ColFg];
		else if (tagmark == MarkColor || look == TagHollow || look == TagStretched)
			lit = &scheme[SchemeLt][ColFg];
		else
			lit = &scheme[SchemeNorm][ColFg];
		blendcolor(&text, &text, lit, part);
	}

	if (tagmark == MarkArrow)
		x += after ? bh / 4 : bh / 8;
	if (look == TagDots || look == TagHollow || look == TagStretched) {
		d = tagdot();
		wide = d + (look == TagStretched && !(m->sliding && tagmark == MarkColor) ? stretch(m, i) : 0);
		line = look == TagHollow && !occupied ? MAX(d / 5, 1) + (d / 2 - MAX(d / 5, 1)) * part / 100 : 0;
		drw_round(drw, x + (w - wide) / 2, (bh - d) / 2 - lift, wide, d, part == 100 ? 0 : line, &text);
		return;
	}
	pair[ColFg] = text;
	pair[ColBg] = back;
	drw_setscheme(drw, pair);
	drw->overlay = 1;
	drw_text(drw, x, -lift, w, bh, (w - TEXTW(tagname(i)) + lrpad) / 2, tagname(i), 0);
	drw->overlay = 0;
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
		XChangeProperty(dpy, c->win, focusatom, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&(long){1}, 1);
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
	if (glow && c && selmon->lt[selmon->sellt]->arrange)
		stacktiled(selmon);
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
	else if (c->evtype == XI_RawMotion || c->evtype == XI_RawButtonPress) {
		moved = msec();
		if (hidden) {
			XFixesShowCursor(dpy, root);
			hidden = 0;
		}
	}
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
	c->bw = border;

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
	if (game || !hold(c)) {
		arrange(c->mon);
		XMapWindow(dpy, c->win);
	}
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
	XftTextExtentsUtf8(drw->dpy, basefont->xfont, (const FcChar8 *)ref, strlen(ref), &iconref);
	if (!iconref.height) {
		iconref.height = basefont->h * 3 / 5;
		iconref.y = basefont->xfont->ascent * 4 / 5;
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
		return TEXTW(m->ltsymbol) + ltshift();
	iconmetrics();
	return iconwidth(m) + lrpad + ltshift();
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
	y = (bh - (int)basefont->h) / 2 + basefont->xfont->ascent - iconref.y - (H - (int)iconref.height) / 2;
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
	int x = m->wx + gaps, y = m->wy + gaps, w = m->ww - 2 * gaps, h = m->wh - 2 * gaps, part;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		if (i + 1 == n) {
			resize(c, x, y, w - 2 * c->bw, h - 2 * c->bw, 0);
		} else if (w >= h) {
			part = i ? w / 2 : w * m->mfact;
			resize(c, x, y, part - gaps - 2 * c->bw, h - 2 * c->bw, 0);
			x += part;
			w -= part;
		} else {
			part = h / 2;
			resize(c, x, y, w - 2 * c->bw, part - gaps - 2 * c->bw, 0);
			y += part;
			h -= part;
		}
	}
}

void
spiral(Monitor *m)
{
	unsigned int n, i;
	int x = m->wx + gaps, y = m->wy + gaps, w = m->ww - 2 * gaps, h = m->wh - 2 * gaps, part;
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
			resize(c, x, y, part - gaps - 2 * c->bw, h - 2 * c->bw, 0);
			x += part;
			w -= part;
			break;
		case 1:
			part = h / 2;
			resize(c, x, y, w - 2 * c->bw, part - gaps - 2 * c->bw, 0);
			y += part;
			h -= part;
			break;
		case 2:
			part = w / 2;
			resize(c, x + w - part + gaps, y, part - gaps - 2 * c->bw, h - 2 * c->bw, 0);
			w -= part;
			break;
		case 3:
			part = h / 2;
			resize(c, x, y + h - part + gaps, w - 2 * c->bw, part - gaps - 2 * c->bw, 0);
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
		resize(c, m->wx + gaps, m->wy + gaps, m->ww - 2 * gaps - 2 * c->bw, m->wh - 2 * gaps - 2 * c->bw, 0);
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
	dragged = c;
	setmotion(c, MotionNone);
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
	dragged = NULL;
	XUngrabPointer(dpy, CurrentTime);
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

int
placeof(int sig)
{
	unsigned int bit = 1u << sig;

	return hiddensigs & bit ? PlaceOff : leftsigs & bit ? PlaceLeft : middlesigs & bit ? PlaceMiddle : PlaceRight;
}

int
sidesig(int place, int x, int titlew)
{
	Side *side = &sides[place];
	Segment *g;
	int i, gap;

	if (titlew && x >= side->cutx + titlew)
		x -= titlew;
	for (i = 0; i < side->n; i++) {
		g = &side->seg[i];
		gap = side->style == RightDefault || i + 1 == side->n ? 0 : (g[1].x - g->x - g->w) / 2;
		if (x >= g->x - gap && x < g->x + g->w + gap && g->sig != SigDivider)
			return g->sig;
	}
	return 0;
}

int
titleinside(int place)
{
	Side *side = &sides[place];

	return side->n && side->cut >= 0 && (place == PlaceLeft ? side->cut < side->n : side->cut > 0);
}

void
settitle(Spots *at, int place, int group, int tw)
{
	if (place == PlaceOff || !at->titlew || !titleinside(place) || (place == PlaceMiddle && !at->midw))
		return;
	at->inside = place;
	at->titlew = MIN(at->titlew, tw);
	if (place == PlaceLeft) {
		at->title = at->left + sides[place].cutx;
	} else if (place == PlaceMiddle) {
		at->middle -= at->titlew;
		at->title = at->middle + sides[place].cutx;
	} else {
		at->right -= at->titlew;
		if (group == PlaceRight) {
			at->tags -= at->titlew;
			at->lt -= at->titlew;
		}
		at->title = at->right + sides[place].cutx;
	}
}

int
sidewidth(Spots *at, int place)
{
	return (place == PlaceMiddle ? at->midw : sides[place].w) + (at->inside == place ? at->titlew : 0);
}

Spots
barspots(Monitor *m)
{
	unsigned int i, occ = 0;
	int lo, hi, mid, w, pad, core, block, place = m->sel ? placeof(SigTitle) : PlaceOff;
	int group = tagplace == PlaceOff ? PlaceLeft : tagplace;
	int full = m->ww - 2 * BARPAD, mw = sides[PlaceMiddle].w, tw = 0;
	int empty = barspace && !layouticon && place == PlaceOff && !(sides[PlaceLeft].w + mw + sides[PlaceRight].w);
	Spots at = { .inside = PlaceOff };
	Client *c;

	for (c = m->clients; c; c = c->next)
		occ |= c->tags;
	for (i = 0; i < LENGTH(tags) && (tagplace != PlaceOff || empty); i++)
		if (tagshown(m, occ, i))
			at.tagw += tagwidth(m, i);
	at.ltw = layouticon ? ltwidth(m) : tagmark == MarkArrow && at.tagw ? bh / 2 : 0;
	block = at.tagw + at.ltw;
	at.full = full;
	if (place != PlaceOff)
		tw = TEXTW(m->sel->name);
	pad = sides[PlaceRight].w && barright != RightArrows ? lrpad / 2 : 0;
	w = block + sides[PlaceLeft].w + mw + sides[PlaceRight].w + pad;
	if (barspace == SpaceShort && w <= full) {
		tw = MIN(tw, full - w);
		at.titlew = tw > bh ? tw : 0;
		at.midw = mw;
		at.left = group == PlaceLeft ? block : 0;
		at.title = at.left + sides[PlaceLeft].w;
		at.middle = at.title + (group == PlaceMiddle ? block : 0) + (place != PlaceRight ? at.titlew : 0);
		if (group == PlaceMiddle)
			at.tags = at.title + (place == PlaceLeft ? at.titlew : 0);
		if (place == PlaceMiddle)
			at.title = at.middle - at.titlew;
		else if (place == PlaceRight)
			at.title = at.middle + mw;
		at.right = at.middle + mw + (place == PlaceRight ? at.titlew : 0);
		if (group == PlaceRight) {
			at.tags = at.right;
			at.right += block;
		}
		at.right += pad;
		at.lt = at.tags + at.tagw;
		at.full = at.right + sides[PlaceRight].w;
		settitle(&at, place, group, tw);
		return at;
	}
	lo = group == PlaceLeft ? block : 0;
	at.left = lo;
	lo += sides[PlaceLeft].w;
	at.right = hi = full - sides[PlaceRight].w;
	if (group == PlaceRight)
		at.tags = hi = MAX(hi - block, lo);
	core = mw + (group == PlaceMiddle ? block : 0);
	if (place == PlaceMiddle && hi - lo - core > bh)
		at.titlew = MIN(tw, hi - lo - core);
	if (hi - lo >= core)
		at.midw = mw;
	else
		core -= mw;
	w = MAX(MIN(MAX((full - core - at.titlew) / 2, lo), hi - core - at.titlew), 0);
	if (group == PlaceMiddle) {
		at.tags = w;
		w += block;
	}
	at.title = w;
	at.middle = w + at.titlew;
	at.lt = at.tags + at.tagw;
	mid = group == PlaceMiddle ? at.tags : at.midw ? at.middle : hi;
	if (place == PlaceLeft) {
		w = mid - lo;
		if (w > bh) {
			at.title = lo;
			at.titlew = barspace == SpaceGone ? MIN(w, tw) : w;
		}
	} else if (place == PlaceRight) {
		w = hi - (at.midw ? at.middle + mw : group == PlaceMiddle ? at.lt + at.ltw : lo);
		if (w > bh) {
			at.titlew = MIN(w, tw);
			at.title = hi - at.titlew;
		}
	}
	settitle(&at, place, group, tw);
	return at;
}

long long
msec(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

int
hold(Client *c)
{
	Client *t;
	XEvent ev;

	if (!damagebase || c->isfullscreen || !ISVISIBLE(c) || XGetSelectionOwner(dpy, compositoratom) == None)
		return 0;
	for (t = nexttiled(c->mon->clients); t == c; t = nexttiled(t->next));
	if (!animated && (!t || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange))
		return 0;
	if (!c->isfloating) {
		measured = c;
		arrangemon(c->mon);
		measured = NULL;
	}
	setmotion(c, MotionWait);
	XMapWindow(dpy, c->win);
	XSetErrorHandler(xerrordummy);
	c->damage = XDamageCreate(dpy, c->win, XDamageReportRawRectangles);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	while (XCheckTypedWindowEvent(dpy, c->win, damagebase + XDamageNotify, &ev));
	c->waiting = 1;
	c->due = msec() + 1000;
	return 1;
}

void
damagenotify(XEvent *e)
{
	XDamageNotifyEvent *ev = (XDamageNotifyEvent *)e;
	XRectangle *r = &ev->area;
	Client *c = wintoclient(ev->drawable);

	if (!c || !c->damage)
		return;
	if (r->x < 0 || r->y < 0 || r->x >= ev->geometry.width || r->y >= ev->geometry.height)
		return; /* only the border */
	dropdamage(c);
	c->due = msec() + 50;
}

void
dropdamage(Client *c)
{
	if (!c->damage)
		return;
	XSetErrorHandler(xerrordummy);
	XDamageDestroy(dpy, c->damage);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	c->damage = None;
}

void
release(Client *c)
{
	dropdamage(c);
	c->waiting = 0;
	arriving = c;
	moving = 0;
	arrange(c->mon);
	arriving = NULL;
	if (ISVISIBLE(c)) {
		setmotion(c, moving && !c->isfloating ? MotionRoom : MotionOpen);
		XMoveWindow(dpy, c->win, c->x, c->y);
	}
	XSync(dpy, False);
}

int
releasedue(void)
{
	Monitor *m;
	Client *c, *next = NULL;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->waiting && (!next || c->due < next->due))
				next = c;
	if (!next)
		return -1;
	if (next->due > msec())
		return next->due - msec();
	release(next);
	return 0;
}


Client *
nexttiled(Client *c)
{
	for (; c && (c->isfloating || !ISVISIBLE(c) || (c->waiting && c != measured)); c = c->next);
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

	if (measured && c != measured)
		return;
	if (c != arriving && (x != c->x || y != c->y || w != c->w || h != c->h))
		moving = 1;
	c->oldx = c->x; c->x = wc.x = x;
	c->oldy = c->y; c->y = wc.y = y;
	c->oldw = c->w; c->w = wc.width = w;
	c->oldh = c->h; c->h = wc.height = h;
	wc.border_width = c->bw;
	if (c->waiting || c == measured || c == arriving)
		wc.x += 2 * sw;
	XConfigureWindow(dpy, c->win, CWX|CWY|CWWidth|CWHeight|CWBorderWidth, &wc);
	configure(c);
	if (!arriving)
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
	dragged = c;
	setmotion(c, MotionNone);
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
	dragged = NULL;
	XUngrabPointer(dpy, CurrentTime);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

void
stacktiled(Monitor *m)
{
	Client *c, *sel = glow && m->sel && !m->sel->isfloating ? m->sel : NULL;
	XWindowChanges wc = { .sibling = m->barwin, .stack_mode = Below };

	for (c = m->stack; c && sel; c = c->snext)
		if (c != sel && !c->isfloating && ISVISIBLE(c)
		&& c->x < sel->x + WIDTH(sel) && sel->x < c->x + WIDTH(c)
		&& c->y < sel->y + HEIGHT(sel) && sel->y < c->y + HEIGHT(c))
			sel = NULL;
	for (c = m->stack; c; c = c->snext)
		if (c != sel && !c->isfloating && ISVISIBLE(c)) {
			XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
			wc.sibling = c->win;
		}
	if (sel && ISVISIBLE(sel))
		XConfigureWindow(dpy, sel->win, CWSibling|CWStackMode, &wc);
}

void
restack(Monitor *m)
{
	XEvent ev;

	drawbar(m);
	if (!m->sel)
		return;
	if (m->sel->isfloating || !m->lt[m->sellt]->arrange)
		XRaiseWindow(dpy, m->sel->win);
	if (m->lt[m->sellt]->arrange)
		stacktiled(m);
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void
run(void)
{
	XEvent ev;
	struct pollfd pfd = { ConnectionNumber(dpy), POLLIN, 0 };
	int left;

	/* main event loop */
	XSync(dpy, False);
	while (running) {
		while (running && XPending(dpy)) {
			XNextEvent(dpy, &ev);
			if (damagebase && ev.type == damagebase + XDamageNotify)
				damagenotify(&ev);
			else if (ev.type < LASTEvent && handler[ev.type])
				handler[ev.type](&ev); /* call handler */
		}
		if (!running || !(left = releasedue()))
			continue;
		left = idlepointer(nextframe(closedue(left)));
		if (!XPending(dpy) && poll(&pfd, 1, left) > 0 && pfd.revents & (POLLERR|POLLHUP))
			break;
	}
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
	if (c->waiting)
		release(c);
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
setmotion(Client *c, int motion)
{
	long v;

	if (c == dragged)
		motion = MotionNone;
	if (c->motion == motion)
		return;
	v = c->motion = motion;
	XChangeProperty(dpy, c->win, motionatom, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&v, 1);
}

void
settle(Monitor *m, int wait)
{
	if (wait && m->lt[m->sellt]->arrange && XGetSelectionOwner(dpy, compositoratom) != None)
		m->closing = msec() + wait;
	if (!m->closing) {
		arrange(m);
		return;
	}
	showhide(m->stack);
	restack(m);
}

void
setup(void)
{
	int i;
	char compositor[32];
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
	XrmInitialize();
	gaps = bargap = gappx;
	border = borderpx;
	loadxrdb();
	loadfonts();
	updategeom();
	/* init atoms */
	utf8string = XInternAtom(dpy, "UTF8_STRING", False);
	wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
	wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
	wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
	wmatom[WMChangeState] = XInternAtom(dpy, "WM_CHANGE_STATE", False);
	netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
	snprintf(compositor, sizeof compositor, "_NET_WM_CM_S%d", screen);
	compositoratom = XInternAtom(dpy, compositor, False);
	if (!XDamageQueryExtension(dpy, &damagebase, &i))
		damagebase = 0;
	motionatom = XInternAtom(dpy, "_NAVI_MOTION", False);
	roundatom = XInternAtom(dpy, "_NAVI_ROUND", False);
	focusatom = XInternAtom(dpy, "_NAVI_FOCUS", False);
	alertatom = XInternAtom(dpy, "_NAVI_ALERT", False);
	attentionatom = XInternAtom(dpy, "_NET_WM_STATE_DEMANDS_ATTENTION", False);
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

		if (XQueryExtension(dpy, "XInputExtension", &xi2opcode, &ev, &err)
		&& XIQueryVersion(dpy, &major, &minor) == Success)
			watchpointer();
		else
			xi2opcode = -1;
	}
	grabkeys();
	focus(NULL);
}

void
setalert(Client *c, int urg)
{
	if (urg && !c->isurgent && alerts) {
		if (alerts != AlertWindow)
			c->alerted = msec();
		if (alerts != AlertTag)
			XChangeProperty(dpy, c->win, alertatom, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&(long){1}, 1);
	} else if (!urg && c->isurgent) {
		c->alerted = 0;
		XDeleteProperty(dpy, c->win, alertatom);
	}
	c->isurgent = urg;
}

void
seturgent(Client *c, int urg)
{
	XWMHints *wmh;

	setalert(c, urg);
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
	if (c->waiting) {
		showhide(c->snext);
		return;
	}
	if (ISVISIBLE(c)) {
		/* show clients top down */
		if (c != arriving) {
			setmotion(c, c->shown ? MotionNormal : viewmotion);
			XMoveWindow(dpy, c->win, c->x, c->y);
		}
		c->shown = 1;
		if ((!c->mon->lt[c->mon->sellt]->arrange || c->isfloating) && !c->isfullscreen)
			resize(c, c->x, c->y, c->w, c->h, 0);
		showhide(c->snext);
	} else {
		/* hide clients bottom up */
		showhide(c->snext);
		setmotion(c, c->shown ? viewmotion + MotionHide - MotionShow : MotionNone);
		c->shown = 0;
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
	Client *c = selmon->sel;

	if (c && arg->ui & TAGMASK) {
		c->tags = arg->ui & TAGMASK;
		focus(NULL);
		settle(selmon, ISVISIBLE(c) || c->isfloating ? 0 : leavetime);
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
	int ax = m->wx + gaps, ay = m->wy + gaps, aw = m->ww - gaps, ah = m->wh - gaps;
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
			resize(c, ax, ay + my, mw - gaps - 2 * c->bw, h - gaps - 2 * c->bw, 0);
			if (my + HEIGHT(c) + gaps < ah)
				my += HEIGHT(c) + gaps;
		} else {
			h = (ah - ty) / (n - i);
			resize(c, ax + mw, ay + ty, aw - mw - gaps - 2 * c->bw, h - gaps - 2 * c->bw, 0);
			if (ty + HEIGHT(c) + gaps < ah)
				ty += HEIGHT(c) + gaps;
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
	Client *c = selmon->sel;
	unsigned int newtags;

	if (!c)
		return;
	newtags = c->tags ^ (arg->ui & TAGMASK);
	if (newtags) {
		c->tags = newtags;
		focus(NULL);
		settle(selmon, ISVISIBLE(c) || c->isfloating ? 0 : leavetime);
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
	XDeleteProperty(dpy, c->win, focusatom);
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
	int wait = !c->isfloating && !c->waiting && ISVISIBLE(c);

	dropdamage(c);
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
	settle(m, wait ? closetime : 0);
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
		setround(m->barwin, floatbar);
		m->tagwin = XCreateWindow(dpy, root, m->wx, m->by + bh, 1, 1, 0, DefaultDepth(dpy, screen),
				CopyFromParent, DefaultVisual(dpy, screen),
				CWOverrideRedirect|CWBackPixel|CWEventMask, &pa);
		XSetClassHint(dpy, m->tagwin, &ch);
		setround(m->tagwin, 1);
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

void
tagback(Monitor *m, unsigned int i, int urgent, int part, Clr *back)
{
	if (urgent) {
		*back = scheme[m->tagset[m->seltags] & 1 << i ? SchemeSel : SchemeNorm][ColFg];
		return;
	}
	if (tagmark == MarkArrow)
		mixcolor(back, &scheme[SchemeNorm][ColBg], &scheme[SchemeSel][ColBg], 30);
	else
		*back = scheme[SchemeNorm][ColBg];
	blendcolor(back, back, &scheme[SchemeSel][ColBg], part);
}

int
tagpart(Monitor *m, unsigned int i)
{
	int goal = m->tagset[m->seltags] & 1 << i ? 100 : 0;
	double done = MIN(MAX(m->progress, 0), 1);

	if (!m->litstart || m->lit != m->tagset[m->seltags])
		return goal;
	return m->from[i] + (int)((goal - m->from[i]) * done);
}

int
stretch(Monitor *m, unsigned int i)
{
	int part = tagpart(m, i), d = 2 * tagdot();

	return m->tagset[m->seltags] & 1 << i ? d * part / 100 : d - d * (100 - part) / 100;
}

double
ease(double t)
{
	double lo = 0, hi = 1, u = t, x;
	int i;

	if (t <= 0 || t >= 1)
		return t > 0;
	for (i = 0; i < 20; i++) {
		x = 3 * u * (1 - u) * (1 - u) * easing[0] + 3 * u * u * (1 - u) * easing[2] + u * u * u;
		if (x < t)
			lo = u;
		else
			hi = u;
		u = (lo + hi) / 2;
	}
	return 3 * u * (1 - u) * (1 - u) * easing[1] + 3 * u * u * (1 - u) * easing[3] + u * u * u;
}

void
updatelight(Monitor *m)
{
	unsigned int i, now = m->tagset[m->seltags], was = m->lit;
	double t;

	m->litframe = msec();
	if (now != was) {
		for (i = 0; i < LENGTH(tags); i++)
			m->from[i] = m->parts[i];
		m->lit = now;
		m->litstart = was && light != LightInstant ? m->litframe : 0;
		m->fromx = m->litx;
		m->fromw = m->litw;
		m->sliding = m->litstart && light != LightFade && m->litw && (tagmark != MarkColor || taglook() == TagDots || taglook() == TagHollow || taglook() == TagStretched);
	}
	if (m->litstart) {
		t = (double)(m->litframe - m->litstart) / lighttime;
		m->progress = m->lead = m->trail = ease(MIN(t, 1));
		if (light == LightStretch) {
			m->lead = ease(MIN(t / 0.6, 1));
			m->trail = ease(MIN(MAX(t - 0.4, 0) / 0.6, 1));
		}
		if (t >= 1 || light == LightInstant)
			m->litstart = 0;
	}
	if (!m->litstart)
		m->sliding = 0;
	for (i = 0; i < LENGTH(tags); i++)
		m->parts[i] = tagpart(m, i);
}

int
taghop(Monitor *m, unsigned int i)
{
	Client *c;
	double t, top = 0, high = (bh - (int)basefont->h) / 2 + basefont->h / 6;

	for (c = m->clients; c; c = c->next) {
		if (!c->alerted || !(c->tags & 1 << i))
			continue;
		t = (double)(msec() - c->alerted) / (3 * lighttime);
		if (t < 0.42)
			t = t / 0.42 * (1 - t / 0.42);
		else if (t < 0.75)
			t = 0.4 * (t - 0.42) / 0.33 * (1 - (t - 0.42) / 0.33);
		else
			t = 0.12 * (MIN(t, 1) - 0.75) / 0.25 * (1 - (MIN(t, 1) - 0.75) / 0.25);
		top = MAX(top, 4 * t);
	}
	if (tagmark == MarkRounded || tagmark == MarkOutline)
		high -= MAX(bh / 10, 2);
	return top * MAX(high, 2) + 0.5;
}

int
nextframe(int left)
{
	Monitor *m;
	Client *c;
	int wait, hops;

	for (m = mons; m; m = m->next) {
		for (c = m->clients, hops = 0; c; c = c->next)
			if (c->alerted) {
				hops = 1;
				if (!m->showbar || msec() - c->alerted > 3 * lighttime)
					c->alerted = 0;
			}
		if (!m->litstart && !hops)
			continue;
		wait = m->litframe + 16 - msec();
		if (wait <= 0) {
			drawbar(m);
			wait = 16;
		}
		if (m->litstart || hops)
			left = left < 0 ? wait : MIN(left, wait);
	}
	return left;
}

int
tagtip(void)
{
	return tagmark == MarkArrow ? bh / 4 : 0;
}

int
ltshift(void)
{
	return tagmark == MarkArrow ? bh / 2 - lrpad / 4 : 0;
}

int
tagdot(void)
{
	int d = basefont->h / 2;

	return d + (bh - d) % 2;
}

int
taglook(void)
{
	if (usetagicons)
		return tagstyle == TagNumberIcon ? TagNumberIcon : TagIcons;
	return tagstyle == TagIcons || tagstyle == TagNumberIcon ? TagNumbers : tagstyle;
}

const char *
tagname(unsigned int i)
{
	static char both[32];

	switch (taglook()) {
	case TagIcons:
		return tagicons[i];
	case TagRoman:
		return (LENGTH(tags) <= LENGTH(romans) ? romans : tags)[i];
	case TagNumberIcon:
		snprintf(both, sizeof both, "%s %s", tags[i], tagicons[i]);
		return both;
	}
	return tags[i];
}

int
tagwidth(Monitor *m, unsigned int i)
{
	int look = taglook(), w;

	if (look == TagDots || look == TagHollow || look == TagStretched)
		w = tagdot() + (look == TagStretched ? stretch(m, i) : 0) + lrpad;
	else
		w = TEXTW(tagname(i));
	if (tagmark == MarkArrow)
		return w + tagtip();
	return w + (tagmark == MarkRounded || tagmark == MarkOutline ? MAX(bh / 10, 2) : 0);
}

int
tagshown(Monitor *m, unsigned int occ, unsigned int i)
{
	return usetagicons || taglook() == TagHollow || occ & 1 << i || m->tagset[m->seltags] & 1 << i;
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
	m->bw = barspots(m).full;
	m->bx = m->wx + (m->ww - m->bw) / 2;
	XMoveResizeWindow(dpy, m->barwin, m->bx, m->bw ? m->by : -bh, MAX(m->bw, 1), bh);
	setround(m->barwin, floatbar);
}

void
setround(Window w, long round)
{
	XChangeProperty(dpy, w, roundatom, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&round, 1);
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
loadfonts(void)
{
	static int size = 0;
	static char family[sizeof barfont];
	char sized[LENGTH(fonts) + 1][256];
	const char *names[LENGTH(fonts) + 1], *rest, *num;
	unsigned int i, own = *barfont != '\0';

	if (bartext != size || strcmp(family, barfont)) {
		for (i = 0; i < LENGTH(fonts) + own; i++) {
			names[i] = sized[i];
			rest = fonts[i < own ? 0 : i - own];
			if (i < own)
				rest += strcspn(rest, ":");
			if (!(num = strstr(rest, "size="))) {
				snprintf(sized[i], sizeof sized[i], "%s%s", i < own ? barfont : "", rest);
				continue;
			}
			num += strlen("size=");
			snprintf(sized[i], sizeof sized[i], "%s%.*s%.2f%s", i < own ? barfont : "", (int)(num - rest), rest,
				atof(num) * bartext / 100, num + strspn(num, "0123456789."));
		}
		drw_fontset_free(drw->fonts);
		if (!drw_fontset_create(drw, names, LENGTH(fonts) + own))
			die("no fonts could be loaded.");
		basefont = own && drw->fonts->next ? drw->fonts->next : drw->fonts;
		if (iconfont)
			XftFontClose(dpy, iconfont);
		iconfont = NULL;
		iconh = 0;
		size = bartext;
		strcpy(family, barfont);
	}
	lrpad = basefont->h;
	bh = MAX((int)(basefont->h * barheight * barsize / 100), (int)MAX(basefont->h, drw->fonts->h) + 2);
}

void
resizeborders(void)
{
	Monitor *m;
	Client *c;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next) {
			if (c->isfullscreen) {
				c->oldbw = border;
				continue;
			}
			c->bw = border;
			XSetWindowBorderWidth(dpy, c->win, c->bw);
			configure(c);
		}
	arrange(NULL);
}

void
resizebars(void)
{
	Monitor *m;

	loadfonts();
	drw_resize(drw, sw, bh);
	for (m = mons; m; m = m->next) {
		updatebarpos(m);
		resizebarwin(m);
	}
	arrange(NULL);
	updatestatus();
}

int
resourcenumber(XrmDatabase db, const char *name, int fallback, int min, int max)
{
	char *rtype;
	XrmValue v;

	if (!XrmGetResource(db, name, name, &rtype, &v) || !v.addr || !isdigit((unsigned char)*v.addr))
		return fallback;
	return MIN(MAX(atoi(v.addr), min), max);
}

int
resourcechoice(XrmDatabase db, const char *name, const char **choices, int n)
{
	char *rtype;
	XrmValue v;
	int i;

	if (XrmGetResource(db, name, name, &rtype, &v) && v.addr)
		for (i = 0; i < n; i++)
			if (!strcmp(v.addr, choices[i]))
				return i;
	return 0;
}

void
loadxrdb(void)
{
	Atom type;
	int fmt, j;
	unsigned long n, after;
	unsigned char *p = NULL;
	char name[64], *rtype, *word, *end;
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
		animated = resourcenumber(db, "dwm.animated", 0, 0, 1);
		closetime = resourcenumber(db, "dwm.closetime", 0, 0, 5000);
		leavetime = resourcenumber(db, "dwm.leavetime", 0, 0, 5000);
		glow = resourcenumber(db, "dwm.glow", 0, 0, 1);
		gaps = resourcenumber(db, "dwm.gaps", gappx, 0, 100);
		border = resourcenumber(db, "dwm.border", borderpx, 0, 50);
		bargap = resourcenumber(db, "dwm.bargap", gaps, 0, 100);
		barsize = resourcenumber(db, "dwm.barheight", 100, 50, 400);
		bartext = resourcenumber(db, "dwm.bartext", 100, 50, 300);
		*barfont = '\0';
		if (XrmGetResource(db, "dwm.font", "dwm.font", &rtype, &v) && v.addr && strcmp(v.addr, "default"))
			snprintf(barfont, sizeof barfont, "%s", v.addr);
		tagstyle = resourcechoice(db, "dwm.tags", tagstyles, LENGTH(tagstyles));
		opentags = resourcechoice(db, "dwm.opentags", opens, LENGTH(opens));
		barright = resourcechoice(db, "dwm.barright", rights, LENGTH(rights));
		hiddensigs = resourcenumber(db, "dwm.barhidden", 0, 0, INT_MAX);
		leftsigs = resourcenumber(db, "dwm.barleft", 1, 0, INT_MAX);
		middlesigs = resourcenumber(db, "dwm.barmiddle", 0, 0, INT_MAX);
		orders = 0;
		if (XrmGetResource(db, "dwm.barorder", "dwm.barorder", &rtype, &v) && v.addr)
			for (word = v.addr; orders < (int)LENGTH(order); word = end) {
				j = strtol(word, &end, 10);
				if (end == word)
					break;
				order[orders++] = j;
			}
		barspace = resourcechoice(db, "dwm.barspace", spaces, LENGTH(spaces));
		alerts = resourcechoice(db, "dwm.alert", alertnames, LENGTH(alertnames));
		light = resourcechoice(db, "dwm.highlight", lights, LENGTH(lights));
		lighttime = resourcenumber(db, "dwm.duration", 300, 50, 2000);
		if (XrmGetResource(db, "dwm.easing", "dwm.easing", &rtype, &v) && v.addr)
			sscanf(v.addr, "%lf %lf %lf %lf", &easing[0], &easing[1], &easing[2], &easing[3]);
		tagplace = resourcechoice(db, "dwm.tagplace", places, LENGTH(places));
		layouticon = XrmGetResource(db, "dwm.layouticon", "dwm.layouticon", &rtype, &v)
			? resourcechoice(db, "dwm.layouticon", layouticons, LENGTH(layouticons)) : 1;
		tagmark = resourcechoice(db, "dwm.selectedtag", tagmarks, LENGTH(tagmarks));
		hidecursor = 1000 * resourcenumber(db, "dwm.hidecursor", 0, 0, 600);
		cursorsize = resourcenumber(db, "Xcursor.size", 24, 8, 512);
		if (XrmGetResource(db, "Xcursor.theme", "Xcursor.theme", &rtype, &v) && v.addr)
			snprintf(cursortheme, sizeof cursortheme, "%s", v.addr);
		if (XrmGetResource(db, "dwm.cursor", "dwm.cursor", &rtype, &v) && v.addr)
			snprintf(cursorkey, sizeof cursorkey, "%s", v.addr);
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
	int i, before[] = { gaps, bargap, barsize, bartext, border, glow, hidecursor };
	char font[sizeof barfont], key[sizeof cursorkey];

	strcpy(font, barfont);
	strcpy(key, cursorkey);
	loadtagicons();
	loadxrdb();
	if (strcmp(key, cursorkey))
		reloadcursors();
	if (hidecursor != before[6])
		watchpointer();
	hidetagpreview(selmon);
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
	if (border != before[4])
		resizeborders();
	else if (glow != before[5])
		arrange(NULL);
	if (gaps != before[0] || bargap != before[1] || barsize != before[2] || bartext != before[3]
	|| strcmp(font, barfont))
		resizebars();
	else
		updatestatus();
}

void
reloadcursors(void)
{
	char size[8], path[PATH_MAX];
	const char *home = getenv("HOME"), *dirs[] = { "/usr/share/icons/Adwaita/cursors", path };
	struct dirent *e;
	Cursor new;
	DIR *d;
	int i;

	snprintf(path, sizeof path, "%s/.icons/Navi/cursors", home ? home : "");
	snprintf(size, sizeof size, "%d", cursorsize);
	setenv("XCURSOR_THEME", cursortheme, 1);
	setenv("XCURSOR_SIZE", size, 1);
	XcursorSetTheme(dpy, cursortheme);
	XcursorSetDefaultSize(dpy, cursorsize);
	for (i = 0; i < LENGTH(dirs); i++) {
		if (!(d = opendir(dirs[i])))
			continue;
		while ((e = readdir(d))) {
			if (*e->d_name == '.' || strlen(e->d_name) == 32 || !(new = XcursorLibraryLoadCursor(dpy, e->d_name)))
				continue;
			XFixesChangeCursorByName(dpy, new, e->d_name);
			XFreeCursor(dpy, new);
		}
		closedir(d);
	}
}

void
watchpointer(void)
{
	unsigned char m[XIMaskLen(XI_LASTEVENT)] = { 0 };
	XIEventMask em = { XIAllMasterDevices, sizeof(m), m };

	if (xi2opcode == -1)
		return;
	XISetMask(m, XI_RawKeyPress);
	if (hidecursor) {
		XISetMask(m, XI_RawMotion);
		XISetMask(m, XI_RawButtonPress);
	}
	XISelectEvents(dpy, root, &em, 1);
	moved = msec();
	if (hidden)
		XFixesShowCursor(dpy, root);
	hidden = 0;
}

int
idlepointer(int left)
{
	int wait = moved + hidecursor - msec();

	if (!hidecursor || hidden || xi2opcode == -1)
		return left;
	if (wait > 0)
		return left < 0 ? wait : MIN(left, wait);
	XFixesHideCursor(dpy, root);
	XFlush(dpy);
	hidden = 1;
	return left;
}

void
drawside(int place, int x0, int titlew)
{
	static Clr flat[3];
	Side *side = &sides[place];
	Segment *g;
	Clr muted, last;
	int i, x, gap, part, start, left = place == PlaceLeft, sp = TEXTW(" ") - lrpad;
	int cut = titleinside(place) ? side->cut : -1;

	mixcolor(&muted, &scheme[SchemeNorm][ColBg], &scheme[SchemeLt][ColFg], 50);
	last = scheme[SchemeNorm][ColBg];
	for (i = 0; i < side->n; i++) {
		g = &side->seg[i];
		if (titlew && i == cut) {
			x0 += titlew;
			last = scheme[SchemeNorm][ColBg];
		}
		x = x0 + g->x;
		start = !i || i == cut;
		if (side->style == RightArrows) {
			part = 100 * (left ? side->n - i : i + 1) / side->n;
			mixcolor(&flat[ColBg], &scheme[SchemeNorm][ColBg], &scheme[SchemeSel][ColBg], part);
			flat[ColFg] = scheme[SchemeNorm][ColFg];
			legible(&flat[ColFg], &flat[ColBg]);
			if (i && !(left && titlew && i == cut)) {
				XSetForeground(dpy, drw->gc, left ? flat[ColBg].pixel : last.pixel);
				XFillRectangle(dpy, drw->drawable, drw->gc, left ? x - bh / 2 : x, 0, bh / 2, bh);
			}
			if (left && i && !(titlew && i == cut))
				drw_arrow(drw, x - bh / 2, 0, bh / 2, bh, 1, &last);
			else if (!left)
				drw_arrow(drw, x, 0, bh / 2, bh, 0, &flat[ColBg]);
			XSetForeground(dpy, drw->gc, flat[ColBg].pixel);
			XFillRectangle(dpy, drw->drawable, drw->gc, left ? x : x + bh / 2, 0, g->w - bh / 2, bh);
			last = flat[ColBg];
			if ((place != PlaceRight && i == side->n - 1) || (titlew && i + 1 == cut))
				drw_arrow(drw, left ? x + g->w - bh / 2 : x + g->w, 0, bh / 2, bh, 1, &last);
			else if (!left && i + 1 == cut)
				XFillRectangle(dpy, drw->drawable, drw->gc, x + g->w, 0, bh / 2, bh);
			statusflat = flat;
			x += left ? sp / 2 + (start ? bh / 4 : 0) : bh / 2 + sp / 2;
		}
		drw_setscheme(drw, scheme[LENGTH(colors)]);
		statusdrawtext(x, bh, g->text);
		statusflat = NULL;
		if (i < side->n - 1 && !(titlew && i + 1 == cut) && (side->style == RightDots || side->style == RightLines)) {
			static Clr pair[3];

			pair[ColFg] = muted;
			pair[ColBg] = scheme[SchemeNorm][ColBg];
			drw_setscheme(drw, pair);
			gap = g[1].x - g[0].x - g[0].w;
			drw_text(drw, g[0].x + g[0].w + x0, 0, gap, bh, (gap - (int)TEXTW(separators[side->style]) + lrpad) / 2, separators[side->style], 0);
		}
	}
	drw_setscheme(drw, scheme[SchemeNorm]);
}

void
shapebar(Monitor *m, Spots *at)
{
	XRectangle r[5];
	int n = 0, right = at->right - (sides[PlaceRight].w && barright != RightArrows ? lrpad / 2 : 0);

	memset(r, 0, sizeof r);
	if (barspace == SpaceGone) {
		if (at->tagw + at->ltw)
			r[n++] = (XRectangle){ at->tags, 0, at->tagw + at->ltw, bh };
		if (sides[PlaceLeft].w)
			r[n++] = (XRectangle){ at->left, 0, sidewidth(at, PlaceLeft), bh };
		if (at->titlew)
			r[n++] = (XRectangle){ at->title, 0, at->titlew, bh };
		if (at->midw)
			r[n++] = (XRectangle){ at->middle, 0, sidewidth(at, PlaceMiddle), bh };
		if (at->full > right)
			r[n++] = (XRectangle){ right, 0, at->full - right, bh };
		if (!n)
			r[n++].height = 0;
	}
	if (m->shapes == n && !memcmp(m->shape, r, sizeof r))
		return;
	m->shapes = n;
	memcpy(m->shape, r, sizeof r);
	if (n)
		XShapeCombineRectangles(dpy, m->barwin, ShapeBounding, 0, 0, r, n, ShapeSet, Unsorted);
	else
		XShapeCombineMask(dpy, m->barwin, ShapeBounding, 0, 0, None, ShapeSet);
}

void
mixcolor(Clr *dst, Clr *a, Clr *b, int part)
{
	XRenderColor c = {
		.red = (a->color.red * (100 - part) + b->color.red * part) / 100,
		.green = (a->color.green * (100 - part) + b->color.green * part) / 100,
		.blue = (a->color.blue * (100 - part) + b->color.blue * part) / 100,
		.alpha = 0xffff,
	};

	if (!XftColorAllocValue(dpy, visual, cmap, &c, dst))
		*dst = *b;
	dst->pixel |= (unsigned long)OPAQUE << 24;
}

void
blendcolor(Clr *dst, Clr *a, Clr *b, int part)
{
	unsigned long alpha = ((a->pixel >> 24 & 0xff) * (100 - part) + (b->pixel >> 24 & 0xff) * part) / 100;
	Clr c = part <= 0 ? *a : *b;

	if (part > 0 && part < 100) {
		mixcolor(&c, a, b, part);
		c.pixel = (c.pixel & 0xffffff) | alpha << 24;
	}
	*dst = c;
}

int
brightness(Clr *c)
{
	return (c->color.red / 256 * 299 + c->color.green / 256 * 587 + c->color.blue / 256 * 114) / 1000;
}

Clr *
readable(Clr *back)
{
	Clr *fg = &scheme[SchemeNorm][ColFg], *bg = &scheme[SchemeNorm][ColBg];

	return abs(brightness(fg) - brightness(back)) >= abs(brightness(bg) - brightness(back)) ? fg : bg;
}

double
contrast(Clr *text, Clr *back)
{
	Clr *c[] = { text, back };
	double y[2], diff;
	int i;

	for (i = 0; i < 2; i++) {
		y[i] = 0.2126729 * pow(c[i]->color.red / 65535.0, 2.4) + 0.7151522 * pow(c[i]->color.green / 65535.0, 2.4)
			+ 0.072175 * pow(c[i]->color.blue / 65535.0, 2.4);
		if (y[i] < 0.022)
			y[i] += pow(0.022 - y[i], 1.414);
	}
	diff = 114 * (y[1] > y[0] ? pow(y[1], 0.56) - pow(y[0], 0.57) : pow(y[0], 0.62) - pow(y[1], 0.65));
	return diff > 10 ? diff - 2.7 : 0;
}

void
legible(Clr *text, Clr *back)
{
	static Clr ends[2] = {
		{ .color = { 0xffff, 0xffff, 0xffff, 0xffff } },
		{ .color = { 0, 0, 0, 0xffff } },
	};
	Clr *fg = &scheme[SchemeNorm][ColFg], *bg = &scheme[SchemeNorm][ColBg], from, old = *back;
	int i, dark;

	if (contrast(text, back) >= 65)
		return;
	*text = contrast(fg, back) >= contrast(bg, back) ? *fg : *bg;
	if (contrast(text, back) >= 65)
		return;
	dark = contrast(&ends[1], back) > contrast(&ends[0], back);
	from = (brightness(fg) < brightness(bg)) == dark ? *fg : *bg;
	for (i = 0; i <= 100 && contrast(text, back) < 65; i += 10)
		mixcolor(text, &from, &ends[dark], i);
	for (i = 5; i <= 100 && contrast(text, back) < 65; i += 5)
		mixcolor(back, &old, &ends[!dark], i);
}

void
addsegment(int place, Segment *g, Segment *divider, int *used)
{
	Side *side = &sides[place];

	if (g->sig == SigDivider) {
		if (*used && side->style == RightDefault)
			*divider = *g;
		*used = 0;
	} else if ((g->sig ? placeof(g->sig) : PlaceRight) == place && side->n < (int)LENGTH(side->seg) - 1) {
		if (divider->w)
			side->seg[side->n++] = *divider;
		divider->w = 0;
		side->seg[side->n++] = *g;
		*used = 1;
	}
}

int
hasdot(Segment *g)
{
	int n = strlen(g->text) - strlen("^·^d^ ");

	return n >= 0 && !strcmp(g->text + n, "^·^d^ ");
}

void
dropdot(Segment *g)
{
	char *s;

	if (!hasdot(g))
		return;
	g->text[strlen(g->text) - strlen("^·^d^ ")] = '\0';
	if ((s = strrchr(g->text, '^')))
		*s = '\0';
	g->w = statustextw(g->text);
}

void
splitside(int place)
{
	Side *side = &sides[place];
	Segment all[LENGTH(side->seg)], divider = { 0 }, line = { 0 };
	char *s = side->text, *end, next;
	int i, k, n = 0, sig = 0, edge, cut, key = -1, rank[LENGTH(side->seg)], pad = 0, sp = TEXTW(" ") - lrpad, used = 0;

	memcpy(side->text, stext, sizeof side->text);
	side->n = side->w = side->cutx = 0;
	side->cut = -1;
	side->style = barright == RightDefault && place != PlaceRight ? RightDots : barright;
	do {
		end = s + strcspn(s, CONTROLS);
		next = *end;
		*end = '\0';
		if (*s && n < (int)LENGTH(all)) {
			all[n] = (Segment){ .text = s, .sig = sig, .w = statustextw(s) };
			n += all[n].w > 0;
		}
		sig = next;
		s = end + 1;
	} while (next);
	for (i = 0; i < n; i++) {
		if (!orders) {
			addsegment(place, &all[i], &divider, &used);
			continue;
		}
		for (k = 0; k < orders && order[k] != all[i].sig; k++);
		if (all[i].sig == SigDivider)
			line = all[i];
		else if (all[i].sig && k < orders)
			key = k;
		rank[i] = key;
	}
	for (k = -1; k < orders && orders; k++) {
		if (k >= 0 && order[k] == SigDivider && line.w) {
			addsegment(place, &line, &divider, &used);
		} else if (k >= 0 && order[k] == SigTitle && placeof(SigTitle) == place) {
			if (divider.w)
				side->seg[side->n++] = divider;
			divider.w = used = 0;
			side->cut = side->n;
		}
		for (i = 0; i < n; i++)
			if (rank[i] == k && all[i].sig != SigDivider)
				addsegment(place, &all[i], &divider, &used);
	}
	if (!side->n)
		return;
	cut = titleinside(place) ? side->cut : -1;
	if (orders && side->style == RightDefault) {
		for (i = 1; i < side->n; i++)
			if (hasdot(&side->seg[i]) && (i == cut || !hasdot(&side->seg[i - 1])))
				side->seg[i].x = sp;
		dropdot(&side->seg[side->n - 1]);
		if (cut > 0)
			dropdot(&side->seg[cut - 1]);
	}
	if (place != PlaceRight && side->style != RightArrows)
		pad = side->style == RightBoxes ? basefont->h / 3 : lrpad / 2;
	edge = place == PlaceLeft ? 0 : place == PlaceRight ? side->n - 1 : -1;
	side->w = cut ? pad : 0;
	if (place == PlaceRight && side->style != RightDefault && side->style != RightArrows)
		pad = side->style == RightBoxes ? basefont->h / 3 : lrpad / 2;
	for (i = 0; i < side->n; i++) {
		if (i == cut) {
			side->cutx = side->w;
			side->w += pad;
		}
		side->w += side->seg[i].x;
		side->seg[i].x = side->w;
		if (side->style == RightArrows)
			side->seg[i].w += bh / 2 + sp + (i == edge || (i == cut && place == PlaceLeft) ? bh / 4 : 0);
		side->w += side->seg[i].w;
		if (side->style == RightArrows && place != PlaceLeft && i + 1 == cut && (place == PlaceRight || cut < side->n))
			side->w += bh / 2;
		if (side->style == RightBoxes)
			side->w += basefont->h / 3;
		else if (side->style == RightDots || side->style == RightLines || side->style == RightSpaces)
			side->w += i < side->n - 1 && i + 1 != cut ? TEXTW(separators[side->style]) - lrpad : lrpad / 2;
	}
	if (side->style == RightArrows && place == PlaceMiddle)
		side->w += bh / 2;
	if (cut == side->n)
		side->cutx = side->w;
	if (!strcmp(stext, "dwm-"VERSION))
		side->w += 2;
}

void
updatestatus(void)
{
	Monitor *m;
	int i;

	if (!gettextprop(root, XA_WM_NAME, stext, sizeof(stext)))
		strcpy(stext, "dwm-"VERSION);
	for (i = PlaceLeft; i <= PlaceRight; i++)
		splitside(i);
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
			setalert(c, (wmh->flags & XUrgencyHint) ? 1 : 0);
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
	unsigned int i, occ = 0;
	int tx;
	Client *c;
	Spots at = barspots(m);

	if (!at.tagw || x < at.tags)
		return -1;
	tx = at.tags;
	for (c = m->clients; c; c = c->next)
		occ |= c->tags;
	for (i = 0; i < LENGTH(tags); i++) {
		if (!tagshown(m, occ, i))
			continue;
		tx += tagwidth(m, i);
		if (x < tx + tagtip())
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
			x += tagwidth(m, j);
	w = (previewbar ? m->mw : m->ww) / scalepreview;
	h = (previewbar ? m->mh : m->wh) / scalepreview;
	y = m->topbar ? m->by + bh : m->by - h;
	x += m->bx + barspots(m).tags;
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
	unsigned int old = selmon->tagset[selmon->seltags];

	if ((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
		return;
	takepreview();
	selmon->seltags ^= 1; /* toggle sel tagset */
	if (arg->ui & TAGMASK)
		selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
	focus(NULL);
	viewmotion = selmon->tagset[selmon->seltags] > old ? MotionNext : MotionPrev;
	arrange(selmon);
	viewmotion = MotionShow;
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

void
menupath(void)
{
	const char *path = getenv("PATH");
	char *p;
	size_t len;

	if (!path || !strncmp(path, MENUPATH ":", strlen(MENUPATH ":")))
		return;
	len = strlen(path) + sizeof(MENUPATH ":");
	p = ecalloc(1, len);
	snprintf(p, len, MENUPATH ":%s", path);
	setenv("PATH", p, 1);
	free(p);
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
	menupath();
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
