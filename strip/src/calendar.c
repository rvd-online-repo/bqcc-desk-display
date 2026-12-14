/* iCalendar (.ics) reader for the calendar card.
 *
 * Handles what Outlook/Exchange, iCloud and Google feeds actually use:
 * - VEVENT with DTSTART/DTEND, all-day (VALUE=DATE), UTC ("Z") and TZID times
 * - TZID with Windows names ("W. Europe Standard Time") or IANA names, with EU/US DST rules
 * - RRULE: DAILY/WEEKLY/MONTHLY/YEARLY, INTERVAL, UNTIL, COUNT, BYDAY (incl. 1MO/-1FR),
 *   BYMONTHDAY, BYMONTH, WKST
 * - EXDATE (cancelled occurrences) and RECURRENCE-ID (moved/changed occurrences)
 * - STATUS:CANCELLED and free time are skipped
 * - free/busy-only feeds: SUMMARY "Busy"/"Tentative"/"Away" → event status, no title
 * Only today and tomorrow are expanded. */
#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

/* ---------- civil date arithmetic (days since 1970-01-01, no time zones) ---------- */
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static void civil_from_days(long z, int *y, int *m, int *d)
{
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned mm = mp < 10 ? mp + 3 : mp - 9;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)mm;
    *y = (int)((long)yoe + era * 400 + (mm <= 2));
}

static int weekday(long days) { return (int)(((days % 7) + 11) % 7); }   /* 0 = Sunday */

static int days_in_month(int y, int m)
{
    static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return (m == 2 && leap) ? 29 : dm[m - 1];
}

/* n-th weekday wd of a month (n < 0 counts from the end), as a day number */
static long nth_wday(int y, int m, int wd, int n)
{
    if (n > 0) {
        long first = days_from_civil(y, m, 1);
        return first + (wd - weekday(first) + 7) % 7 + 7 * (n - 1);
    }
    long last = days_from_civil(y, m, days_in_month(y, m));
    return last - (weekday(last) - wd + 7) % 7 - 7 * (-n - 1);
}

/* ---------- time zones ---------- */
enum { DST_NONE, DST_EU, DST_US };
static const struct { const char *name; int std; int rule; } ZONES[] = {
    {"W. Europe Standard Time", 3600, DST_EU},   {"Romance Standard Time", 3600, DST_EU},
    {"Central Europe Standard Time", 3600, DST_EU}, {"Central European Standard Time", 3600, DST_EU},
    {"GMT Standard Time", 0, DST_EU},            {"FLE Standard Time", 7200, DST_EU},
    {"GTB Standard Time", 7200, DST_EU},         {"E. Europe Standard Time", 7200, DST_EU},
    {"Eastern Standard Time", -18000, DST_US},   {"Central Standard Time", -21600, DST_US},
    {"Mountain Standard Time", -25200, DST_US},  {"Pacific Standard Time", -28800, DST_US},
    {"UTC", 0, DST_NONE},                        {"Coordinated Universal Time", 0, DST_NONE},
    {"Europe/Amsterdam", 3600, DST_EU}, {"Europe/Berlin", 3600, DST_EU}, {"Europe/Paris", 3600, DST_EU},
    {"Europe/Brussels", 3600, DST_EU},  {"Europe/Stockholm", 3600, DST_EU}, {"Europe/Copenhagen", 3600, DST_EU},
    {"Europe/London", 0, DST_EU},       {"Europe/Helsinki", 7200, DST_EU},
    {"America/New_York", -18000, DST_US}, {"America/Chicago", -21600, DST_US},
    {"America/Denver", -25200, DST_US},   {"America/Los_Angeles", -28800, DST_US},
};
#define NZONES ((int)(sizeof ZONES / sizeof ZONES[0]))

static int zone_find(const char *name)
{
    for (int i = 0; i < NZONES; i++)
        if (!strcmp(ZONES[i].name, name)) return i;
    return -1;   /* unknown: treated as device-local time */
}

