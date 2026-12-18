// fetch.c - HTTPS GETs (fetch.h).
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fetch.h"

#define HOSTS 4
static struct { char host[64]; http_client *c; pthread_mutex_t mu; } H[HOSTS] = {
    {"", NULL, PTHREAD_MUTEX_INITIALIZER}, {"", NULL, PTHREAD_MUTEX_INITIALIZER}, {"", NULL, PTHREAD_MUTEX_INITIALIZER}, {"", NULL, PTHREAD_MUTEX_INITIALIZER}};
static pthread_mutex_t table = PTHREAD_MUTEX_INITIALIZER;

int fetch(const char *host, const char *path, char **body, size_t *len, int *status, char *why, size_t why_n) {
    *body = NULL; *len = 0; *status = 0; if (why_n) why[0] = 0;
    if (path[0] != '/') { snprintf(why, why_n, "not a path"); return NET_EPROTO; }
    for (const char *c = path; *c; c++) if ((unsigned char)*c <= ' ' || (unsigned char)*c >= 0x7f) { snprintf(why, why_n, "not a path"); return NET_EPROTO; }
    int k = -1;
    pthread_mutex_lock(&table);
    for (int i = 0; i < HOSTS && k < 0; i++) if (!strcmp(H[i].host, host)) k = i;
    for (int i = 0; i < HOSTS && k < 0; i++) if (!H[i].host[0]) { snprintf(H[i].host, sizeof H[i].host, "%s", host); k = i; }
    pthread_mutex_unlock(&table);
    if (k < 0) { snprintf(why, why_n, "too many servers"); return NET_EPROTO; }
    pthread_mutex_lock(&H[k].mu);
    if (!H[k].c && !(H[k].c = http_new(host, 443, 1))) { pthread_mutex_unlock(&H[k].mu); return NET_ENOMEM; }
    http_resp r; int e = http_request(H[k].c, "GET", path, "User-Agent: " FETCH_AGENT "\r\nAccept-Encoding: gzip\r\n", NULL, 0, &r, FETCH_MAX_WIRE);
    if (e) {   // (http_why starts "GET <path>: " when the request had begun: the path holds the place, so it's left out)
        const char *w = http_why(H[k].c), *c = !strncmp(w, "GET ", 4) ? strstr(w, ": ") : NULL;
        snprintf(why, why_n, "%s: %s", host, c ? c + 2 : w); http_free(H[k].c); H[k].c = NULL; pthread_mutex_unlock(&H[k].mu); return e; }
    pthread_mutex_unlock(&H[k].mu);
    char enc[32]; *status = r.status;
    if (http_header(&r, "Content-Encoding", enc, sizeof enc) && strstr(enc, "gzip") && r.len) {
        *body = gunzip(r.body, r.len, FETCH_MAX_BODY, len);
        if (!*body) { snprintf(why, why_n, "%s: the packed answer is damaged (%zu bytes)", host, r.len); e = NET_EPROTO; }
    } else { *body = r.body; *len = r.len; r.body = NULL; }
    http_resp_free(&r);
    return e;
}
