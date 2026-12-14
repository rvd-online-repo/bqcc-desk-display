/* desk strip: clock / weather / calendar on a 1600x600 screen.
 *
 *   strip [--config strip.conf] [--assets DIR]          live (SDL window or /dev/fb0)
 *   strip --snapshot out.ppm [--mock] [--at "YYYY-MM-DD HH:MM"]   render one frame to a file
 */
#include "lvgl.h"
#include "model.h"
#include "ui.h"
#ifndef STRIP_NO_CURL
#include <curl/curl.h>
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint32_t tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

/* ---------- background refresh ---------- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static config_t g_cfg;
static weather_t g_wx;
static calendar_t g_cal;
static int g_dirty;

static void *refresher(void *arg)
{
    /* At boot Wi-Fi and NTP time usually aren't ready yet: after a failed fetch, retry
       after 20 s, doubling up to 5 min (never longer than the normal refresh interval). */
    unsigned retry = 20;
    for (;;) {
        weather_t w; calendar_t c;
        if (time(NULL) < 1704067200) {                 /* before 2024: clock not set yet (no NTP) */
            sleep(5);
            continue;
        }
        weather_fetch(&g_cfg, &w);
        int cal_fresh = calendar_fetch(&g_cfg, &c, time(NULL)) == 0;
        if (!w.valid) fprintf(stderr, "weather: %s\n", w.err);
        if (c.err[0]) fprintf(stderr, "calendar: %s\n", c.err);
        pthread_mutex_lock(&g_lock);
        if (w.valid || !g_wx.valid) g_wx = w;          /* keep last good data on errors */
        if (c.valid || !g_cal.valid) g_cal = c;
        g_dirty = 1;
        pthread_mutex_unlock(&g_lock);
        unsigned wait = (unsigned)g_cfg.refresh_min * 60;
        if (!w.valid || !cal_fresh) {                 /* incl. calendars shown from the cache */
            if (retry < wait) wait = retry;
            retry = retry * 2 > 300 ? 300 : retry * 2;
        } else {
            retry = 20;
        }
        sleep(wait);
    }
    return NULL;
}

/* ---------- snapshot ---------- */
static uint32_t g_fb[SCREEN_W * SCREEN_H];

static void flush_noop(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    lv_display_flush_ready(d);
}

