#include "model.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof *c);
    c->lat = 52.3676;             /* Amsterdam, a generic default: set your own in strip.conf */
    c->lon = 4.9041;
    snprintf(c->place, sizeof c->place, "Amsterdam");
    snprintf(c->lang, sizeof c->lang, "en");
    snprintf(c->assets, sizeof c->assets, "third_party/fonts");
    c->refresh_min = 15;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

/* key = value lines, '#' comments. "calendar = #RRGGBB <url-or-path>" may repeat. */
int config_load(config_t *c, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        char *s = trim(line);
        if (!*s || *s == '#') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        if (!strcmp(k, "lat")) c->lat = atof(v);
        else if (!strcmp(k, "lon")) c->lon = atof(v);
        else if (!strcmp(k, "place")) snprintf(c->place, sizeof c->place, "%s", v);
        else if (!strcmp(k, "lang")) snprintf(c->lang, sizeof c->lang, "%s", v);
        else if (!strcmp(k, "assets")) snprintf(c->assets, sizeof c->assets, "%s", v);
        else if (!strcmp(k, "ca_file")) snprintf(c->ca_file, sizeof c->ca_file, "%s", v);
        else if (!strcmp(k, "pin_url")) snprintf(c->pin_url, sizeof c->pin_url, "%s", v);
        else if (!strcmp(k, "cache_dir")) snprintf(c->cache_dir, sizeof c->cache_dir, "%s", v);
        else if (!strcmp(k, "pin")) snprintf(c->pin, sizeof c->pin, "%s", v);
        else if (!strcmp(k, "refresh_min")) c->refresh_min = atoi(v) > 0 ? atoi(v) : 15;
        else if (!strcmp(k, "calendar") && c->ncal < MAX_CALENDARS) {
            uint32_t color = 0x0A84FF;
            if (*v == '#') {
                color = (uint32_t)strtoul(v + 1, &v, 16);
                v = trim(v);
            }
            c->cal[c->ncal].color = color;
            snprintf(c->cal[c->ncal].url, sizeof c->cal[c->ncal].url, "%s", v);
            c->ncal++;
        }
    }
    fclose(f);
    return 0;
}
