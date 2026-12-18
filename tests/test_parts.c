// test_parts.c - the readers and the alert rules on real recorded answers (testdata/, tools/record.py): public places
// only (Topeka, Kansas; London; a tornado warning near Edgewater, Florida on 2026-12-14). No phone, no network.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nws.h"
#include "openmeteo.h"
#include "alerts.h"
#include "places.h"

#define EQ(a, b) do { if (strcmp((a), (b))) { fprintf(stderr, "%s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); abort(); } } while (0)
#define NEAR(a, b) do { if (fabs((double)(a) - (double)(b)) > 0.05) { fprintf(stderr, "%s:%d: %g != %g\n", __FILE__, __LINE__, (double)(a), (double)(b)); abort(); } } while (0)
static char *slurp(const char *name) {
    char path[512]; snprintf(path, sizeof path, "%s/%s", FB_TESTDATA, name);
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); abort(); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1); assert(fread(b, 1, (size_t)n, f) == (size_t)n); b[n] = 0; fclose(f); return b;
}
// tornado.json's messages 0..k-1 as one /alerts/active answer (with `from`, `to` replaced in it)
static char *messages(const char *all, int k, const char *from, const char *to) {
    char *o = malloc(strlen(all) * 2 + 64); if (!o) abort(); size_t n = (size_t)sprintf(o, "{\"features\":[");
    const char *p = all + 1, *e = all + strlen(all), *f, *fe;
    for (int i = 0; i < k && (f = json_next(&p, e, &fe)); i++) { if (i) o[n++] = ','; memcpy(o + n, f, (size_t)(fe - f)); n += (size_t)(fe - f); }
    strcpy(o + n, "]}");
    if (from) { char *at; while ((at = strstr(o, from))) { memmove(at + strlen(to), at + strlen(from), strlen(at + strlen(from)) + 1); memcpy(at, to, strlen(to)); } }
    return o;
}

