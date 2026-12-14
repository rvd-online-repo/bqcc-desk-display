/* curltest URL [PIN] [CAFILE]: fetch URL with libcurl, print code + error buffer + byte count (no body). */
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
static size_t sink(void *p, size_t s, size_t n, void *u) { *(size_t *)u += s * n; return s * n; }
int main(int argc, char **argv)
{
	char eb[CURL_ERROR_SIZE] = "";
	size_t got = 0;
	long st = 0;
	curl_global_init(CURL_GLOBAL_DEFAULT);
	printf("%s\n", curl_version());
	CURL *h = curl_easy_init();
	curl_easy_setopt(h, CURLOPT_URL, argv[1]);
	curl_easy_setopt(h, CURLOPT_ERRORBUFFER, eb);
	curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, sink);
	curl_easy_setopt(h, CURLOPT_WRITEDATA, &got);
	curl_easy_setopt(h, CURLOPT_TIMEOUT, 15L);
	curl_easy_setopt(h, CURLOPT_CAINFO, argc > 3 ? argv[3] : "/etc/ssl/certs/ca-certificates.crt");
	if (argc > 2 && argv[2][0]) {
		curl_easy_setopt(h, CURLOPT_PINNEDPUBLICKEY, argv[2]);
		curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
		curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 0L);
	}
	CURLcode rc = curl_easy_perform(h);
	curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &st);
	printf("rc=%d (%s) http=%ld bytes=%zu err=%s\n", rc, curl_easy_strerror(rc), st, got, eb);
	return rc != 0;
}
