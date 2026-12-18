// fake_fetch.c - fetch() for the PC test (fake_fetch.h). A place whose point starts at latitude 28 is in Volusia County,
// Florida (the recorded tornado warning's); every other is Topeka's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fetch.h"
#include "fake_fetch.h"

int fake_asked, fake_n[10], fake_status, fake_down; char fake_last[800], fake_last_alerts[200], *fake_alerts;
const char *net_strerror(int e) { return e == NET_ECONNECT ? "couldn't connect" : e ? "error" : "ok"; }
static char *slurp(const char *name, size_t *n) {
    char path[512]; snprintf(path, sizeof path, "%s/%s", FB_TESTDATA, name);
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); abort(); }
    fseek(f, 0, SEEK_END); long k = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)k + 1); if (!b || fread(b, 1, (size_t)k, f) != (size_t)k) abort(); b[k] = 0; fclose(f); *n = (size_t)k; return b;
}
static void replace(char *s, const char *a, const char *b) { char *at; while ((at = strstr(s, a))) memcpy(at, b, strlen(b)); }   // (same length)
int fetch(const char *host, const char *path, char **body, size_t *len, int *status, char *why, size_t why_n) {
    *body = NULL; *len = 0; *status = 0; if (why_n) why[0] = 0;
    fake_asked++; snprintf(fake_last, sizeof fake_last, "%s%s", host, path);
    if (fake_down) { snprintf(why, why_n, "couldn't connect"); return NET_ECONNECT; }
    if (fake_status) { *status = fake_status; *body = strdup("<html>no</html>"); *len = 15; return 0; }
    const char *file = NULL; int k = -1;
    if (!strcmp(host, "api.weather.gov")) {
        if (!strncmp(path, "/points/", 8)) { k = FK_POINT; file = "points.json"; }
        else if (strstr(path, "/stations?")) { k = FK_STATIONS; file = "stations.json"; }
        else if (!strncmp(path, "/stations/", 10)) { k = FK_OBS; file = "observation.json"; }
        else if (strstr(path, "/forecast/hourly")) { k = FK_HOURLY; file = "hourly.json"; }
        else if (strstr(path, "/forecast")) { k = FK_FORECAST; file = "forecast.json"; }
        else if (!strncmp(path, "/alerts/active?zone=", 20)) {
            fake_n[FK_ALERTS]++; snprintf(fake_last_alerts, sizeof fake_last_alerts, "%s", path);
            *body = strdup(fake_alerts ? fake_alerts : "{\"type\":\"FeatureCollection\",\"features\":[],\"title\":\"Current watches, warnings, and advisories\"}");
            *len = strlen(*body); *status = 200; return 0;
        }
    } else if (!strcmp(host, "api.open-meteo.com") && !strncmp(path, "/v1/forecast?", 13)) { k = FK_OM; file = "openmeteo.json"; }
    else if (!strcmp(host, "geocoding-api.open-meteo.com") && !strncmp(path, "/v1/search?", 11)) { k = FK_GEO; file = "geocoding.json"; }
    else if (!strcmp(host, "opengeo.ncep.noaa.gov") && strstr(path, "request=GetCapabilities")) { k = FK_CAPS; file = "radar_caps.xml"; }
    else if (!strcmp(host, "opengeo.ncep.noaa.gov") && strstr(path, "request=GetMap")) { k = FK_MAP; file = "radar0.png"; }
    if (!file) { fprintf(stderr, "fake_fetch: unexpected address %s%s\n", host, path); abort(); }
    fake_n[k]++; *body = slurp(file, len); *status = 200;
    if (k == FK_POINT && !strncmp(path, "/points/28.", 11)) replace(*body, "KSC177", "FLC127");
    return 0;
}