static long long civil_secs(int y, int mo, int d, int h, int mi, int s)
{
    return (long long)days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

static time_t zone_to_utc(int z, int y, int mo, int d, int h, int mi, int s)
{
    int std = ZONES[z].std;
    long long u = civil_secs(y, mo, d, h, mi, s) - std;
    if (ZONES[z].rule == DST_EU) {          /* last Sun Mar 01:00 UTC → last Sun Oct 01:00 UTC */
        long long a = (long long)nth_wday(y, 3, 0, -1) * 86400 + 3600;
        long long b = (long long)nth_wday(y, 10, 0, -1) * 86400 + 3600;
        if (u >= a && u < b) u -= 3600;
    } else if (ZONES[z].rule == DST_US) {   /* 2nd Sun Mar 02:00 local → 1st Sun Nov 02:00 local */
        long long a = (long long)nth_wday(y, 3, 0, 2) * 86400 + 7200 - std;
        long long b = (long long)nth_wday(y, 11, 0, 1) * 86400 + 7200 - (std + 3600);
        if (u >= a && u < b) u -= 3600;
    }
    return (time_t)u;
}

/* ---------- ICS date-times ---------- */
typedef struct { int y, mo, d, h, mi, s, date_only, utc, zone, ok; } dt_t;

static dt_t parse_dt(const char *params, const char *v)
{
    dt_t t = {0};
    t.zone = -1;
    if (sscanf(v, "%4d%2d%2d", &t.y, &t.mo, &t.d) != 3) return t;
    t.ok = 1;
    if (v[8] == 'T') {
        sscanf(v + 9, "%2d%2d%2d", &t.h, &t.mi, &t.s);
        t.utc = strchr(v + 9, 'Z') != NULL;
    } else t.date_only = 1;
    const char *tz = params ? strstr(params, "TZID=") : NULL;
    if (tz && !t.utc && !t.date_only) {
        char name[96];
        tz += 5;
        if (*tz == '"') tz++;
        size_t n = strcspn(tz, "\";:");
        if (n >= sizeof name) n = sizeof name - 1;
        memcpy(name, tz, n);
        name[n] = 0;
        t.zone = zone_find(name);
    }
    return t;
}

static time_t dt_time(const dt_t *t)
{
    if (t->utc) return (time_t)civil_secs(t->y, t->mo, t->d, t->h, t->mi, t->s);
    if (t->zone >= 0) return zone_to_utc(t->zone, t->y, t->mo, t->d, t->h, t->mi, t->s);
    struct tm tm = {0};
    tm.tm_year = t->y - 1900; tm.tm_mon = t->mo - 1; tm.tm_mday = t->d;
    tm.tm_hour = t->h; tm.tm_min = t->mi; tm.tm_sec = t->s; tm.tm_isdst = -1;
    return mktime(&tm);
}

/* ---------- raw events ---------- */
typedef struct {
    char uid[200];
    char summary[128];
    char rrule[256];
    dt_t start, end, rid;
    int has_end, has_rid, cancelled, free;
    ev_status_t status;
    time_t *ex;
    int nex, capex;
} raw_t;

static void add_exdates(raw_t *r, const char *params, char *list)
{
    for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
        dt_t d = parse_dt(params, tok);
        if (!d.ok) continue;
        if (r->nex == r->capex) {
            r->capex = r->capex ? r->capex * 2 : 8;
            time_t *nx = realloc(r->ex, (size_t)r->capex * sizeof *nx);
            if (!nx) return;
            r->ex = nx;
        }
        r->ex[r->nex++] = dt_time(&d);
    }
}

/* Split "NAME;PARAMS:VALUE" (colon inside quotes allowed). */
static char *split_prop(char *line, char **params)
{
    int q = 0;
    for (char *p = line; *p; p++) {
        if (*p == '"') q = !q;
        else if (*p == ':' && !q) {
            *p = 0;
            char *semi = strchr(line, ';');
            *params = semi ? (*semi = 0, semi + 1) : NULL;
            return p + 1;
        }
    }
    return NULL;
}

static void unescape(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '\\' && s[1]) { s++; *o++ = (*s == 'n' || *s == 'N') ? ' ' : *s; }
        else *o++ = *s;
    }
    *o = 0;
}

static ev_status_t placeholder_status(const char *summary, const char *busy)
{
    if (!strcmp(summary, "Busy")) return EV_BUSY;
    if (!strcmp(summary, "Tentative")) return EV_TENTATIVE;
    if (!strcmp(summary, "Away") || !strcmp(summary, "Out of Office")) return EV_AWAY;
    if (!strcmp(summary, "Working elsewhere")) return EV_BUSY;
    return EV_NORMAL;
}

