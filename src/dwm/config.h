/* See LICENSE file for copyright and license details. */

#include <X11/XF86keysym.h>

/* appearance */
static const unsigned int borderpx  = 1;        /* border pixel of windows */
static const unsigned int gappx     = 6;        /* gaps between windows */
static const unsigned int snap      = 32;       /* snap pixel */
static const int showbar            = 1;        /* 0 means no bar */
static const float barheight        = 1.5;      /* bar height relative to the font height */
static const unsigned int scalepreview = 4;    /* tag previews are 1/4 of the screen */
static const int previewbar         = 0;        /* show the bar in tag previews */
static int topbar             = 1;        /* 0 means bottom bar */
static int floatbar           = 1;        /* 1 means the bar floats inside the window gaps */
static const char *fonts[]          = { 
	"JetBrainsMono Nerd Font Propo:size=10",
	"NotoColorEmoji:size=7.5:antialias=true:autohint=true"
};
static char normfg[]     = "#e8eaf0";
static char normbg[]     = "#0d0d12";
static char normborder[] = "#6e3a52";
static char selfg[]      = "#ffffff";
static char selbg[]      = "#b8567f";
static char selborder[]  = "#b8567f";
static const unsigned int baralpha = 0xbf;     /* bar background opacity, 0x00 to 0xff */
static const unsigned int alphas[][3] = {
	/*               fg      bg        border */
	[SchemeNorm] = { OPAQUE, baralpha, OPAQUE },
	[SchemeSel]  = { OPAQUE, OPAQUE, OPAQUE },
	[SchemeLt]   = { OPAQUE, baralpha, OPAQUE },
};
static char *colors[][3]      = {
	/*               fg      bg      border   */
	[SchemeNorm] = { normfg, normbg, normborder },
	[SchemeSel]  = { selfg,  selbg,  selborder  },
	[SchemeLt]   = { selborder, normbg, normborder },
};
/* read from dwm.<name> in X resources, set by navi-theme */
static const XrdbColor xrdbcolors[] = {
	{ "normfg", normfg }, { "normbg", normbg }, { "normborder", normborder },
	{ "selfg",  selfg },  { "selbg",  selbg },  { "selborder",  selborder },
};

/* tagging */
static const char *tags[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };
/* Super+Alt+b: terminal, web, code, files, chat, media, docs, games, misc */
static const char *tagicons[] = { "", "", "", "", "", "", "", "", "" };

static const Rule rules[] = {
	/* xprop(1):
	 *	WM_CLASS(STRING) = instance, class
	 *	WM_NAME(STRING) = title
	 */
	/* class      instance    title       tags mask     isfloating   monitor */
	{ "Gimp",     NULL,       NULL,       0,            1,           -1 },
        { "mpv",     NULL,      "webcam-preview",       0,            1,           -1 },
        { NULL,      "masterterm",      NULL,		0, 	      1,           -1 },
};

/* icon tags only: matched against window class and instance, any case */
static const IconRule iconrules[] = {
	{ "librewolf", 2 }, { "firefox", 2 }, { "brave", 2 }, { "chromium", 2 }, { "google-chrome", 2 },
	{ "navi-code", 3 }, { "vscodium", 3 },
	{ "navi-files", 4 }, { "thunar", 4 }, { "pcmanfm", 4 }, { "nautilus", 4 },
	{ "navi-chat", 5 }, { "discord", 5 }, { "signal", 5 }, { "telegram", 5 }, { "element", 5 }, { "thunderbird", 5 },
	{ "navi-media", 6 }, { "gimp", 6 }, { "krita", 6 }, { "inkscape", 6 }, { "kdenlive", 6 },
	{ "libreoffice", 7 }, { "soffice", 7 }, { "obsidian", 7 },
	{ "steam", 8 }, { "lutris", 8 }, { "heroic", 8 }, { "retroarch", 8 }, { "minecraft", 8 }, { "prismlauncher", 8 },
};
/* windows with these in their title stay where they open */
static const char *iconskip[] = { "notificationtoasts", "Picture-in-Picture" };

/* layout(s) */
static const float mfact     = 0.55; /* factor of master area size [0.05..0.95] */
static const int nmaster     = 1;    /* number of clients in master area */
static const int resizehints = 0;    /* 1 means respect size hints in tiled resizals */
static const int lockfullscreen = 1; /* 1 will force focus on the fullscreen window */
static const int refreshrate = 120;  /* refresh rate (per second) for client move/resize */

static const Layout layouts[] = {
	/* symbol     arrange function  drawn icon */
	{ "",          tile,            IconTile },    /* first entry is default */
	{ "",          NULL,            IconFloat },   /* no layout function means floating behavior */
	{ "",          monocle,         IconMonocle }, /* shows how many windows are on the tag */
	{ "",          centeredmaster,  IconCenter },
	{ "",          dwindle,         IconDwindle },
	{ "",          spiral,          IconSpiral },
};

