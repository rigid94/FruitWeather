// nws.h - the National Weather Service's answers (api.weather.gov): a point, its forecasts, its nearest station and that
// station's latest observation, read into weather.h's format. No phone, no network: tests/test_parts.c.
#pragma once
#include "weather.h"

#define NWS_HOST "api.weather.gov"
struct point {                     // what /points/{lat},{lon} says about a place
    char office[16]; int gx, gy;    // its forecast grid
    char county[16], zone[16], fire[16], radar[16];   // "KSC177", "KSZ039", ...
    char tz[40], city[48], state[16];
    char station[16];             // the nearest observation station (from .../stations), "" until known
};
// /points/{lat},{lon}: at most 4 decimals and no trailing zeros (anything else is a redirect, which the client doesn't follow)
static void points_path(char *out, size_t cap, double lat, double lon) {
    char a[24], b[24];
    snprintf(a, sizeof a, "%.4f", lat); snprintf(b, sizeof b, "%.4f", lon);
    for (char *s = a; s; s = s == a ? b : NULL) { char *e = s + strlen(s) - 1; while (*e == '0') *e-- = 0; if (*e == '.') *e = 0; if (!strcmp(s, "-0")) strcpy(s, "0"); }
    snprintf(out, cap, "/points/%s,%s", a, b);
}
static void last_part(char *out, size_t cap, const char *url_json) {   // "https://.../zones/county/KSC177" -> "KSC177"
    char u[200]; json_string(u, sizeof u, url_json); const char *s = strrchr(u, '/'); snprintf(out, cap, "%s", s ? s + 1 : "");
}
// 0: read; -1: not a point's answer (outside the US: a 404 with no properties)
static int parse_point(const char *body, struct point *p) {
    memset(p, 0, sizeof *p);
    const char *e0 = body + strlen(body), *a, *b = json_in(body, e0, "properties", &a); if (!b) return -1;
    json_string(p->office, sizeof p->office, json_key(a, b, "gridId"));
    p->gx = json_int(json_key(a, b, "gridX"), -1); p->gy = json_int(json_key(a, b, "gridY"), -1);
    last_part(p->county, sizeof p->county, json_key(a, b, "county")); last_part(p->zone, sizeof p->zone, json_key(a, b, "forecastZone"));
    last_part(p->fire, sizeof p->fire, json_key(a, b, "fireWeatherZone"));
    json_string(p->radar, sizeof p->radar, json_key(a, b, "radarStation")); json_string(p->tz, sizeof p->tz, json_key(a, b, "timeZone"));
    const char *ra, *rb = json_in(a, b, "relativeLocation", &ra), *pa, *pb = rb ? json_in(ra, rb, "properties", &pa) : NULL;
    if (pb) { json_string(p->city, sizeof p->city, json_key(pa, pb, "city")); json_string(p->state, sizeof p->state, json_key(pa, pb, "state")); }
    for (const char *c = p->office; *c; c++) if (*c < 'A' || *c > 'Z') return -1;
    return p->office[0] && p->gx >= 0 && p->gy >= 0 ? 0 : -1;
}
static void forecast_path(char *out, size_t cap, const struct point *p, int hourly) {
    snprintf(out, cap, "/gridpoints/%s/%d,%d/forecast%s", p->office, p->gx, p->gy, hourly ? "/hourly" : "");
}
static void stations_path(char *out, size_t cap, const struct point *p) { snprintf(out, cap, "/gridpoints/%s/%d,%d/stations?limit=3", p->office, p->gx, p->gy); }
static void observation_path(char *out, size_t cap, const struct point *p) { snprintf(out, cap, "/stations/%s/observations/latest", p->station); }