static raw_t *parse_raw(char *body, int *count)
{
    /* unfold continuation lines */
    char *r = body, *w = body;
    while (*r) {
        if (r[0] == '\r' && r[1] == '\n' && (r[2] == ' ' || r[2] == '\t')) { r += 3; continue; }
        if (r[0] == '\n' && (r[1] == ' ' || r[1] == '\t')) { r += 2; continue; }
        *w++ = *r++;
    }
    *w = 0;

    int n = 0, cap = 256, in_ev = 0, depth = 0;
    raw_t *ev = calloc((size_t)cap, sizeof *ev), *cur = NULL;
    char busy[24] = "";
    if (!ev) return NULL;
    char *save = NULL;
    for (char *line = strtok_r(body, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save)) {
        if (!strcmp(line, "BEGIN:VEVENT")) {
            if (n == cap) {
                raw_t *ne = realloc(ev, (size_t)cap * 2 * sizeof *ev);
                if (!ne) break;
                memset(ne + cap, 0, (size_t)cap * sizeof *ev);
                ev = ne; cap *= 2;
            }
            cur = &ev[n++];
            in_ev = 1; depth = 0; busy[0] = 0;
            continue;
        }
        if (!in_ev) continue;
        if (!strncmp(line, "BEGIN:", 6)) { depth++; continue; }        /* VALARM etc. */
        if (!strncmp(line, "END:", 4)) {
            if (depth) { depth--; continue; }
            in_ev = 0;
            if (!strcmp(busy, "FREE")) cur->free = 1;
            cur->status = placeholder_status(cur->summary, busy);
            if (!strcmp(cur->summary, "Free")) cur->free = 1;
            continue;
        }
        if (depth) continue;
        char *params, *val = split_prop(line, &params);
        if (!val) continue;
        if (!strcmp(line, "UID")) snprintf(cur->uid, sizeof cur->uid, "%s", val);
        else if (!strcmp(line, "SUMMARY")) { snprintf(cur->summary, sizeof cur->summary, "%s", val); unescape(cur->summary); }
        else if (!strcmp(line, "DTSTART")) cur->start = parse_dt(params, val);
        else if (!strcmp(line, "DTEND")) { cur->end = parse_dt(params, val); cur->has_end = cur->end.ok; }
        else if (!strcmp(line, "RRULE")) snprintf(cur->rrule, sizeof cur->rrule, "%s", val);
        else if (!strcmp(line, "RECURRENCE-ID")) { cur->rid = parse_dt(params, val); cur->has_rid = cur->rid.ok; }
        else if (!strcmp(line, "EXDATE")) add_exdates(cur, params, val);
        else if (!strcmp(line, "STATUS")) cur->cancelled = !strcmp(val, "CANCELLED");
        else if (!strcmp(line, "X-MICROSOFT-CDO-BUSYSTATUS")) snprintf(busy, sizeof busy, "%s", val);
    }
    *count = n;
    return ev;
}

/* ---------- RRULE ---------- */
enum { F_NONE, F_DAILY, F_WEEKLY, F_MONTHLY, F_YEARLY };
typedef struct {
    int freq, interval, count, wkst;
    int has_until; dt_t until;
    int nbd; int bd_wd[32], bd_ord[32];
    int nmd; int md[31];
    int nmo; int mo[12];
} rrule_t;

