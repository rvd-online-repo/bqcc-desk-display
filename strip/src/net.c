#include "model.h"
#ifndef STRIP_NO_CURL
#include <curl/curl.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *buf; size_t len, cap; } membuf_t;

static const config_t *g_net;

/* TLS settings: ca_file for public https, pin for the self-signed calendar server on the LAN. */
void net_configure(const config_t *c) { g_net = c; }

static size_t on_data(void *p, size_t sz, size_t n, void *ud)
{
    membuf_t *m = ud;
    size_t add = sz * n;
    if (m->len + add + 1 > m->cap) {
        size_t cap = (m->cap ? m->cap * 2 : 65536);
        while (cap < m->len + add + 1) cap *= 2;
        if (cap > 8u << 20) return 0;           /* refuse > 8 MiB */
        char *nb = realloc(m->buf, cap);
        if (!nb) return 0;
        m->buf = nb; m->cap = cap;
    }
    memcpy(m->buf + m->len, p, add);
    m->len += add;
    m->buf[m->len] = 0;
    return add;
}

/* Fetch an http(s) URL or read a local file (absolute path or file://).
 * Returns a NUL-terminated malloc'd buffer, or NULL with err set. */
char *net_fetch(const char *url, size_t *len, char *err, size_t errlen)
{
    if (url[0] == '/') {
        FILE *f = fopen(url, "rb");
        if (!f) { snprintf(err, errlen, "cannot open %s", url); return NULL; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *b = malloc((size_t)n + 1);
        if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); snprintf(err, errlen, "read failed"); return NULL; }
        fclose(f);
        b[n] = 0;
        if (len) *len = (size_t)n;
        return b;
    }

#ifdef STRIP_NO_CURL
    (void)on_data;
    snprintf(err, errlen, "built without network support (NO_CURL)");
    return NULL;
#else
    CURL *h = curl_easy_init();
    if (!h) { snprintf(err, errlen, "curl init failed"); return NULL; }
    membuf_t m = {0};
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &m);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "desk-strip/0.1");
    curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");
    if (g_net && g_net->ca_file[0]) curl_easy_setopt(h, CURLOPT_CAINFO, g_net->ca_file);
    if (g_net && g_net->pin_url[0] && g_net->pin[0] &&
        !strncmp(url, g_net->pin_url, strlen(g_net->pin_url))) {
        /* Self-signed server: trust exactly this public key, not the CA chain or host name. */
        curl_easy_setopt(h, CURLOPT_PINNEDPUBLICKEY, g_net->pin);
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 0L);
    }
    CURLcode rc = curl_easy_perform(h);
    long status = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(h);
    if (rc != CURLE_OK || status >= 400) {
        if (rc != CURLE_OK) snprintf(err, errlen, "%s", curl_easy_strerror(rc));
        else snprintf(err, errlen, "HTTP %ld", status);
        free(m.buf);
        return NULL;
    }
    if (len) *len = m.len;
    return m.buf ? m.buf : calloc(1, 1);
#endif
}
