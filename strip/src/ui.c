/* Three widget cards side by side, styled after iOS StandBy / widgets:
 * black background, rounded cards, system colours, sky-gradient weather. */
#include "ui.h"
#include "lvgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- layout ---------- */
#define MARGIN  24
#define GAP     24
#define CARD_W  ((SCREEN_W - 2 * MARGIN - 2 * GAP) / 3)   /* 501 */
#define CARD_H  (SCREEN_H - 2 * MARGIN)                   /* 552 */
#define PAD     36
#define INNER_W (CARD_W - 2 * PAD)                        /* 429 */
#define RADIUS  44

/* ---------- iOS dark-mode palette ---------- */
#define C_CARD      0x1C1C1E
#define C_LABEL     0xFFFFFF
#define C_SECONDARY 0x8E8E93
#define C_TERTIARY  0x636366
#define C_RED       0xFF453A
#define C_YELLOW    0xFFD60A
#define C_CLOUD     0xF2F2F7
#define C_CLOUD2    0xAEAEB2
#define C_RAIN      0x64D2FF

/* ---------- Material Icons code points ---------- */
#define ICON_SUN    0xE430
#define ICON_MOON   0xE3A6
#define ICON_CLOUD  0xE2BD
#define ICON_BOLT   0xEA0B
#define ICON_SNOW   0xEB3B
#define ICON_FOG    0xE3C7
#define ICON_LOC    0xE569

/* ---------- strings ---------- */
typedef struct {
    const char *wday[7], *mon[12];
    const char *week, *now, *tomorrow, *all_day, *no_more, *no_cal, *hl, *updated;
    const char *cond[12];
    const char *status[4];      /* indexed by ev_status_t */
} strings_t;

enum { T_CLEAR, T_MOSTLY_CLEAR, T_PARTLY, T_CLOUDY, T_FOG, T_DRIZZLE, T_RAIN, T_HEAVY_RAIN,
       T_SNOW, T_THUNDER, T_FREEZING, T_SHOWERS };

static const strings_t S_EN = {
    {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
    {"January", "February", "March", "April", "May", "June", "July", "August",
     "September", "October", "November", "December"},
    "Week", "Now", "TOMORROW", "All day", "No more events today", "No calendar set up",
    "H:%ld°  L:%ld°", "Updated",
    {"Clear", "Mostly Clear", "Partly Cloudy", "Cloudy", "Foggy", "Drizzle", "Rain",
     "Heavy Rain", "Snow", "Thunderstorm", "Freezing Rain", "Showers"},
    {"", "Busy", "Tentative", "Away"},
};
static const strings_t S_NL = {
    {"Zondag", "Maandag", "Dinsdag", "Woensdag", "Donderdag", "Vrijdag", "Zaterdag"},
    {"januari", "februari", "maart", "april", "mei", "juni", "juli", "augustus",
     "september", "oktober", "november", "december"},
    "Week", "Nu", "MORGEN", "Hele dag", "Geen afspraken meer vandaag", "Geen agenda ingesteld",
    "H:%ld°  L:%ld°", "Bijgewerkt",
    {"Helder", "Overwegend helder", "Half bewolkt", "Bewolkt", "Mist", "Motregen", "Regen",
     "Zware regen", "Sneeuw", "Onweer", "IJzel", "Buien"},
    {"", "Bezet", "Voorlopig", "Afwezig"},
};
static const strings_t *S = &S_EN;

/* ---------- weather codes ---------- */
typedef enum { K_CLEAR, K_PARTLY, K_CLOUDY, K_FOG, K_DRIZZLE, K_RAIN, K_SNOW, K_THUNDER } kind_t;

static kind_t wmo_kind(int code, int *text)
{
    int t; kind_t k;
    switch (code) {
    case 0:  k = K_CLEAR;  t = T_CLEAR; break;
    case 1:  k = K_CLEAR;  t = T_MOSTLY_CLEAR; break;
    case 2:  k = K_PARTLY; t = T_PARTLY; break;
    case 3:  k = K_CLOUDY; t = T_CLOUDY; break;
    case 45: case 48: k = K_FOG; t = T_FOG; break;
    case 51: case 53: case 55: k = K_DRIZZLE; t = T_DRIZZLE; break;
    case 56: case 57: case 66: case 67: k = K_RAIN; t = T_FREEZING; break;
    case 61: case 63: k = K_RAIN; t = T_RAIN; break;
    case 65: k = K_RAIN; t = T_HEAVY_RAIN; break;
    case 80: case 81: case 82: k = K_RAIN; t = T_SHOWERS; break;
    case 71: case 73: case 75: case 77: case 85: case 86: k = K_SNOW; t = T_SNOW; break;
    case 95: case 96: case 99: k = K_THUNDER; t = T_THUNDER; break;
    default: k = K_CLOUDY; t = T_CLOUDY; break;
    }
    if (text) *text = t;
    return k;
}

/* ---------- fonts (TTF from memory via tiny_ttf) ---------- */
static struct { int weight; void *data; size_t len; } g_ttf[5];   /* 400,500,600,700, icons(0) */
static struct { int weight, px; lv_font_t *font; } g_fonts[32];
static int g_nfonts;

static int load_file(const char *dir, const char *name, void **data, size_t *len)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "font missing: %s\n", path); return -1; }
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    *data = malloc(*len);
    size_t got = fread(*data, 1, *len, f);
    fclose(f);
    return got == *len ? 0 : -1;
}

