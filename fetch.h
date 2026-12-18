// fetch.h - HTTPS GETs to the four servers the app uses, one kept connection each, gzip unpacked (net/: BearSSL,
// built-in roots). Any thread; each server's connection is used by one request at a time.
#pragma once
#include <stddef.h>
#include "net/net.h"

#define FETCH_AGENT "FruitWeather/0.1.1 (FruitBasket phone app)"
#define FETCH_MAX_WIRE (2u << 20)
#define FETCH_MAX_BODY (4u << 20)   // the hourly forecast is about 170 KB unpacked
// 0: the server answered: *status, *body (malloc'd, 0-terminated, the caller frees) and *len. < 0: NET_E*, nothing to
// free; why: a line for the log (never the query: it holds the place).
int fetch(const char *host, const char *path, char **body, size_t *len, int *status, char *why, size_t why_n);
// gz.c: a gzip file -> what is in it (malloc'd, 0-terminated). NULL: damaged, or larger than max.
char *gunzip(const void *gz, size_t n, size_t max, size_t *len);
// gz.c: a PNG -> RGBA pixels (malloc'd, w * h * 4). NULL: not a PNG we can read
unsigned char *png_rgba(const void *png, size_t n, int *w, int *h);