static int wd_code(const char *s)
{
    static const char *c[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    for (int i = 0; i < 7; i++) if (!strncmp(s, c[i], 2)) return i;
    return -1;
}

static int parse_rrule(const char *src, rrule_t *r)
{
    char buf[256];
    snprintf(buf, sizeof buf, "%s", src);
    memset(r, 0, sizeof *r);
    r->interval = 1;
    r->wkst = 1;                          /* Monday */
    char *save = NULL;
    for (char *kv = strtok_r(buf, ";", &save); kv; kv = strtok_r(NULL, ";", &save)) {
        char *eq = strchr(kv, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = kv, *v = eq + 1;
        if (!strcmp(k, "FREQ")) {
            r->freq = !strcmp(v, "DAILY") ? F_DAILY : !strcmp(v, "WEEKLY") ? F_WEEKLY :
                      !strcmp(v, "MONTHLY") ? F_MONTHLY : !strcmp(v, "YEARLY") ? F_YEARLY : F_NONE;
        } else if (!strcmp(k, "INTERVAL")) r->interval = atoi(v) > 0 ? atoi(v) : 1;
        else if (!strcmp(k, "COUNT")) r->count = atoi(v);
        else if (!strcmp(k, "UNTIL")) { r->until = parse_dt(NULL, v); r->has_until = r->until.ok; }
        else if (!strcmp(k, "WKST")) { int w = wd_code(v); if (w >= 0) r->wkst = w; }
        else if (!strcmp(k, "BYDAY")) {
            char *s2 = NULL;
            for (char *t = strtok_r(v, ",", &s2); t && r->nbd < 32; t = strtok_r(NULL, ",", &s2)) {
                char *end;
                long ord = strtol(t, &end, 10);
                int w = wd_code(end);
                if (w < 0) continue;
                r->bd_wd[r->nbd] = w;
                r->bd_ord[r->nbd++] = (int)ord;
            }
        } else if (!strcmp(k, "BYMONTHDAY")) {
            char *s2 = NULL;
            for (char *t = strtok_r(v, ",", &s2); t && r->nmd < 31; t = strtok_r(NULL, ",", &s2)) r->md[r->nmd++] = atoi(t);
        } else if (!strcmp(k, "BYMONTH")) {
            char *s2 = NULL;
            for (char *t = strtok_r(v, ",", &s2); t && r->nmo < 12; t = strtok_r(NULL, ",", &s2)) r->mo[r->nmo++] = atoi(t);
        }
    }
    return r->freq != F_NONE;
}

static int has_wd(const rrule_t *r, int wd)
{
    for (int i = 0; i < r->nbd; i++) if (r->bd_wd[i] == wd) return 1;
    return 0;
}

static int in_list(const int *a, int n, int v)
{
    for (int i = 0; i < n; i++) if (a[i] == v) return 1;
    return 0;
}

static int month_day_match(const rrule_t *r, int y, int m, int d, int wd, int sd)
{
    if (r->nmd) {
        for (int i = 0; i < r->nmd; i++) {
            int dd = r->md[i] > 0 ? r->md[i] : days_in_month(y, m) + r->md[i] + 1;
            if (dd == d) return 1;
        }
        return 0;
    }
    if (r->nbd) {
        int nth = (d - 1) / 7 + 1, nth_last = (days_in_month(y, m) - d) / 7 + 1;
        for (int i = 0; i < r->nbd; i++) {
            if (r->bd_wd[i] != wd) continue;
            int o = r->bd_ord[i];
            if (o == 0 || (o > 0 && nth == o) || (o < 0 && nth_last == -o)) return 1;
        }
        return 0;
    }
    return d == sd;
}

/* Does the rule (anchored at day S) produce an occurrence on day D? */
static int rr_match(const rrule_t *r, long S, long D)
{
    if (D < S) return 0;
    int y, m, d, sy, sm, sd;
    civil_from_days(D, &y, &m, &d);
    civil_from_days(S, &sy, &sm, &sd);
    int wd = weekday(D);
    switch (r->freq) {
    case F_DAILY:
        if ((D - S) % r->interval) return 0;
        if (r->nbd && !has_wd(r, wd)) return 0;
        if (r->nmo && !in_list(r->mo, r->nmo, m)) return 0;
        return 1;
    case F_WEEKLY: {
        if (r->nbd ? !has_wd(r, wd) : wd != weekday(S)) return 0;
        long ws = S - (weekday(S) - r->wkst + 7) % 7;
        long wdd = D - (wd - r->wkst + 7) % 7;
        return ((wdd - ws) / 7) % r->interval == 0;
    }
    case F_MONTHLY:
        if (((y - sy) * 12 + (m - sm)) % r->interval) return 0;
        if (r->nmo && !in_list(r->mo, r->nmo, m)) return 0;
        return month_day_match(r, y, m, d, wd, sd);
    case F_YEARLY:
        if ((y - sy) % r->interval) return 0;
        if (r->nmo ? !in_list(r->mo, r->nmo, m) : m != sm) return 0;
        return month_day_match(r, y, m, d, wd, sd);
    }
    return 0;
}

/* ---------- expansion ---------- */
typedef struct { const char *uid; time_t rid; } override_t;

static void emit(calendar_t *cal, const raw_t *e, time_t s, time_t t, uint32_t color, time_t from, time_t to)
{
    if (t <= from || s >= to || cal->n >= MAX_EVENTS) return;
    event_t *o = &cal->ev[cal->n++];
    memset(o, 0, sizeof *o);
    o->start = s;
    o->end = t;
    o->all_day = e->start.date_only;
    o->status = e->status;
    o->color = color;
    snprintf(o->title, sizeof o->title, "%s", e->summary);
}

static void expand(raw_t *ev, int n, uint32_t color, time_t from, time_t to, calendar_t *cal)
{
    /* collect moved/changed occurrences so the series doesn't also show them */
    override_t *ov = calloc((size_t)n + 1, sizeof *ov);
    int nov = 0;
    for (int i = 0; i < n; i++)
        if (ev[i].has_rid && ov) ov[nov++] = (override_t){ev[i].uid, dt_time(&ev[i].rid)};

    struct tm lt;
    localtime_r(&from, &lt);
    long win0 = days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) - 1;
    localtime_r(&to, &lt);
    long win1 = days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) + 1;

    for (int i = 0; i < n; i++) {
        raw_t *e = &ev[i];
        if (!e->start.ok || e->cancelled || e->free) continue;
        time_t s0 = dt_time(&e->start);
        time_t dur = e->has_end ? dt_time(&e->end) - s0 : (e->start.date_only ? 86400 : 3600);
        if (dur <= 0) dur = e->start.date_only ? 86400 : 1800;

        rrule_t rr;
        if (!e->rrule[0] || e->has_rid || !parse_rrule(e->rrule, &rr)) {
            emit(cal, e, s0, s0 + dur, color, from, to);
            continue;
        }

        long S = days_from_civil(e->start.y, e->start.mo, e->start.d);
        time_t until = rr.has_until ? dt_time(&rr.until) : 0;
        long until_day = rr.has_until ? days_from_civil(rr.until.y, rr.until.mo, rr.until.d) : 0;
        for (long D = win0; D <= win1; D++) {
            if (!rr_match(&rr, S, D)) continue;
            dt_t occ = e->start;
            civil_from_days(D, &occ.y, &occ.mo, &occ.d);
            time_t os = dt_time(&occ);
            if (rr.has_until && (rr.until.date_only ? D > until_day : os > until)) continue;
            if (rr.count) {                               /* occurrences from S up to D */
                int k = 0;
                for (long x = S; x <= D && k <= rr.count; x++) k += rr_match(&rr, S, x);
                if (k > rr.count) continue;
            }
            int skip = 0;
            for (int j = 0; j < e->nex && !skip; j++) skip = e->ex[j] == os;
            for (int j = 0; j < nov && !skip; j++) skip = ov[j].rid == os && !strcmp(ov[j].uid, e->uid);
            if (!skip) emit(cal, e, os, os + dur, color, from, to);
        }
    }
    free(ov);
}