static void times(void) {
    long long t; int off;
    assert(!iso_time("2026-12-17T03:00:00-06:00", &t, &off) && off == -21600 && t == days_civil(2026, 12, 17) * 86400 + 9 * 3600);
    long long a; assert(!iso_time("2026-12-17T09:00:00+00:00", &a, &off) && off == 0 && a == t);
    assert(!iso_time("2026-12-14T19:40:00Z", &t, NULL) && iso_time("Thursday", &t, NULL) == -1);
    int y, m, d; civil(days_civil(2028, 2, 29), &y, &m, &d); assert(y == 2028 && m == 2 && d == 29);
    char s[40]; long long now = days_civil(2026, 12, 17) * 86400 + 20 * 3600;   // Thursday 20:00 UTC
    clock_text(s, sizeof s, now + 15 * 60, -21600, 0, 1, now); EQ(s, "2:15 PM");
    clock_text(s, sizeof s, now + 2 * 86400, -21600, 0, 1, now); EQ(s, "Sat 2:00 PM");
    clock_text(s, sizeof s, now + 9 * 86400, 0, 1, 1, now); EQ(s, "Dec 26, 20:00");
    hour_text(s, sizeof s, now, -21600, 0); EQ(s, "2 PM");
    temp_text(s, sizeof s, 22.2222f, 1); EQ(s, "72\xC2\xB0"); temp_text(s, sizeof s, -0.4f, 0); EQ(s, "0\xC2\xB0"); temp_text(s, sizeof s, NONE, 1); EQ(s, "--");
    wind_text(s, sizeof s, 16.09f, 40.2f, 180, 1); EQ(s, "S 10 mph, gusts 25"); wind_text(s, sizeof s, 0.4f, NONE, 90, 0); EQ(s, "Calm");
    wind_text(s, sizeof s, 12.96f, NONE, 280, 0); EQ(s, "W 13 km/h");
}
static void icons(void) {
    assert(nws_icon("https://api.weather.gov/icons/land/night/skc?size=medium") == WI_MOON);
    assert(nws_icon("https://api.weather.gov/icons/land/day/bkn?size=medium") == WI_PARTLY);
    assert(nws_icon("https://api.weather.gov/icons/land/night/sct?size=medium") == WI_CLOUD);
    assert(nws_icon("https://api.weather.gov/icons/land/day/rain_showers,20/tsra,40?size=medium") == WI_STORM);
    assert(nws_icon("https://api.weather.gov/icons/land/day/snow,20?size=medium") == WI_SNOW);
    assert(nws_icon("https://api.weather.gov/icons/land/day/wind_sct?size=medium") == WI_PARTLY);
    assert(nws_icon("https://api.weather.gov/icons/land/day/fog") == WI_FOG && nws_icon("nothing") == WI_NONE);
    assert(wmo_icon(0, 0) == WI_MOON && wmo_icon(63, 1) == WI_RAIN && wmo_icon(75, 1) == WI_SNOW && wmo_icon(96, 1) == WI_STORM && wmo_icon(45, 1) == WI_FOG);
}
static void nws(void) {
    char path[200]; struct point p; struct wx w; memset(&w, 0, sizeof w);
    points_path(path, sizeof path, 39.0489, -95.678); EQ(path, "/points/39.0489,-95.678");
    points_path(path, sizeof path, 39.5, -95.0); EQ(path, "/points/39.5,-95");
    char *b = slurp("points.json"); assert(!parse_point(b, &p)); free(b);
    EQ(p.office, "TOP"); assert(p.gx > 0 && p.gy > 0); EQ(p.county, "KSC177"); EQ(p.zone, "KSZ039"); EQ(p.fire, "KSZ039"); EQ(p.radar, "KTWX"); EQ(p.city, "Topeka"); EQ(p.state, "KS");
    assert(parse_point("{\"correlationId\":\"x\",\"title\":\"Data Unavailable For Requested Point\",\"status\":404}", &p) == -1);
    b = slurp("points.json"); assert(!parse_point(b, &p)); free(b);
    forecast_path(path, sizeof path, &p, 1); assert(strstr(path, "/gridpoints/TOP/") && strstr(path, "/forecast/hourly"));

    b = slurp("forecast.json"); assert(!parse_forecast(b, &w)); free(b);
    assert(w.nd == 8 && w.off == -21600); EQ(w.d[0].name, "Overnight"); assert(isnan(w.d[0].hi)); NEAR(c_to_shown(w.d[0].lo, 1), 27);
    EQ(w.d[1].name, "Thursday"); assert(c_to_shown(w.d[1].hi, 1) == 46 && c_to_shown(w.d[1].lo, 1) == 26 && w.d[1].icon == WI_SUN);
    assert(w.d[6].icon == WI_SNOW); assert(w.detail[0]);
    b = slurp("hourly.json"); assert(!parse_hourly(b, &w)); free(b);
    assert(w.nh == HOURS && c_to_shown(w.h[0].temp, 1) == 31 && w.h[0].pop == 0 && w.h[0].icon == WI_MOON); NEAR(w.h[0].wind, 16.09);
    assert(w.h[1].t - w.h[0].t == 3600);
    b = slurp("stations.json"); char name[64]; assert(!parse_stations(b, &p, name, sizeof name)); free(b); EQ(p.station, "KTOP"); assert(strstr(name, "Topeka"));
    observation_path(path, sizeof path, &p); EQ(path, "/stations/KTOP/observations/latest");
    b = slurp("observation.json"); assert(!parse_observation(b, &w)); free(b);
    NEAR(w.temp, 1); NEAR(w.wind, 12.96); assert(isnan(w.gust) && w.wind_dir == 280); NEAR(w.feels, -2.774); NEAR(w.pressure, 1019.3); EQ(w.now_text, "Clear");
    // a station that sent nothing: every value null
    struct wx z; memset(&z, 0, sizeof z);
    assert(parse_observation("{\"properties\":{\"timestamp\":\"2026-12-17T08:30:00+00:00\",\"textDescription\":\"\",\"temperature\":{\"value\":null},\"windSpeed\":{\"value\":null}}}", &z) == -1);
    assert(isnan(z.temp) && isnan(z.wind) && z.wind_dir == -1);
    assert(parse_forecast("<html>busy</html>", &w) == -1 && parse_hourly("{\"properties\":{}}", &w) == -1);
}
static void om(void) {
    struct wx w; memset(&w, 0, sizeof w); char *b = slurp("openmeteo.json"); long long now = 1797498000;
    assert(!parse_om(b, &w, now)); free(b);
    assert(w.have_now && w.off == 0); NEAR(w.temp, 6.4); NEAR(w.wind, 5.8); assert(w.wind_dir == 176); EQ(w.now_text, "Mostly Clear"); assert(w.now_icon == WI_SUN);
    assert(w.nd == 7 && w.d[1].pop == 100 && w.d[1].icon == WI_RAIN); NEAR(w.d[0].hi, 9.7); EQ(w.d[0].name, "Today");
    assert(w.nh == HOURS && w.h[0].t + 3600 > now);
    char path[600]; om_path(path, sizeof path, 51.5085, -0.1257); assert(strstr(path, "latitude=51.5085&longitude=-0.1257&"));
    struct found f[10]; b = slurp("geocoding.json"); int n = parse_geo(b, f, 10); free(b);
    assert(n == 10); EQ(f[0].name, "London"); EQ(f[0].where, "England, United Kingdom"); assert(!f[0].us && f[2].us);
    assert(parse_geo("{\"generationtime_ms\":0.5}", f, 10) == 0 && parse_geo("oops", f, 10) == -1);
    geo_path(path, sizeof path, "São Paulo"); EQ(path, "/v1/search?count=10&language=en&format=json&name=S%C3%A3o%20Paulo");
}
static void alerts(void) {
    char *all = slurp("tornado.json"); struct alert *a = calloc(MAX_ALERTS, sizeof *a); struct told_list told = {0};
    long long now; iso_time("2026-12-14T19:45:00Z", &now, NULL);
    double lat = 28.80, lon = -80.90; const char *zones = "FLC127,FLZ141";   // inside the first area, in Volusia County
    char *b = messages(all, 1, NULL, NULL); int n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 1); EQ(a[0].key, "KMLB.TO.W.0008"); EQ(a[0].event, "Tornado Warning"); assert(a[0].kind == K_WARNING && a[0].near == 1 && a[0].npoly == 10 && a[0].threat == 0);
    assert(strstr(a[0].text, "Edgewater") && strstr(a[0].instruction, "interior room") && a[0].expires > now);
    assert(alert_tell(&told, &a[0], LV_WATCHES, now) == 1);                 // the first message: told
    b = messages(all, 3, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 1 && alert_tell(&told, &a[0], LV_WATCHES, now) == 0);       // its update, and a cancel for the next county: quiet, still listed
    b = messages(all, 5, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 1 && alert_tell(&told, &a[0], LV_WATCHES, now) == 0);
    b = messages(all, 6, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 0);                                                          // expired: gone
    // the same storm seen by the next county over, where only the cancel arrives: never told
    b = messages(all, 3, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, "FLC117", now); free(b); assert(n == 0);
    // after a restart: still told
    char saved[600]; told_text(&told, saved, sizeof saved); struct told_list again; told_read(&again, saved, now);
    assert(again.n == 1); b = messages(all, 2, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 1 && alert_tell(&again, &a[0], LV_WATCHES, now) == 0);
    // a raised threat: told again, once
    b = messages(all, 2, "RADAR INDICATED", "OBSERVED"); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b);
    assert(n == 1 && a[0].threat == 1 && alert_tell(&again, &a[0], LV_WATCHES, now) == 1 && alert_tell(&again, &a[0], LV_WATCHES, now) == 0);
    // far from the area, in the same county: listed, not told
    struct told_list fresh = {0};
    b = messages(all, 1, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, 29.25, -81.35, zones, now); free(b);
    assert(n == 1 && a[0].near == 0 && alert_tell(&fresh, &a[0], LV_ALL, now) == 0);
    // 4 miles outside: told; the setting Off: not
    b = messages(all, 1, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, 28.71, -81.13, zones, now); free(b);
    assert(n == 1 && a[0].near == 1 && alert_tell(&fresh, &a[0], LV_OFF, now) == 0 && alert_tell(&fresh, &a[0], LV_WARNINGS, now) == 1);
    // a test message: never
    b = messages(all, 1, "\"Actual\"", "\"Test\""); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now); free(b); assert(n == 0);
    // a later time: over
    b = messages(all, 1, NULL, NULL); n = parse_alerts(b, a, MAX_ALERTS, lat, lon, zones, now + 3600); free(b); assert(n == 0);
    free(all);
    // a watch: no area, told at the default setting, not at Warnings; the zone list keeps it
    char *w = slurp("watch.json"), *wb = malloc(strlen(w) + 32); if (!wb) abort(); sprintf(wb, "{\"features\":%s}", w); free(w);
    struct alert *x = &a[0]; long long sent; char *s = strstr(wb, "\"sent\""); assert(s && !iso_time(s + strcspn(s, "0123456789"), &sent, NULL));
    n = parse_alerts(wb, a, MAX_ALERTS, 25.5, -80.3, "", sent + 60); assert(n == 1 && x->kind == K_WATCH && x->near == -1 && x->npoly == 0);
    EQ(x->event, "Tornado Watch"); assert(strstr(x->key, ".TO.A.0729"));
    struct told_list t2 = {0}; assert(alert_tell(&t2, x, LV_WARNINGS, sent) == 0 && alert_tell(&t2, x, LV_WATCHES, sent) == 1);
    free(wb);
    // a statement with no VTEC: keyed by its id, listed, never told at the default
    char *st = slurp("statement.json"), *sb = malloc(strlen(st) + 32); if (!sb) abort(); sprintf(sb, "{\"features\":%s}", st); free(st);
    s = strstr(sb, "\"sent\""); assert(s && !iso_time(s + strcspn(s, "0123456789"), &sent, NULL));
    n = parse_alerts(sb, a, MAX_ALERTS, 40, -89, "", sent + 60); assert(n == 1 && x->kind == K_STATEMENT && x->key[0] && !strchr(x->key, ':'));
    assert(alert_tell(&t2, x, LV_WATCHES, sent) == 0); free(sb);
    assert(parse_alerts("<html>", a, MAX_ALERTS, 0, 0, "", 0) == -1);
    assert(alert_icon("Tornado Warning") == WI_STORM && alert_icon("Flash Flood Warning") == WI_RAIN && alert_icon("Winter Storm Watch") == WI_SNOW
           && alert_icon("Wind Chill Advisory") == WI_SNOW && alert_icon("Dense Fog Advisory") == WI_FOG);
    free(a);
}
static void places(void) {
    double lat, lon; int zip; assert(!zip_find("66612", &lat, &lon, &zip) && zip == 66612 && fabs(lat - 39.04) < 0.1 && fabs(lon + 95.68) < 0.1);
    assert(zip_find("00000", &lat, &lon, NULL) == -1 && zip_find("6661", &lat, &lon, NULL) == -1);
    int k = nearest_place(lat, lon); char s[80]; assert(k >= 0); town_name(s, sizeof s, k); EQ(s, "Topeka, KS");
    int f[20], n = town_find("topeka", f, 20); assert(n >= 1); town_name(s, sizeof s, f[0]); EQ(s, "Topeka, KS");
    n = town_find("Springfield", f, 20); assert(n >= 5); town_name(s, sizeof s, f[0]); assert(strstr(s, "Springfield, "));
    n = town_find("springfield, illinois", f, 20); assert(n >= 1); town_name(s, sizeof s, f[0]); EQ(s, "Springfield, IL");
    n = town_find("Springfield MO", f, 20); assert(n >= 1); town_name(s, sizeof s, f[0]); EQ(s, "Springfield, MO");
    n = town_find("New York", f, 20); town_name(s, sizeof s, f[0]); EQ(s, "New York, NY");
    assert(town_find("Qqqqzz", f, 20) == 0 && town_find("  ", f, 20) == 0);
    assert(in_us(39, -95.7) && !in_us(51.5, -0.13) && in_us(21.3, -157.8) && in_us(61.2, -149.9));
    struct places l = {0}; struct place p = {"Topeka, KS", 39.0489, -95.678, 1}, q = {"London", 51.5085, -0.1257, 0}, r = {"A|B;C", 1, 2, 0};
    places_front(&l, &p); places_front(&l, &q); places_front(&l, &r); assert(l.n == 3); EQ(l.p[0].name, "A|B;C");
    places_front(&l, &p); assert(l.n == 3); EQ(l.p[0].name, "Topeka, KS"); EQ(l.p[1].name, "A|B;C");
    char t[600]; places_text(&l, t, sizeof t); struct places m; places_read(&m, t);
    assert(m.n == 3); EQ(m.p[0].name, "Topeka, KS"); EQ(m.p[1].name, "A B C"); NEAR(m.p[2].lat, 51.5085); assert(m.p[0].us && !m.p[2].us);
    places_drop(&m, 0); assert(m.n == 2); EQ(m.p[0].name, "A B C");
    for (int i = 0; i < 7; i++) { struct place z = {"Z", i, i, 0}; places_front(&m, &z); } assert(m.n == MAX_PLACES);
    places_read(&m, "garbage;;|1|2"); assert(m.n == 0);
}
int main(void) { times(); icons(); nws(); om(); alerts(); places(); puts("parts: ok"); return 0; }