static float mph_to_kmh(const char *s) {   // "10 mph", "10 to 15 mph": the higher
    float v = NONE; for (const char *c = s; *c; c++) if (*c >= '0' && *c <= '9' && (c == s || c[-1] < '0' || c[-1] > '9')) v = (float)atof(c);
    return isnan(v) ? v : v * 1.609344f;
}
static int dir_of(const char *s) {   // "NW" -> 315 (16 points)
    static const char *const P[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
    for (int i = 0; i < 16; i++) if (!strcmp(s, P[i])) return i * 45 / 2;
    return -1;
}
static float period_temp(const char *a, const char *b) {   // in °C, whichever unit it came in
    float t = jf(a, b, "temperature"); char u[8]; json_string(u, sizeof u, json_key(a, b, "temperatureUnit"));
    return isnan(t) ? t : strcmp(u, "C") ? f_to_c(t) : t;
}
// The 12-hour periods: a day (day and night after it) per entry. 0: read, -1: not a forecast
static int parse_forecast(const char *body, struct wx *w) {
    const char *e0 = body + strlen(body), *a, *b = json_in(body, e0, "properties", &a), *pa, *pe; if (!b || !(pe = json_in(a, b, "periods", &pa))) return -1;
    w->nd = 0; w->detail[0] = 0; const char *f, *fe, *p = pa; int first = 1;
    while ((f = json_next(&p, pe, &fe))) {
        char name[24], s[40], icon[200], text[96]; long long t; int off, dayt = json_true(json_key(f, fe, "isDaytime"));
        json_string(s, sizeof s, json_key(f, fe, "startTime")); if (iso_time(s, &t, &off)) continue;
        json_string(name, sizeof name, json_key(f, fe, "name")); json_string(icon, sizeof icon, json_key(f, fe, "icon")); json_string(text, sizeof text, json_key(f, fe, "shortForecast"));
        if (first) { json_string(w->detail, sizeof w->detail, json_key(f, fe, "detailedForecast")); w->off = off; first = 0; }
        float temp = period_temp(f, fe), pv = jvalue(f, fe, "probabilityOfPrecipitation"); int pop = isnan(pv) ? -1 : (int)pv;
        struct day *d = w->nd ? &w->d[w->nd - 1] : NULL;
        if (dayt || !d || (d->t + off) / 86400 != (t + off) / 86400) {   // a new day (or a night with no day before it: tonight)
            if (w->nd == DAYS) break;
            d = &w->d[w->nd++]; memset(d, 0, sizeof *d); d->t = t; d->hi = d->lo = NONE; d->pop = -1;
            snprintf(d->name, sizeof d->name, "%s", name); snprintf(d->text, sizeof d->text, "%s", text); d->icon = nws_icon(icon);
        }
        if (dayt) d->hi = temp; else d->lo = temp;
        if (pop > d->pop) d->pop = pop;
        int ic = nws_icon(icon); if (!dayt && !isnan(d->hi) && icon_rank(ic) > icon_rank(d->icon) && icon_rank(ic) >= icon_rank(WI_RAIN)) d->icon = ic;   // (rain or snow tonight shows on the day)
    }
    return w->nd ? 0 : -1;
}
static int parse_hourly(const char *body, struct wx *w) {
    const char *e0 = body + strlen(body), *a, *b = json_in(body, e0, "properties", &a), *pa, *pe; if (!b || !(pe = json_in(a, b, "periods", &pa))) return -1;
    w->nh = 0; const char *f, *fe, *p = pa;
    while (w->nh < HOURS && (f = json_next(&p, pe, &fe))) {
        char s[40], icon[200], ws[40]; long long t; int off;
        json_string(s, sizeof s, json_key(f, fe, "startTime")); if (iso_time(s, &t, &off)) continue;
        json_string(icon, sizeof icon, json_key(f, fe, "icon")); json_string(ws, sizeof ws, json_key(f, fe, "windSpeed"));
        float pv = jvalue(f, fe, "probabilityOfPrecipitation");
        struct hour *h = &w->h[w->nh++]; h->t = t; h->temp = period_temp(f, fe); h->wind = mph_to_kmh(ws); h->pop = isnan(pv) ? -1 : (int)pv; h->icon = nws_icon(icon);
        if (w->nh == 1) w->off = off;
    }
    return w->nh ? 0 : -1;
}
// The nearest station's id ("KTOP"), and its name for the Now page
static int parse_stations(const char *body, struct point *p, char *name, size_t cap) {
    const char *e0 = body + strlen(body), *fa, *fe = json_in(body, e0, "features", &fa), *f, *ffe, *q = fa;
    if (!fe || !(f = json_next(&q, fe, &ffe))) return -1;
    const char *pa, *pb = json_in(f, ffe, "properties", &pa); if (!pb) return -1;
    json_string(p->station, sizeof p->station, json_key(pa, pb, "stationIdentifier")); json_string(name, cap, json_key(pa, pb, "name"));
    for (const char *c = p->station; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) { p->station[0] = 0; return -1; }
    return p->station[0] ? 0 : -1;
}
// The latest observation: any value may be missing (null). 0: read
static int parse_observation(const char *body, struct wx *w) {
    const char *e0 = body + strlen(body), *a, *b = json_in(body, e0, "properties", &a); if (!b) return -1;
    char s[40], icon[200]; json_string(s, sizeof s, json_key(a, b, "timestamp")); if (iso_time(s, &w->now_t, NULL)) return -1;
    json_string(w->now_text, sizeof w->now_text, json_key(a, b, "textDescription")); json_string(icon, sizeof icon, json_key(a, b, "icon"));
    w->now_icon = nws_icon(icon);
    w->temp = jvalue(a, b, "temperature"); w->wind = jvalue(a, b, "windSpeed"); w->gust = jvalue(a, b, "windGust");
    w->humidity = jvalue(a, b, "relativeHumidity"); w->pressure = jvalue(a, b, "barometricPressure");
    if (!isnan(w->pressure)) w->pressure /= 100;
    float dir = jvalue(a, b, "windDirection"); w->wind_dir = isnan(dir) ? -1 : (int)dir;
    float chill = jvalue(a, b, "windChill"), heat = jvalue(a, b, "heatIndex");
    w->feels = !isnan(chill) ? chill : !isnan(heat) ? heat : w->temp;
    w->have_now = !isnan(w->temp) || w->now_text[0];
    return w->have_now ? 0 : -1;
}