/* key definitions */
#define MODKEY Mod4Mask
#define TAGKEYS(KEY,TAG) \
	{ MODKEY,                       KEY,      view,           {.ui = 1 << TAG} }, \
	{ MODKEY|ControlMask,           KEY,      toggleview,     {.ui = 1 << TAG} }, \
	{ MODKEY|ShiftMask,             KEY,      tag,            {.ui = 1 << TAG} }, \
	{ MODKEY|ControlMask|ShiftMask, KEY,      toggletag,      {.ui = 1 << TAG} }, \
	{ MODKEY|Mod1Mask,              KEY,      peektag,        {.ui = 1 << TAG} },

/* helper for spawning shell commands in the pre dwm-5.0 fashion */
#define SHCMD(cmd) { .v = (const char*[]){ "/bin/sh", "-c", cmd, NULL } }
#define STATUSBAR "dwmblocks"

/* commands */
static const char *termcmd[]  = { "st", NULL };

static const char *scratchcmd[] = { "st", "-n", "masterterm", NULL };

static const Key keys[] = {
	/* modifier                     key        function        argument */
	{ MODKEY,                       XK_p,      spawn,          SHCMD("rofi -show drun -theme ~/.config/rofi/launcher.rasi") },
	{ MODKEY,             XK_Return, spawn,          {.v = termcmd } },
	{ MODKEY,                       XK_b,      togglebar,      {0} },
	{ MODKEY,                       XK_j,      focusstack,     {.i = +1 } },
	{ MODKEY,                       XK_k,      focusstack,     {.i = -1 } },
	{ MODKEY|ShiftMask,             XK_j,      movestack,      {.i = +1 } },
	{ MODKEY|ShiftMask,             XK_k,      movestack,      {.i = -1 } },
	{ MODKEY,                       XK_i,      incnmaster,     {.i = +1 } },
	{ MODKEY,                       XK_o,      incnmaster,     {.i = -1 } },
	{ MODKEY,                       XK_h,      setmfact,       {.f = -0.05} },
	{ MODKEY,                       XK_l,      setmfact,       {.f = +0.05} },
	{ MODKEY,                       XK_z,	   zoom,           {0} },
	{ MODKEY|ShiftMask,             XK_Return, togglescratch,  {0} },
	{ MODKEY,                       XK_Tab,    focusstack,     {.i = +1 } },
	{ MODKEY,                       XK_q,      killclient,     {0} },
	{ MODKEY,                       XK_t,      resetlayout,    {.v = &layouts[0]} },
	{ MODKEY,                       XK_r,      setlayout,      {.v = &layouts[1]} },
	{ MODKEY|ShiftMask,		XK_f,	   togglefullscr,  {0} },
	{ MODKEY|ShiftMask,             XK_m,      setlayout,      {.v = &layouts[2]} },
	{ MODKEY|ShiftMask,             XK_t,      setlayout,      {.v = &layouts[3]} },
	{ MODKEY,                       XK_d,      setlayout,      {.v = &layouts[4]} },
	{ MODKEY|ShiftMask,             XK_d,      setlayout,      {.v = &layouts[5]} },
	{ MODKEY,                       XK_space,  setlayout,      {0} },
	{ MODKEY|ShiftMask,             XK_space,  togglefloating, {0} },
	{ MODKEY,                       XK_0,      view,           {.ui = ~0 } },
	{ MODKEY|ShiftMask,             XK_0,      tag,            {.ui = ~0 } },
	{ MODKEY,                       XK_comma,  focusmon,       {.i = -1 } },
	{ MODKEY,                       XK_period, focusmon,       {.i = +1 } },
	{ MODKEY|ShiftMask,             XK_comma,  tagmon,         {.i = -1 } },
	{ MODKEY|ShiftMask,             XK_period, tagmon,         {.i = +1 } },
	{ 0, 				XK_Print,  spawn,	   SHCMD("screenshot") },
	{ ShiftMask,			XK_Print,  spawn,	   SHCMD("screenshot area") },
	{ ControlMask,			XK_Print,  spawn,	   SHCMD("screenshot delay") },
	{ ControlMask|ShiftMask,		XK_Print,  spawn,	   SHCMD("screenshot delay-area") },
	{ 0, XF86XK_AudioRaiseVolume, spawn, SHCMD("pamixer -i 5; sb-volume popup >/dev/null; pkill -RTMIN+10 dwmblocks") },
	{ 0, XF86XK_AudioLowerVolume, spawn, SHCMD("pamixer -d 5; sb-volume popup >/dev/null; pkill -RTMIN+10 dwmblocks") },
	{ 0, XF86XK_AudioMute, spawn, SHCMD("pamixer -t; sb-volume popup >/dev/null; pkill -RTMIN+10 dwmblocks") },
	{ 0, XF86XK_AudioMicMute, spawn, SHCMD("pamixer --default-source -t") },
	{ 0, XF86XK_MonBrightnessUp, spawn, SHCMD("brightnessctl set +10%") },
	{ 0, XF86XK_MonBrightnessDown, spawn, SHCMD("brightnessctl set 10%-") },
	{ 0, XF86XK_AudioPlay, spawn, SHCMD("mpc toggle") },
	{ 0, XF86XK_AudioNext, spawn, SHCMD("mpc next") },
	{ 0, XF86XK_AudioPrev, spawn, SHCMD("mpc prev") },
	{ Mod4Mask,			XK_Escape, spawn,	   SHCMD("navi-lock") },
	{ Mod4Mask,			XK_BackSpace, spawn,	   SHCMD("power-menu") },
        { Mod4Mask,			XK_F2,     spawn,          SHCMD("dotfiles-menu") },
	{ Mod4Mask, 			XK_F1,     spawn, 	   SHCMD("navi-help") },
	{ Mod4Mask|ShiftMask,		XK_F1,     spawn,	   SHCMD("navi-help keys") },
	{ Mod4Mask,			XK_F3,	   spawn,          SHCMD("file-search") },
        { Mod4Mask,			XK_F4,	   spawn,	   SHCMD("display-switch") },
	{ Mod4Mask|ShiftMask,		XK_F4,	   spawn,	   SHCMD("navi-appearance") },
	{ Mod4Mask,			XK_F5,	   spawn,	   SHCMD("usb-mount") },
	{ Mod4Mask|ShiftMask,		XK_F5,	   spawn,	   SHCMD("usb-unmount") },
	{ Mod4Mask,			XK_F6,	   spawn,	   SHCMD("navi-scale") },
	{ Mod4Mask,			XK_F7,	   spawn,	   SHCMD("navi-defaults") },
	{ Mod4Mask|ShiftMask,		XK_F7,	   spawn,	   SHCMD("navi-theme -m") },
	{ Mod4Mask|ControlMask,		XK_F7,	   spawn,	   SHCMD("program-mode") },
	{ Mod4Mask|Mod1Mask,		XK_F7,	   spawn,	   SHCMD("navi-startup") },
	{ Mod4Mask,			XK_F9,	   spawn,	   SHCMD("record") },
	{ Mod4Mask,			XK_F10,	   spawn,	   SHCMD("navi-devices") },
	{ Mod4Mask,			XK_F11,    spawn,	   SHCMD("webcam-toggle") },
	{ Mod4Mask|ShiftMask,		XK_F11,    spawn,	   SHCMD("webcam-toggle tile") },
	{ Mod4Mask,			XK_e,      spawn,          SHCMD("st -n navi-chat -e neomutt") },
	{ Mod4Mask,                     XK_m,      spawn,          SHCMD("st -n navi-media -e ncmpcppv") },
	{ Mod4Mask,			XK_v,	   spawn,	   SHCMD("st -e navi-colors pulsemixer; pkill -RTMIN+10 dwmblocks") },
	{ Mod4Mask,			XK_c,	   spawn,          SHCMD("st -n navi-code -e vim") },
	{ Mod4Mask|ShiftMask,		XK_c,	   spawn,          SHCMD("mkdir -p ~/vimwiki; st -n navi-code -e vim -c VimwikiIndex") },
	{ Mod4Mask,			XK_w,	   spawn,	   SHCMD("librewolf") },
	{ Mod4Mask, 			XK_f,      spawn,          SHCMD("st -n navi-files -e lfv") },
	{ Mod4Mask,			XK_s,	   spawn,	   SHCMD("st -e navi-colors htop") },
	{ Mod4Mask|ShiftMask,		XK_s,	   spawn,	   SHCMD("st -e navi-colors battop") },
	{ Mod4Mask,			XK_a, 	   spawn,	   SHCMD("st -e qalc") },
	{ Mod4Mask|ShiftMask,		XK_a,	   spawn,	   SHCMD("st -e calcurse") },
	{ Mod4Mask,			XK_u,	   spawn,	   SHCMD("st -e sys-update") },
        { Mod4Mask|ShiftMask,           XK_u,      spawn,        SHCMD("st -e navi-update") },
	{ Mod4Mask,			XK_n,	   spawn,          SHCMD("st -e navi-colors nmtui") },
	{ Mod4Mask,			XK_F8,	   spawn,          SHCMD("navi-bluetooth; pkill -RTMIN+20 dwmblocks") },
	{ Mod4Mask|ShiftMask,		XK_F8,	   spawn,          SHCMD("navi-bluetooth toggle; pkill -RTMIN+20 dwmblocks") },
	{ Mod4Mask|ShiftMask,		XK_F6,	   spawn,          SHCMD("night-light") },
	{ Mod4Mask,			XK_grave,  spawn,          SHCMD("dunstctl history-pop") },
	{ Mod4Mask|ShiftMask,		XK_grave,  spawn,          SHCMD("dunstctl close-all") },
	{ Mod4Mask|ControlMask,		XK_grave,  spawn,          SHCMD("dunstctl set-paused toggle; pkill -RTMIN+21 dwmblocks") },
	{ Mod4Mask,			XK_F12,    spawn,          SHCMD("torrents") },
	{ Mod4Mask|ShiftMask,		XK_F12,    spawn,          SHCMD("torrents toggle") },
	{ Mod4Mask|ShiftMask,		XK_n,	   spawn,	   SHCMD("st -e newsboat; pkill -RTMIN+6 dwmblocks") },
	{ Mod4Mask|ShiftMask,		XK_p,	   spawn,	   SHCMD("xdg-open http://localhost:631") },
	TAGKEYS(                        XK_1,                      0)
	TAGKEYS(                        XK_2,                      1)
	TAGKEYS(                        XK_3,                      2)
	TAGKEYS(                        XK_4,                      3)
	TAGKEYS(                        XK_5,                      4)
	TAGKEYS(                        XK_6,                      5)
	TAGKEYS(                        XK_7,                      6)
	TAGKEYS(                        XK_8,                      7)
	TAGKEYS(                        XK_9,                      8)
	{ MODKEY|ShiftMask,             XK_b,      togglebarpos,   {0} },
	{ MODKEY|ControlMask,           XK_b,      togglebarfloat, {0} },
	{ MODKEY|Mod1Mask,              XK_b,      toggletagicons, {0} },
	{ MODKEY|ShiftMask,             XK_b,      spawn,          SHCMD("navi-scale --popups") },
	{ MODKEY|ControlMask,           XK_b,      spawn,          SHCMD("navi-scale --popups") },
	{ MODKEY|ShiftMask,             XK_q,      spawn,          SHCMD("confirm-logout") },
};