/* ---------- public ---------- */
static time_t g_from;   /* start of today, for sorting */

static int day_of(const event_t *e)
{
    time_t s = e->start < g_from ? g_from : e->start;   /* multi-day events count from today */
    return s >= g_from + 86400 ? 1 : 0;
}

/* Today before tomorrow; within a day all-day events first, then by start time. */
static int cmp_event(const void *a, const void *b)
{
    const event_t *x = a, *y = b;
    int dx = day_of(x), dy = day_of(y);
    if (dx != dy) return dx - dy;
    if (x->all_day != y->all_day) return y->all_day - x->all_day;
    return (x->start > y->start) - (x->start < y->start);
}

static void day_window(time_t now, time_t *from, time_t *to)
{
    struct tm t;
    localtime_r(&now, &t);
    t.tm_hour = 0; t.tm_min = 0; t.tm_sec = 0; t.tm_isdst = -1;
    *from = mktime(&t);
    t.tm_mday += 2;                     /* today + tomorrow */
    *to = mktime(&t);
}

/* ---------- offline cache ----------
 * The last good download of each http(s) calendar is kept in cache_dir as cal-<hash>.ics
 * (hash of the URL, so the secret URL is not in the file name). The file's mtime is the time
 * of the last successful download. Unchanged content is not rewritten (SD wear), only touched. */
static void cache_path(const config_t *c, const char *url, char *out, size_t n)
{
    uint32_t h = 2166136261u;                       /* FNV-1a */
    for (const char *p = url; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    snprintf(out, n, "%s/cal-%08x.ics", c->cache_dir, (unsigned)h);
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *b = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[n] = 0; if (len) *len = (size_t)n; }
    return b;
}