static int write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint32_t p = g_fb[i];                          /* XRGB8888 */
        unsigned char rgb[3] = {(p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    return 0;
}

static time_t parse_at(const char *s)
{
    struct tm t = {0};
    if (sscanf(s, "%d-%d-%d %d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min) != 5) return 0;
    t.tm_year -= 1900; t.tm_mon -= 1; t.tm_isdst = -1;
    return mktime(&t);
}

int main(int argc, char **argv)
{
    const char *cfg_path = NULL, *snapshot = NULL, *at = NULL, *assets = NULL;
    int mock = 0, rotate = 0;
    (void)rotate;                                      /* used by the fbdev backend only */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--config") && i + 1 < argc) cfg_path = argv[++i];
        else if (!strcmp(argv[i], "--snapshot") && i + 1 < argc) snapshot = argv[++i];
        else if (!strcmp(argv[i], "--at") && i + 1 < argc) at = argv[++i];
        else if (!strcmp(argv[i], "--assets") && i + 1 < argc) assets = argv[++i];
        else if (!strcmp(argv[i], "--mock")) mock = 1;
        else if (!strcmp(argv[i], "--rotate") && i + 1 < argc) rotate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-calendar")) mock = -1;
        else { fprintf(stderr, "usage: %s [--config F] [--assets DIR] [--snapshot OUT.ppm] [--mock] [--at \"YYYY-MM-DD HH:MM\"] [--rotate 0|90|180|270]\n", argv[0]); return 2; }
    }

    config_defaults(&g_cfg);
    if (cfg_path && config_load(&g_cfg, cfg_path)) fprintf(stderr, "config %s not found, using defaults\n", cfg_path);
    net_configure(&g_cfg);
    if (assets) snprintf(g_cfg.assets, sizeof g_cfg.assets, "%s", assets);

#ifndef STRIP_NO_CURL
    curl_global_init(CURL_GLOBAL_DEFAULT);
#endif
    lv_init();
    lv_tick_set_cb(tick_ms);

    time_t now = at ? parse_at(at) : time(NULL);
    if (!now) { fprintf(stderr, "bad --at value\n"); return 2; }

    if (mock == -1) {                                  /* --dump-calendar: print today + tomorrow */
        static const char *st[] = {"", "busy", "tentative", "away"};
        calendar_fetch(&g_cfg, &g_cal, now);
        if (g_cal.err[0]) fprintf(stderr, "calendar: %s\n", g_cal.err);
        for (int i = 0; i < g_cal.n; i++) {
            const event_t *e = &g_cal.ev[i];
            char a[32], b[16];
            strftime(a, sizeof a, "%a %d %b %H:%M", localtime(&e->start));
            strftime(b, sizeof b, "%H:%M", localtime(&e->end));
            printf("%s – %s  %-9s %s%s\n", a, b, st[e->status], e->all_day ? "[all day] " : "",
                   e->status ? "" : e->title);
        }
        printf("%d events\n", g_cal.n);
        return 0;
    }

    if (snapshot) {
        lv_display_t *d = lv_display_create(SCREEN_W, SCREEN_H);
        lv_display_set_color_format(d, LV_COLOR_FORMAT_XRGB8888);
        lv_display_set_buffers(d, g_fb, NULL, sizeof g_fb, LV_DISPLAY_RENDER_MODE_DIRECT);
        lv_display_set_flush_cb(d, flush_noop);
        if (ui_init(&g_cfg)) return 1;
        if (mock) { weather_mock(&g_wx); calendar_mock(&g_cal, now); }
        else {
            weather_fetch(&g_cfg, &g_wx);
            calendar_fetch(&g_cfg, &g_cal, now);
            if (!g_wx.valid) fprintf(stderr, "weather: %s\n", g_wx.err);
        }
        ui_set_time(now);
        ui_set_weather(&g_wx);
        ui_set_calendar(&g_cal, now);
        lv_refr_now(d);
        if (write_ppm(snapshot)) { perror(snapshot); return 1; }
        printf("wrote %s\n", snapshot);
        return 0;
    }

#if defined(STRIP_SDL)
    lv_sdl_window_create(SCREEN_W, SCREEN_H);
    lv_sdl_mouse_create();
#elif defined(STRIP_FBDEV)
    lv_display_t *d = lv_linux_fbdev_create();
    lv_linux_fbdev_set_file(d, "/dev/fb0");
    /* The panel is 600x1600 portrait; the unit stands landscape. LVGL rotates in software. */
    lv_display_set_rotation(d, rotate == 90 ? LV_DISPLAY_ROTATION_90 : rotate == 180 ? LV_DISPLAY_ROTATION_180 :
                               rotate == 270 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_0);
    lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0");
#endif
    if (ui_init(&g_cfg)) return 1;
    ui_set_time(now);
    weather_t empty_w = {0};
    calendar_t empty_c = {0};
    ui_set_weather(&empty_w);
    ui_set_calendar(&empty_c, now);

    if (mock) {                                        /* sample data, no fetching */
        weather_mock(&g_wx);
        calendar_mock(&g_cal, now);
        g_dirty = 1;
    } else {
        pthread_t th;
        pthread_create(&th, NULL, refresher, NULL);
    }

    int last_min = -1;
    for (;;) {
        uint32_t wait = lv_timer_handler();
        now = time(NULL);
        struct tm t;
        localtime_r(&now, &t);
        int redraw_cal = 0;
        if (t.tm_min != last_min) { last_min = t.tm_min; ui_set_time(now); redraw_cal = 1; }
        pthread_mutex_lock(&g_lock);
        if (g_dirty) { g_dirty = 0; ui_set_weather(&g_wx); redraw_cal = 1; }
        if (redraw_cal) ui_set_calendar(&g_cal, now);
        pthread_mutex_unlock(&g_lock);
        usleep((wait < 5 ? 5 : wait > 50 ? 50 : wait) * 1000);
    }
}
