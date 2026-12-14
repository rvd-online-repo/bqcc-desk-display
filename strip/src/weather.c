#include "model.h"
#include "cjson/cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double jnum(cJSON *o, const char *k)
{
    cJSON *v = o ? cJSON_GetObjectItem(o, k) : NULL;
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

static double jarr(cJSON *o, const char *k, int i)
{
    cJSON *v = o ? cJSON_GetArrayItem(cJSON_GetObjectItem(o, k), i) : NULL;
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

static const char *jstr_at(cJSON *arr, int i)
{
    cJSON *v = cJSON_GetArrayItem(arr, i);
    return cJSON_IsString(v) ? v->valuestring : "";
}

/* Open-Meteo: free, no API key. Times come back in the location's local time
 * ("2026-12-01T14:00") because of timezone=auto. */
int weather_fetch(const config_t *c, weather_t *w)
{
    char url[512];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,weather_code,is_day"
             "&hourly=temperature_2m,weather_code,is_day"
             "&daily=temperature_2m_max,temperature_2m_min"
             "&timezone=auto&forecast_days=2",
             c->lat, c->lon);

    weather_t out = {0};
    char *body = net_fetch(url, NULL, out.err, sizeof out.err);
    if (!body) { *w = out; return -1; }

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) { snprintf(w->err, sizeof w->err, "bad JSON"); w->valid = 0; return -1; }

    cJSON *cur = cJSON_GetObjectItem(root, "current");
    cJSON *hourly = cJSON_GetObjectItem(root, "hourly");
    cJSON *daily = cJSON_GetObjectItem(root, "daily");
    if (!cur || !hourly || !daily) { cJSON_Delete(root); snprintf(w->err, sizeof w->err, "missing fields"); w->valid = 0; return -1; }

    out.temp   = jnum(cur, "temperature_2m");
    out.code   = (int)jnum(cur, "weather_code");
    out.is_day = (int)jnum(cur, "is_day");
    out.tmax   = jarr(daily, "temperature_2m_max", 0);
    out.tmin   = jarr(daily, "temperature_2m_min", 0);

    /* Find the current hour in the hourly arrays, then take the next hours. */
    cJSON *ct = cJSON_GetObjectItem(cur, "time");
    const char *now = cJSON_IsString(ct) ? ct->valuestring : "";   /* "YYYY-MM-DDTHH:MM" */
    cJSON *times = cJSON_GetObjectItem(hourly, "time");
    int n = cJSON_GetArraySize(times), idx = -1;
    for (int i = 0; i < n && strlen(now) >= 13; i++)
        if (!strncmp(jstr_at(times, i), now, 13)) { idx = i; break; }
    for (int k = 1; idx >= 0 && k <= MAX_HOURS && idx + k < n; k++) {
        const char *t = jstr_at(times, idx + k);
        out.hours[out.nh].hour   = strlen(t) >= 13 ? atoi(t + 11) : 0;
        out.hours[out.nh].temp   = jarr(hourly, "temperature_2m", idx + k);
        out.hours[out.nh].code   = (int)jarr(hourly, "weather_code", idx + k);
        out.hours[out.nh].is_day = (int)jarr(hourly, "is_day", idx + k);
        out.nh++;
    }
    cJSON_Delete(root);
    out.valid = 1;
    *w = out;
    return 0;
}

void weather_mock(weather_t *w)
{
    static const struct { double t; int code, day; } h[MAX_HOURS] = {
        {8.4, 2, 1}, {8.1, 3, 1}, {7.6, 61, 0}, {6.9, 63, 0}, {6.2, 3, 0},
    };
    memset(w, 0, sizeof *w);
    w->valid = 1;
    w->temp = 8.6; w->code = 2; w->is_day = 1;
    w->tmax = 9.4; w->tmin = 3.1;
    w->nh = MAX_HOURS;
    for (int i = 0; i < MAX_HOURS; i++) {
        w->hours[i].hour = 15 + i;
        w->hours[i].temp = h[i].t;
        w->hours[i].code = h[i].code;
        w->hours[i].is_day = h[i].day;
    }
}