/* button definitions */
/* click can be ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle, ClkClientWin, or ClkRootWin */
static const Button buttons[] = {
	/* click                event mask      button          function        argument */
	{ ClkLtSymbol,          0,              Button1,        setlayout,      {0} },
	{ ClkLtSymbol,          0,              Button3,        setlayout,      {.v = &layouts[2]} },
	{ ClkLtSymbol,          0,              Button4,        cyclelayout,    {.i = -1} },
	{ ClkLtSymbol,          0,              Button5,        cyclelayout,    {.i = +1} },
	{ ClkWinTitle,          0,              Button2,        zoom,           {0} },
	{ ClkWinTitle,          0,              Button4,        focusstack,     {.i = -1} },
	{ ClkWinTitle,          0,              Button5,        focusstack,     {.i = +1} },
	{ ClkStatusText,        0,              Button1,        sigstatusbar,   {.i = 1} },
        { ClkStatusText,        0,              Button2,        sigstatusbar,   {.i = 2} },
        { ClkStatusText,        0,              Button3,        sigstatusbar,   {.i = 3} },
        { ClkStatusText,        0,              Button4,        sigstatusbar,   {.i = 4} },
        { ClkStatusText,        0,              Button5,        sigstatusbar,   {.i = 5} },
        { ClkStatusText,        0,              6,              sigstatusbar,   {.i = 6} },
	{ ClkStatusText,        ShiftMask,      Button1,        sigstatusbar,   {.i = 6} },
	{ ClkStatusText,        MODKEY,         Button4,        sigstatusbar,   {.i = 14} },
	{ ClkStatusText,        MODKEY,         Button5,        sigstatusbar,   {.i = 15} },
	{ ClkClientWin,         MODKEY,         Button1,        movemouse,      {0} },
	{ ClkClientWin,         MODKEY,         Button2,        togglefloating, {0} },
	{ ClkClientWin,         MODKEY,         Button3,        resizemouse,    {0} },
	{ ClkTagBar,            0,              Button1,        view,           {0} },
	{ ClkTagBar,            0,              Button3,        toggleview,     {0} },
	{ ClkTagBar,            0,              Button4,        shiftview,      {.i = -1} },
	{ ClkTagBar,            0,              Button5,        shiftview,      {.i = +1} },
	{ ClkTagBar,            MODKEY,         Button1,        tag,            {0} },
	{ ClkTagBar,            MODKEY,         Button3,        toggletag,      {0} },
};

