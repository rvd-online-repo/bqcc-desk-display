#ifndef STRIP_MODEL_H
#define STRIP_MODEL_H

#include <stdint.h>
#include <time.h>

#define MAX_CALENDARS 8
#define MAX_EVENTS    64
#define MAX_HOURS     5

typedef struct {
    double lat, lon;
    char place[64];
    char lang[4];                 /* "en" or "nl" */
    char assets[256];             /* directory with the .ttf files */
    int refresh_min;
    int ncal;
    struct { uint32_t color; char url[512]; } cal[MAX_CALENDARS];
    char ca_file[256];            /* CA bundle for https (empty: libcurl default) */
    char pin_url[256];            /* URLs starting with this use public-key pinning ... */
    char pin[128];                /* ... against this "sha256//<base64>" key (self-signed LAN server) */
    char cache_dir[256];          /* keep the last good .ics per calendar here (empty: no cache) */
} config_t;

typedef struct {
    int valid;
    double temp, tmax, tmin;
    int code, is_day;             /* WMO weather code, 1 = daytime */
    int nh;
    struct { int hour; double temp; int code, is_day; } hours[MAX_HOURS];
    char err[128];
} weather_t;

/* Free/busy-only feeds (e.g. Outlook "availability only") have no real titles. */
typedef enum { EV_NORMAL, EV_BUSY, EV_TENTATIVE, EV_AWAY } ev_status_t;

typedef struct {
    time_t start, end;
    int all_day;
    ev_status_t status;
    uint32_t color;
    char title[128];
} event_t;

typedef struct {
    int valid;
    int n;
    event_t ev[MAX_EVENTS];
    char err[128];
    time_t updated;               /* oldest last-successful download of the calendars shown (0: unknown) */
} calendar_t;

/* config.c */
void config_defaults(config_t *c);
int  config_load(config_t *c, const char *path);

/* net.c */
void net_configure(const config_t *c);
char *net_fetch(const char *url, size_t *len, char *err, size_t errlen);

/* weather.c */
int  weather_fetch(const config_t *c, weather_t *w);
void weather_mock(weather_t *w);

/* calendar.c */
int  calendar_fetch(const config_t *c, calendar_t *cal, time_t now);
void calendar_mock(calendar_t *cal, time_t now);

#endif