static void cache_store(const char *path, const char *body, size_t len)
{
    size_t old_len = 0;
    char *old = read_file(path, &old_len);
    int same = old && old_len == len && !memcmp(old, body, len);
    free(old);
    if (same) { utime(path, NULL); return; }
    char tmp[300];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    int ok = fwrite(body, 1, len, f) == len;
    ok = (fflush(f) == 0) && ok;
    fsync(fileno(f));
    ok = (fclose(f) == 0) && ok;
    if (ok) { chmod(tmp, 0600); rename(tmp, path); } else unlink(tmp);   /* may hold work calendar data */
}

int calendar_fetch(const config_t *c, calendar_t *cal, time_t now)
{
    calendar_t out = {0};
    time_t from, to;
    day_window(now, &from, &to);
    int ok = 0, fresh = 0;
    if (c->cache_dir[0]) mkdir(c->cache_dir, 0700);
    for (int i = 0; i < c->ncal; i++) {
        char err[128], path[300] = "";
        size_t len = 0;
        time_t got = now;
        int cacheable = c->cache_dir[0] && !strncmp(c->cal[i].url, "http", 4);
        if (cacheable) cache_path(c, c->cal[i].url, path, sizeof path);
        char *body = net_fetch(c->cal[i].url, &len, err, sizeof err);
        if (body && !strstr(body, "BEGIN:VCALENDAR")) {   /* e.g. a login/portal page: don't cache it */
            free(body);
            body = NULL;
            snprintf(err, sizeof err, "not a calendar");
        }
        if (body) {
            fresh++;
            if (cacheable) cache_store(path, body, len);
        } else if (cacheable && (body = read_file(path, NULL))) {
            struct stat st;
            got = stat(path, &st) == 0 ? st.st_mtime : 0;
            fprintf(stderr, "calendar %d: %s, using cached copy\n", i + 1, err);
        } else {
            snprintf(out.err, sizeof out.err, "calendar %d: %s", i + 1, err);
            continue;
        }
        if (!out.updated || got < out.updated) out.updated = got;
        int n = 0;
        raw_t *ev = parse_raw(body, &n);
        if (ev) {
            expand(ev, n, c->cal[i].color, from, to, &out);
            for (int k = 0; k < n; k++) free(ev[k].ex);
            free(ev);
        }
        free(body);
        ok++;
    }
    g_from = from;
    qsort(out.ev, (size_t)out.n, sizeof out.ev[0], cmp_event);
    out.valid = ok > 0 || c->ncal == 0;
    *cal = out;
    return fresh == c->ncal ? 0 : -1;
}

void calendar_mock(calendar_t *cal, time_t now)
{
    struct tm t;
    localtime_r(&now, &t);
    t.tm_min = 0; t.tm_sec = 0; t.tm_isdst = -1;
    static const struct { int day, h, m, dur, all; ev_status_t st; uint32_t color; const char *title; } s[] = {
        {0, 0, 0, 0, 1, EV_NORMAL, 0x30D158, "Sinterklaas shopping"},
        {0, 15, 30, 30, 0, EV_BUSY, 0x0A84FF, "Busy"},
        {0, 16, 0, 60, 0, EV_TENTATIVE, 0x0A84FF, "Tentative"},
        {0, 19, 30, 120, 0, EV_NORMAL, 0xBF5AF2, "Dinner with friends"},
        {1, 9, 0, 30, 0, EV_BUSY, 0x0A84FF, "Busy"},
        {1, 13, 0, 60, 0, EV_NORMAL, 0xFF375F, "Dentist"},
    };
    memset(cal, 0, sizeof *cal);
    cal->valid = 1;
    for (size_t i = 0; i < sizeof s / sizeof s[0]; i++) {
        struct tm e = t;
        e.tm_mday += s[i].day;
        e.tm_hour = s[i].all ? 0 : s[i].h;
        e.tm_min = s[i].m;
        event_t *ev = &cal->ev[cal->n++];
        ev->start = mktime(&e);
        ev->end = ev->start + (s[i].all ? 86400 : s[i].dur * 60);
        ev->all_day = s[i].all;
        ev->status = s[i].st;
        ev->color = s[i].color;
        snprintf(ev->title, sizeof ev->title, "%s", s[i].title);
    }
}
