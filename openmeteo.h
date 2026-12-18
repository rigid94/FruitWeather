// openmeteo.h - Open-Meteo's forecast (outside the US) and its place search, read into weather.h's format.
// Weather data by Open-Meteo.com (CC BY 4.0); place names from GeoNames. No phone, no network: tests/test_parts.c.
#pragma once
#include "weather.h"

#define OM_HOST "api.open-meteo.com"
#define GEO_HOST "geocoding-api.open-meteo.com"
static void om_path(char *out, size_t cap, double lat, double lon) {
    snprintf(out, cap, "/v1/forecast?latitude=%.4f&longitude=%.4f&timezone=auto&timeformat=unixtime&forecast_days=7"
             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m,wind_direction_10m,wind_gusts_10m,pressure_msl"
             "&hourly=temperature_2m,precipitation_probability,weather_code,is_day,wind_speed_10m"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max", lat, lon);
}
// The numbers of array `key` in a..b (null: NONE); how many (at most max)
static int json_floats(const char *a, const char *b, const char *key, double *out, int max) {
    const char *p, *e = json_in(a, b, key, &p); int n = 0; if (!e || *p != '[') return 0;
    for (p++; p < e && n < max;) {
        while (p < e && js_space(*p)) p++;
        if (*p == ']') break;
        if (!strncmp(p, "null", 4)) out[n++] = NAN; else { int ok; out[n] = json_number(p, &ok); if (!ok) break; n++; }
        while (p < e && *p != ',' && *p != ']') p++;
        if (*p == ',') p++;
    }
    return n;
}
static int parse_om(const char *body, struct wx *w, long long now) {
    const char *e0 = body + strlen(body), *a, *b;
    if (!json_key(body, e0, "utc_offset_seconds")) return -1;
    w->off = json_int(json_key(body, e0, "utc_offset_seconds"), 0);
    if ((b = json_in(body, e0, "current", &a))) {
        int code = json_int(json_key(a, b, "weather_code"), -1), day = json_int(json_key(a, b, "is_day"), 1);
        w->now_t = json_int(json_key(a, b, "time"), 0); w->temp = jf(a, b, "temperature_2m"); w->feels = jf(a, b, "apparent_temperature");
        w->humidity = jf(a, b, "relative_humidity_2m"); w->wind = jf(a, b, "wind_speed_10m"); w->gust = jf(a, b, "wind_gusts_10m"); w->pressure = jf(a, b, "pressure_msl");
        float dir = jf(a, b, "wind_direction_10m"); w->wind_dir = isnan(dir) ? -1 : (int)dir;
        snprintf(w->now_text, sizeof w->now_text, "%s", code >= 0 ? wmo_text(code) : ""); w->now_icon = code >= 0 ? wmo_icon(code, day) : WI_NONE;
        w->have_now = !isnan(w->temp);
    }
    static double t[200], v1[200], v2[200], v3[200], v4[200], v5[200];   // (one caller at a time: the request worker)
    w->nh = 0;
    if ((b = json_in(body, e0, "hourly", &a))) {
        int n = json_floats(a, b, "time", t, 200);
        int n1 = json_floats(a, b, "temperature_2m", v1, 200), n2 = json_floats(a, b, "precipitation_probability", v2, 200), n3 = json_floats(a, b, "weather_code", v3, 200),
            n4 = json_floats(a, b, "is_day", v4, 200), n5 = json_floats(a, b, "wind_speed_10m", v5, 200);
        for (int i = 0; i < n && w->nh < HOURS; i++) {
            if ((long long)t[i] + 3600 <= now) continue;   // (the past hours of today)
            struct hour *h = &w->h[w->nh++]; h->t = (long long)t[i];
            h->temp = i < n1 ? (float)v1[i] : NONE; h->pop = i < n2 && !isnan(v2[i]) ? (int)v2[i] : -1; h->wind = i < n5 ? (float)v5[i] : NONE;
            h->icon = i < n3 && !isnan(v3[i]) ? wmo_icon((int)v3[i], i < n4 ? v4[i] != 0 : 1) : WI_NONE;
        }
    }
    w->nd = 0;
    if ((b = json_in(body, e0, "daily", &a))) {
        static const char *const D[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        int n = json_floats(a, b, "time", t, 200);
        int n1 = json_floats(a, b, "temperature_2m_max", v1, 200), n2 = json_floats(a, b, "temperature_2m_min", v2, 200), n3 = json_floats(a, b, "weather_code", v3, 200),
            n4 = json_floats(a, b, "precipitation_probability_max", v4, 200);
        for (int i = 0; i < n && w->nd < DAYS; i++) {
            struct day *d = &w->d[w->nd++]; memset(d, 0, sizeof *d); d->t = (long long)t[i];
            d->hi = i < n1 ? (float)v1[i] : NONE; d->lo = i < n2 ? (float)v2[i] : NONE; d->pop = i < n4 && !isnan(v4[i]) ? (int)v4[i] : -1;
            int code = i < n3 && !isnan(v3[i]) ? (int)v3[i] : -1; d->icon = code >= 0 ? wmo_icon(code, 1) : WI_NONE;
            snprintf(d->text, sizeof d->text, "%s", code >= 0 ? wmo_text(code) : "");
            snprintf(d->name, sizeof d->name, "%s", (d->t + w->off) / 86400 == (now + w->off) / 86400 ? "Today" : D[weekday_of(d->t, w->off)]);
        }
    }
    return w->have_now || w->nd ? 0 : -1;
}

// ---- the place search
struct found { char name[64], where[64]; double lat, lon; int us; };   // name "London", where "England, United Kingdom"
static void geo_path(char *out, size_t cap, const char *name) {
    size_t n = (size_t)snprintf(out, cap, "/v1/search?count=10&language=en&format=json&name=");
    for (const unsigned char *c = (const unsigned char *)name; *c && n + 4 < cap; c++)
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '.') out[n++] = (char)*c;
        else n += (size_t)snprintf(out + n, cap - n, "%%%02X", *c);
    out[n] = 0;
}
static int parse_geo(const char *body, struct found *f, int max) {
    const char *e0 = body + strlen(body), *ra, *re = json_in(body, e0, "results", &ra), *r, *rend, *p = ra; int n = 0;
    if (!re) return json_key(body, e0, "generationtime_ms") ? 0 : -1;   // (no matches: no "results" at all)
    while (n < max && (r = json_next(&p, re, &rend))) {
        struct found *x = &f[n]; char a1[48], co[48], cc[16]; int ok1, ok2;
        x->lat = json_number(json_key(r, rend, "latitude"), &ok1); x->lon = json_number(json_key(r, rend, "longitude"), &ok2);
        if (!ok1 || !ok2) continue;
        json_string(x->name, sizeof x->name, json_key(r, rend, "name")); json_string(a1, sizeof a1, json_key(r, rend, "admin1"));
        json_string(co, sizeof co, json_key(r, rend, "country")); json_string(cc, sizeof cc, json_key(r, rend, "country_code"));
        snprintf(x->where, sizeof x->where, "%s%s%s", a1, a1[0] && co[0] ? ", " : "", co);
        x->us = !strcmp(cc, "US") || !strcmp(cc, "PR") || !strcmp(cc, "GU") || !strcmp(cc, "VI") || !strcmp(cc, "AS") || !strcmp(cc, "MP");
        if (x->name[0]) n++;
    }
    return n;
}
