// live.c - one request to each server the app uses, through the app's own TLS (BearSSL) and fetch.c, for public places:
// Topeka, Kansas and London. Prints what came back; nothing is saved. make live
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fetch.h"
#include "net.h"
#include "nws.h"
#include "openmeteo.h"
#include "alerts.h"
#include "radar.h"

static int bad;
static char *get(const char *host, const char *path, size_t *n) {
    char *body = NULL, why[200]; int status = 0; size_t len = 0;
    int e = fetch(host, path, &body, &len, &status, why, sizeof why);
    printf("%-30s %-6s HTTP %d, %zu bytes%s%s\n", host, e ? "FAILED" : "ok", status, len, e ? ": " : "", e ? why : "");
    if (e || status != 200) { bad++; free(body); return NULL; }
    if (n) *n = len;
    return body;
}
int main(void) {
    char path[720]; size_t n; char *b; long long now = (long long)time(NULL);
    struct point p = {0}; points_path(path, sizeof path, 39.0483, -95.6780);
    if ((b = get(NWS_HOST, path, NULL))) { if (parse_point(b, &p)) { puts("  point: unreadable"); bad++; } else printf("  point: %s %d,%d, %s, %s\n", p.office, p.gx, p.gy, p.county, p.zone); free(b); }
    if (p.office[0]) {
        struct wx *w = calloc(1, sizeof *w); char name[64];
        forecast_path(path, sizeof path, &p, 0); if ((b = get(NWS_HOST, path, NULL))) { if (parse_forecast(b, w)) bad++; printf("  forecast: %d days, %s\n", w->nd, w->nd ? w->d[0].name : "-"); free(b); }
        forecast_path(path, sizeof path, &p, 1); if ((b = get(NWS_HOST, path, NULL))) { if (parse_hourly(b, w)) bad++; printf("  hourly: %d hours\n", w->nh); free(b); }
        stations_path(path, sizeof path, &p); if ((b = get(NWS_HOST, path, NULL))) { if (parse_stations(b, &p, name, sizeof name)) bad++; printf("  station: %s\n", p.station); free(b); }
        observation_path(path, sizeof path, &p); if ((b = get(NWS_HOST, path, NULL))) { if (parse_observation(b, w)) bad++; printf("  now: %s, %.1f C\n", w->now_text, w->temp); free(b); }
        snprintf(path, sizeof path, "/alerts/active?zone=%s,%s", p.county, p.zone);
        if ((b = get(NWS_HOST, path, NULL))) { struct alert *a = calloc(MAX_ALERTS, sizeof *a); char z[64]; snprintf(z, sizeof z, "%s,%s", p.county, p.zone);
            int k = parse_alerts(b, a, MAX_ALERTS, 39.0483, -95.6780, z, now); printf("  alerts: %d\n", k); if (k < 0) bad++; free(a); free(b); }
        free(w);
    }
    { struct wx *w = calloc(1, sizeof *w); om_path(path, sizeof path, 51.5085, -0.1257);
      if ((b = get(OM_HOST, path, NULL))) { if (parse_om(b, w, now)) bad++; printf("  Open-Meteo: %s, %.1f C, %d hours, %d days\n", w->now_text, w->temp, w->nh, w->nd); free(b); } free(w); }
    { struct found f[10]; geo_path(path, sizeof path, "London");
      if ((b = get(GEO_HOST, path, NULL))) { int k = parse_geo(b, f, 10); printf("  search: %d, first %s (%s)\n", k, k > 0 ? f[0].name : "-", k > 0 ? f[0].where : "-"); if (k <= 0) bad++; free(b); } }
    { struct radar_view v; radar_view(&v, 39.0483, -95.6780, 1); radar_caps_path(path, sizeof path, v.layer);
      static char t[200][TIME_LEN]; int k = 0;
      if ((b = get(RADAR_HOST, path, NULL))) { k = radar_times(b, t, 200); printf("  radar times: %d, latest %s\n", k, k ? t[k - 1] : "-"); if (!k) bad++; free(b); }
      if (k) { radar_path(path, sizeof path, &v, t[k - 1]);
        if ((b = get(RADAR_HOST, path, &n))) { int w, h; unsigned char *px = png_rgba(b, n, &w, &h); printf("  radar picture: %dx%d\n", px ? w : 0, px ? h : 0); if (!px || w != RS) bad++; free(px); free(b); } } }
    printf(bad ? "live: %d FAILED\n" : "live: ok\n", bad); return bad != 0;
}