/* weight 0 = icon font */
static const lv_font_t *font(int weight, int px)
{
    for (int i = 0; i < g_nfonts; i++)
        if (g_fonts[i].weight == weight && g_fonts[i].px == px) return g_fonts[i].font;
    for (int i = 0; i < 5; i++) {
        if (g_ttf[i].weight != weight || !g_ttf[i].data) continue;
        lv_font_t *f = lv_tiny_ttf_create_data_ex(g_ttf[i].data, g_ttf[i].len, px,
                                                  LV_FONT_KERNING_NORMAL, 256);
        if (f) f->fallback = &lv_font_montserrat_14;   /* missing glyph → small fallback, not a blank */
        if (g_nfonts < (int)(sizeof g_fonts / sizeof g_fonts[0]))
            g_fonts[g_nfonts++] = (typeof(g_fonts[0])){weight, px, f};
        return f;
    }
    return &lv_font_montserrat_14;
}

static void utf8(uint32_t cp, char out[5])
{
    if (cp < 0x80) { out[0] = (char)cp; out[1] = 0; }
    else if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); out[2] = 0; }
    else { out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
           out[2] = (char)(0x80 | (cp & 0x3F)); out[3] = 0; }
}

/* ---------- small helpers ---------- */
static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *card(lv_obj_t *parent, int idx)
{
    lv_obj_t *c = box(parent);
    lv_obj_set_size(c, CARD_W, CARD_H);
    lv_obj_set_pos(c, MARGIN + idx * (CARD_W + GAP), MARGIN);
    lv_obj_set_style_radius(c, RADIUS, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_clip_corner(c, true, 0);
    return c;
}

static lv_obj_t *text(lv_obj_t *parent, int weight, int px, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, "");          /* clear LVGL's default "Text" before switching to the icon font */
    lv_obj_set_style_text_font(l, font(weight, px), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static lv_obj_t *glyph(lv_obj_t *parent, uint32_t cp, int px, uint32_t color)
{
    char s[5];
    utf8(cp, s);
    lv_obj_t *l = text(parent, 0, px, color);
    lv_label_set_text(l, s);
    return l;
}

/* Multi-colour weather icon built from layered glyphs, roughly px x px. */
static void weather_icon(lv_obj_t *holder, int code, int is_day)
{
    lv_obj_clean(holder);
    int px = lv_obj_get_style_width(holder, 0);
    kind_t k = wmo_kind(code, NULL);
    uint32_t sky = is_day ? ICON_SUN : ICON_MOON;
    uint32_t skyc = is_day ? C_YELLOW : C_CLOUD;
    lv_obj_t *g;

    switch (k) {
    case K_CLEAR:
        g = glyph(holder, sky, px, skyc);
        lv_obj_align(g, LV_ALIGN_CENTER, 0, 0);
        return;
    case K_PARTLY:
        g = glyph(holder, sky, px * 62 / 100, skyc);
        lv_obj_align(g, LV_ALIGN_TOP_LEFT, 0, 0);
        g = glyph(holder, ICON_CLOUD, px * 80 / 100, C_CLOUD);
        lv_obj_align(g, LV_ALIGN_BOTTOM_RIGHT, 0, -px / 14);
        return;
    case K_CLOUDY:
        g = glyph(holder, ICON_CLOUD, px * 62 / 100, C_CLOUD2);
        lv_obj_align(g, LV_ALIGN_TOP_RIGHT, 0, px / 14);
        g = glyph(holder, ICON_CLOUD, px * 86 / 100, C_CLOUD);
        lv_obj_align(g, LV_ALIGN_BOTTOM_LEFT, 0, -px / 14);
        return;
    default:
        break;
    }

    /* Precipitation / fog / thunder: a cloud on top, something falling below. */
    g = glyph(holder, ICON_CLOUD, px * 80 / 100, k == K_THUNDER ? C_CLOUD2 : C_CLOUD);
    lv_obj_align(g, LV_ALIGN_TOP_MID, 0, -px / 20);

    if (k == K_FOG) {
        g = glyph(holder, ICON_FOG, px * 50 / 100, C_CLOUD2);
        lv_obj_align(g, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else if (k == K_THUNDER) {
        g = glyph(holder, ICON_BOLT, px * 46 / 100, C_YELLOW);
        lv_obj_align(g, LV_ALIGN_BOTTOM_MID, 0, px / 20);
    } else if (k == K_SNOW) {
        for (int i = 0; i < 2; i++) {
            g = glyph(holder, ICON_SNOW, px * 26 / 100, C_CLOUD);
            lv_obj_align(g, LV_ALIGN_BOTTOM_MID, (i ? 1 : -1) * px / 6, -px / 30);
        }
    } else {                                    /* drizzle: 2 drops, rain: 3 */
        int n = (k == K_DRIZZLE) ? 2 : 3;
        int w = px * 10 / 100 < 4 ? 4 : px * 10 / 100, h = px * 26 / 100;
        for (int i = 0; i < n; i++) {
            lv_obj_t *d = box(holder);
            lv_obj_set_size(d, w, h);
            lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(d, lv_color_hex(C_RAIN), 0);
            lv_obj_set_style_transform_pivot_x(d, w / 2, 0);
            lv_obj_set_style_transform_pivot_y(d, h / 2, 0);
            lv_obj_set_style_transform_rotation(d, 200, 0);   /* 20° */
            int x = (i - (n - 1) / 2.0) * (px * 22 / 100);
            lv_obj_align(d, LV_ALIGN_BOTTOM_MID, x, -px / 30);
        }
    }
}

/* ---------- widgets ---------- */
static struct {
    lv_obj_t *time, *date, *week;
} clk;

static struct {
    lv_obj_t *card, *place, *loc, *temp, *icon, *cond, *hl, *div;
    lv_obj_t *col[MAX_HOURS], *hour[MAX_HOURS], *hicon[MAX_HOURS], *htemp[MAX_HOURS];
} wx;

static struct {
    lv_obj_t *wday, *day, *month, *list, *updated;
} cal;
static int cfg_refresh_min = 15;

static void build_clock(lv_obj_t *scr)
{
    lv_obj_t *c = card(scr, 0);
    clk.time = text(c, 700, 168, C_LABEL);
    lv_obj_set_style_text_letter_space(clk.time, -6, 0);
    lv_obj_align(clk.time, LV_ALIGN_CENTER, 0, -36);
    clk.date = text(c, 500, 34, C_SECONDARY);
    lv_obj_align(clk.date, LV_ALIGN_CENTER, 0, 84);
    clk.week = text(c, 600, 22, C_TERTIARY);
    lv_obj_align(clk.week, LV_ALIGN_BOTTOM_MID, 0, -PAD);
}

static void build_weather(lv_obj_t *scr, const config_t *cfg)
{
    lv_obj_t *c = wx.card = card(scr, 1);
    lv_obj_set_style_bg_grad_dir(c, LV_GRAD_DIR_VER, 0);

    wx.place = text(c, 600, 30, C_LABEL);
    lv_label_set_text(wx.place, cfg->place);
    lv_obj_set_pos(wx.place, PAD, 32);
    wx.loc = glyph(c, ICON_LOC, 24, C_LABEL);

    wx.temp = text(c, 400, 132, C_LABEL);
    lv_obj_set_style_text_letter_space(wx.temp, -4, 0);
    lv_obj_set_pos(wx.temp, PAD - 6, 66);

    wx.icon = box(c);
    lv_obj_set_size(wx.icon, 116, 116);
    lv_obj_set_pos(wx.icon, CARD_W - PAD - 116, 44);

    wx.cond = text(c, 600, 28, C_LABEL);
    lv_obj_set_pos(wx.cond, PAD, 236);
    wx.hl = text(c, 500, 26, C_LABEL);
    lv_obj_set_style_text_opa(wx.hl, LV_OPA_80, 0);
    lv_obj_set_pos(wx.hl, PAD, 274);

    wx.div = box(c);
    lv_obj_set_size(wx.div, INNER_W, 2);
    lv_obj_set_pos(wx.div, PAD, 334);
    lv_obj_set_style_bg_opa(wx.div, LV_OPA_30, 0);
    lv_obj_set_style_bg_color(wx.div, lv_color_hex(C_LABEL), 0);

    int cw = INNER_W / MAX_HOURS;
    for (int i = 0; i < MAX_HOURS; i++) {
        lv_obj_t *col = wx.col[i] = box(c);
        lv_obj_set_size(col, cw, 180);
        lv_obj_set_pos(col, PAD + i * cw, 352);
        wx.hour[i] = text(col, 600, 22, C_LABEL);
        lv_obj_set_style_text_opa(wx.hour[i], LV_OPA_80, 0);
        lv_obj_align(wx.hour[i], LV_ALIGN_TOP_MID, 0, 0);
        wx.hicon[i] = box(col);
        lv_obj_set_size(wx.hicon[i], 50, 50);
        lv_obj_align(wx.hicon[i], LV_ALIGN_TOP_MID, 0, 46);
        wx.htemp[i] = text(col, 600, 26, C_LABEL);
        lv_obj_align(wx.htemp[i], LV_ALIGN_TOP_MID, 4, 116);
    }
}

static void build_calendar(lv_obj_t *scr)
{
    lv_obj_t *c = card(scr, 2);
    cal.wday = text(c, 700, 24, C_RED);
    lv_obj_set_pos(cal.wday, PAD, 34);
    cal.day = text(c, 500, 92, C_LABEL);
    lv_obj_set_style_text_letter_space(cal.day, -3, 0);
    lv_obj_set_pos(cal.day, PAD - 4, 58);
    cal.month = text(c, 600, 26, C_SECONDARY);
    cal.updated = text(c, 500, 20, C_SECONDARY);            /* "Updated 08:45" when data is old */
    lv_obj_align(cal.updated, LV_ALIGN_TOP_RIGHT, -PAD, 38);
    lv_label_set_text(cal.updated, "");
    cal.list = box(c);
    lv_obj_set_size(cal.list, INNER_W, CARD_H - 186 - 24);
    lv_obj_set_pos(cal.list, PAD, 186);
}

/* ---------- public ---------- */
int ui_init(const config_t *c)
{
    if (!strcmp(c->lang, "nl")) S = &S_NL;
    cfg_refresh_min = c->refresh_min;
    static const struct { int w; const char *f; } files[] = {
        {400, "inter-400.ttf"}, {500, "inter-500.ttf"}, {600, "inter-600.ttf"},
        {700, "inter-700.ttf"}, {0, "MaterialIcons-Regular.ttf"},
    };
    for (int i = 0; i < 5; i++) {
        g_ttf[i].weight = files[i].w;
        if (load_file(c->assets, files[i].f, &g_ttf[i].data, &g_ttf[i].len)) return -1;
    }

    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    build_clock(scr);
    build_weather(scr, c);
    build_calendar(scr);
    return 0;
}

void ui_set_time(time_t now)
{
    struct tm t;
    localtime_r(&now, &t);
    char buf[64], wk[8];
    strftime(buf, sizeof buf, "%H:%M", &t);
    lv_label_set_text(clk.time, buf);
    snprintf(buf, sizeof buf, "%s %d %s", S->wday[t.tm_wday], t.tm_mday, S->mon[t.tm_mon]);
    lv_label_set_text(clk.date, buf);
    strftime(wk, sizeof wk, "%V", &t);
    lv_label_set_text_fmt(clk.week, "%s %d", S->week, atoi(wk));

    /* calendar header */
    char up[32];
    snprintf(up, sizeof up, "%s", S->wday[t.tm_wday]);
    for (char *p = up; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
    lv_label_set_text(cal.wday, up);
    lv_label_set_text_fmt(cal.day, "%d", t.tm_mday);
    lv_label_set_text(cal.month, S->mon[t.tm_mon]);
    lv_obj_align_to(cal.month, cal.day, LV_ALIGN_OUT_RIGHT_BOTTOM, 14, -18);
}

static void sky_gradient(kind_t k, int is_day, uint32_t *top, uint32_t *bot)
{
    if (!is_day) {
        if (k == K_CLEAR || k == K_PARTLY) { *top = 0x0E1B3D; *bot = 0x2A3B68; }
        else { *top = 0x1F2733; *bot = 0x3A4554; }
        return;
    }
    switch (k) {
    case K_CLEAR:  *top = 0x2F7FD8; *bot = 0x5AA7EE; break;
    case K_PARTLY: *top = 0x3F7FC4; *bot = 0x77A6D6; break;
    case K_SNOW:   *top = 0x6F8BA6; *bot = 0x9DB2C7; break;
    case K_CLOUDY: case K_FOG: *top = 0x5E7186; *bot = 0x8796A8; break;
    default:       *top = 0x435468; *bot = 0x667789; break;
    }
}

void ui_set_weather(const weather_t *w)
{
    if (!w->valid) {
        lv_label_set_text(wx.temp, "--°");
        lv_label_set_text(wx.cond, w->err[0] ? w->err : "…");
        return;
    }
    int t;
    kind_t k = wmo_kind(w->code, &t);
    uint32_t top, bot;
    sky_gradient(k, w->is_day, &top, &bot);
    lv_obj_set_style_bg_color(wx.card, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(wx.card, lv_color_hex(bot), 0);

    lv_obj_align_to(wx.loc, wx.place, LV_ALIGN_OUT_RIGHT_MID, 8, 2);
    lv_label_set_text_fmt(wx.temp, "%ld°", lround(w->temp));
    lv_label_set_text(wx.cond, S->cond[t]);
    lv_label_set_text_fmt(wx.hl, S->hl, lround(w->tmax), lround(w->tmin));
    weather_icon(wx.icon, w->code, w->is_day);

    /* Column 0 is "Now", then the next hours (like iOS). */
    lv_label_set_text(wx.hour[0], S->now);
    lv_label_set_text_fmt(wx.htemp[0], "%ld°", lround(w->temp));
    weather_icon(wx.hicon[0], w->code, w->is_day);
    for (int i = 1; i < MAX_HOURS; i++) {
        int h = i - 1;
        if (h >= w->nh) { lv_obj_add_flag(wx.col[i], LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_remove_flag(wx.col[i], LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(wx.hour[i], "%02d", w->hours[h].hour);
        lv_label_set_text_fmt(wx.htemp[i], "%ld°", lround(w->hours[h].temp));
        weather_icon(wx.hicon[i], w->hours[h].code, w->hours[h].is_day);
    }
}

static void fmt_hm(time_t t, char *buf, size_t n)
{
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(buf, n, "%H:%M", &tm);
}

static int event_row(lv_obj_t *list, int y, const event_t *e)
{
    lv_obj_t *bar = box(list);
    lv_obj_set_size(bar, 6, 56);
    lv_obj_set_pos(bar, 0, y + 2);
    lv_obj_set_style_radius(bar, 3, 0);
    if (e->status == EV_TENTATIVE) {           /* hollow bar, like Outlook's tentative */
        lv_obj_set_style_border_width(bar, 2, 0);
        lv_obj_set_style_border_color(bar, lv_color_hex(e->color), 0);
    } else {
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(e->color), 0);
    }

    char range[32];
    if (e->all_day) snprintf(range, sizeof range, "%s", S->all_day);
    else {
        char a[8], b[8];
        fmt_hm(e->start, a, sizeof a);
        fmt_hm(e->end, b, sizeof b);
        snprintf(range, sizeof range, "%s – %s", a, b);
    }

    /* Free/busy-only events have no title: show the time big, the status small. */
    int fb = e->status != EV_NORMAL;
    lv_obj_t *title = text(list, 600, 27, C_LABEL);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(title, INNER_W - 22);
    /* LONG_DOT only truncates at a fixed height; without it long titles wrap onto the time line. */
    lv_obj_set_height(title, lv_font_get_line_height(lv_obj_get_style_text_font(title, 0)));
    lv_label_set_text(title, fb ? range : (e->title[0] ? e->title : "(no title)"));
    lv_obj_set_pos(title, 22, y - 2);

    lv_obj_t *sub = text(list, 400, 23, C_SECONDARY);
    lv_label_set_text(sub, fb ? S->status[e->status] : range);
    lv_obj_set_pos(sub, 22, y + 32);
    return 78;
}

void ui_set_calendar(const calendar_t *c, time_t now)
{
    lv_obj_clean(cal.list);
    int h = lv_obj_get_style_height(cal.list, 0), y = 0, shown_today = 0, tomorrow_hdr = 0;

    struct tm t;
    localtime_r(&now, &t);
    t.tm_hour = 0; t.tm_min = 0; t.tm_sec = 0; t.tm_isdst = -1;
    t.tm_mday += 1;
    time_t tomorrow = mktime(&t);

    /* Shown only when the newest data is old (calendar server unreachable, data from the cache). */
    int stale_after = 3 * (cfg_refresh_min > 0 ? cfg_refresh_min : 15) * 60;
    if (stale_after < 3600) stale_after = 3600;
    if (c->valid && c->updated && now - c->updated > stale_after) {
        struct tm u, n;
        localtime_r(&c->updated, &u);
        localtime_r(&now, &n);
        if (u.tm_year == n.tm_year && u.tm_yday == n.tm_yday)
            lv_label_set_text_fmt(cal.updated, "%s %02d:%02d", S->updated, u.tm_hour, u.tm_min);
        else
            lv_label_set_text_fmt(cal.updated, "%s %d %.3s", S->updated, u.tm_mday, S->mon[u.tm_mon]);
    } else {
        lv_label_set_text(cal.updated, "");
    }
    lv_obj_align(cal.updated, LV_ALIGN_TOP_RIGHT, -PAD, 38);

    if (!c->valid || c->n == 0) {
        lv_obj_t *l = text(cal.list, 500, 26, C_SECONDARY);
        lv_label_set_text(l, !c->valid ? (c->err[0] ? c->err : S->no_cal) : S->no_more);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(l, INNER_W);
        return;
    }

    for (int i = 0; i < c->n; i++) {
        const event_t *e = &c->ev[i];
        if (e->end <= now) continue;                       /* already over */
        int is_tomorrow = e->start >= tomorrow;   /* earlier starts that still run count as today */
        if (is_tomorrow && !tomorrow_hdr) {
            if (!shown_today) {
                lv_obj_t *l = text(cal.list, 500, 24, C_SECONDARY);
                lv_label_set_text(l, S->no_more);
                lv_obj_set_pos(l, 0, y);
                y += 46;
            }
            if (y + 34 + 78 > h) break;
            lv_obj_t *hd = text(cal.list, 700, 20, C_SECONDARY);
            lv_label_set_text(hd, S->tomorrow);
            lv_obj_set_pos(hd, 0, y + 4);
            y += 40;
            tomorrow_hdr = 1;
        }
        if (y + 70 > h) break;
        y += event_row(cal.list, y, e);
        if (!is_tomorrow) shown_today++;
    }
    if (y == 0) {
        lv_obj_t *l = text(cal.list, 500, 26, C_SECONDARY);
        lv_label_set_text(l, S->no_more);
    }
}
