/* user and group to drop privileges to */
static const char *user  = "nobody";
static const char *group = "nobody";

/* colors; Navi's theme replaces these at lock time */
static const char *colorname[NUMCOLS] = {
	[INIT] =   "#8b9ab8",   /* line under the prompt */
	[INPUT] =  "#b8567f",   /* line while typing */
	[FAILED] = "#cc3333",   /* wrong password */
};
static const char *text_color = "#e8eaf0";
static const char *dim_color = "#8b9ab8";
static const char *base_color = "#0d0d12";

static const char *message = "Enter password";
static const char *failmessage = "Wrong password";

static const char *clock_font = "JetBrainsMono Nerd Font Propo:size=56";
static const char *date_font = "JetBrainsMono Nerd Font Propo:size=15";
static const char *prompt_font = "JetBrainsMono Nerd Font Propo:size=13";

/* background blur: the screen is shrunk by blur_scale, blurred, then enlarged */
static const int blur_scale = 10;
static const int blur_radius = 8;
/* how much of the theme's background color is laid over the blur (0-255) */
static const int darken = 100;
