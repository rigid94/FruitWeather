// weather.h - one forecast format for both sources (nws.h, openmeteo.h), the weather icons, times and units.
// No phone, no network: tests/test_parts.c.
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "json.h"

#define NONE NAN                  // a value the source didn't give
#define HOURS 48
#define DAYS 8

// the list's and the Now page's pictures (layout.py ICONS, in this order); 0: none
enum { WI_NONE, WI_SUN, WI_MOON, WI_PARTLY, WI_CLOUD, WI_RAIN, WI_STORM, WI_SNOW, WI_FOG, WI_N };
enum { SRC_NWS = 1, SRC_OM };

struct hour { long long t; float temp, wind; int pop, icon; };                     // °C, km/h, % (-1: not given)
struct day { long long t; char name[24], text[96]; float hi, lo; int pop, icon; };  // name: "Thursday"; text: the day's short forecast
struct wx {
    int src; long long got;                       // when it arrived (unix)
    int off;                                      // the place's UTC offset in seconds (the source's)
    // now: an observation (NWS) or the model's current values (Open-Meteo)
    int have_now; long long now_t; char now_text[64]; int now_icon;
    float temp, feels, wind, gust, humidity, pressure; int wind_dir;   // °C, km/h, %, hPa, degrees (-1)
    char station[64];                             // where the observation was made (NWS)
    struct hour h[HOURS]; int nh;
    struct day d[DAYS]; int nd;
    char detail[400];                             // NWS: the first period's detailed forecast
};

// ---- times: "2026-12-17T18:00:00-06:00" (or "...Z", or "+00:00", seconds optional)
static long long days_civil(int y, int m, int d) {   // days since 1970-01-01 (Howard Hinnant's)
    y -= m <= 2; long long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1), doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}
static void civil(long long days, int *y, int *m, int *d) {
    days += 719468; long long era = (days >= 0 ? days : days - 146096) / 146097; unsigned doe = (unsigned)(days - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1); *m = (int)(mp < 10 ? mp + 3 : mp - 9); *y = (int)(yoe + era * 400 + (*m <= 2));
}
// 0: read (*t unix, *off the offset it was written in, seconds); -1: not a time
static int iso_time(const char *s, long long *t, int *off) {
    int y, mo, d, h, mi, sec = 0, n = 0;
    if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d%n", &y, &mo, &d, &h, &mi, &n) != 5) return -1;
    s += n; if (*s == ':') { sec = atoi(s + 1); s += 3; }
    if (*s == '.') while (*++s >= '0' && *s <= '9') {}
    int o = 0;
    if ((*s == '+' || *s == '-') && s[1] >= '0' && s[1] <= '9') o = (*s == '-' ? -1 : 1) * (atoi(s + 1) * 3600 + atoi(s + 4) * 60);
    if (y < 1970 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return -1;
    *t = days_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + sec - o; if (off) *off = o;
    return 0;
}
static int weekday_of(long long t, int off) { return (int)((((t + off) / 86400) % 7 + 11) % 7); }   // 0: Sunday
// "8:15 PM" (or "20:15"); with_day: "Thu 8:15 PM" when it isn't today, "Dec 19, 8:15 PM" further off
static void clock_text(char *out, size_t cap, long long t, int off, int h24, int with_day, long long now) {
    static const char *const D[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, *const M[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    long long l = t + off, day = l / 86400, today = (now + off) / 86400; int s = (int)(l % 86400), h = s / 3600, mi = s / 60 % 60;
    char hm[16], dd[24] = "";
    if (h24) snprintf(hm, sizeof hm, "%02d:%02d", h, mi); else snprintf(hm, sizeof hm, "%d:%02d %s", h % 12 ? h % 12 : 12, mi, h < 12 ? "AM" : "PM");
    if (with_day && day != today) {
        if (day > today - 6 && day < today + 6) snprintf(dd, sizeof dd, "%s ", D[weekday_of(t, off)]);
        else { int y, m, d; civil(day, &y, &m, &d); snprintf(dd, sizeof dd, "%s %d, ", M[m - 1], d); }
    }
    snprintf(out, cap, "%s%s", dd, hm);
}
static void hour_text(char *out, size_t cap, long long t, int off, int h24) {   // "3 PM" / "15:00"
    int h = (int)(((t + off) % 86400 + 86400) % 86400 / 3600);
    if (h24) snprintf(out, cap, "%02d:00", h); else snprintf(out, cap, "%d %s", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM");
}

// ---- units
static int c_to_shown(float c, int fahrenheit) { return (int)lroundf(fahrenheit ? c * 9 / 5 + 32 : c); }
static void temp_text(char *out, size_t cap, float c, int fahrenheit) {   // "72°" ("--" when not given)
    if (isnan(c)) snprintf(out, cap, "--"); else snprintf(out, cap, "%d\xC2\xB0", c_to_shown(c, fahrenheit));
}
static const char *compass(int deg) {
    static const char *const P[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return deg < 0 ? "" : P[((deg % 360) * 2 + 45) / 90 % 8];
}
static void wind_text(char *out, size_t cap, float kmh, float gust, int dir, int mph) {   // "S 10 mph, gusts 25"
    if (isnan(kmh)) { snprintf(out, cap, "--"); return; }
    int v = (int)lroundf(mph ? kmh / 1.609344f : kmh), g = isnan(gust) ? 0 : (int)lroundf(mph ? gust / 1.609344f : gust);
    if (!v) { snprintf(out, cap, "Calm"); return; }
    snprintf(out, cap, "%s%s%d %s", compass(dir), dir >= 0 ? " " : "", v, mph ? "mph" : "km/h");
    if (g > v + 4) { size_t n = strlen(out); snprintf(out + n, cap - n, ", gusts %d", g); }
}
static float f_to_c(float f) { return (f - 32) * 5 / 9; }

// ---- icons
static int icon_rank(int i) { static const int R[WI_N] = {0, 1, 1, 2, 3, 5, 7, 6, 4}; return i > 0 && i < WI_N ? R[i] : 0; }
// An NWS icon code ("tsra_sct", "bkn", ...) at day or night
static int nws_code_icon(const char *c, size_t n, int night) {
#define IS(s) (n == sizeof(s) - 1 && !memcmp(c, s, n))
#define STARTS(s) (n >= sizeof(s) - 1 && !memcmp(c, s, sizeof(s) - 1))
    if (STARTS("tsra") || IS("tornado") || IS("hurricane") || IS("tropical_storm")) return WI_STORM;
    if (IS("snow") || IS("blizzard") || IS("snow_sleet") || IS("snow_fzra") || IS("rain_snow") || IS("sleet")) return WI_SNOW;
    if (STARTS("rain") || IS("fzra")) return WI_RAIN;
    if (IS("fog") || IS("haze") || IS("smoke") || IS("dust")) return WI_FOG;
    if (IS("ovc") || IS("wind_ovc")) return WI_CLOUD;
    if (IS("sct") || IS("bkn") || IS("wind_sct") || IS("wind_bkn")) return night ? WI_CLOUD : WI_PARTLY;
    return night ? WI_MOON : WI_SUN;   // skc, few, wind_skc, wind_few, hot, cold
#undef IS
#undef STARTS
}
// ".../icons/land/night/rain_showers,20/tsra,40?size=medium": the worse of its two halves
static int nws_icon(const char *url) {
    const char *p = url ? strstr(url, "/icons/land/") : NULL; if (!p) return WI_NONE;
    p += 12; int night = !strncmp(p, "night/", 6); p = strchr(p, '/'); if (!p) return WI_NONE;
    int best = WI_NONE;
    for (p++; *p && *p != '?' && *p != '"';) {
        size_t n = strcspn(p, ",/?\""); int i = nws_code_icon(p, n, night);
        if (icon_rank(i) > icon_rank(best)) best = i;
        p += n; if (*p == ',') p += strcspn(p, "/?\""); if (*p == '/') p++;
    }
    return best;
}
// WMO weather codes (Open-Meteo)
static int wmo_icon(int code, int day) {
    if (code <= 1) return day ? WI_SUN : WI_MOON;
    if (code == 2) return day ? WI_PARTLY : WI_CLOUD;
    if (code == 3) return WI_CLOUD;
    if (code == 45 || code == 48) return WI_FOG;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WI_SNOW;
    if (code >= 95) return WI_STORM;
    if (code >= 51) return WI_RAIN;
    return WI_CLOUD;
}
static const char *wmo_text(int code) {
    switch (code) {
    case 0: return "Clear"; case 1: return "Mostly Clear"; case 2: return "Partly Cloudy"; case 3: return "Cloudy";
    case 45: return "Fog"; case 48: return "Freezing Fog";
    case 51: case 53: case 55: return "Drizzle"; case 56: case 57: return "Freezing Drizzle";
    case 61: return "Light Rain"; case 63: return "Rain"; case 65: return "Heavy Rain"; case 66: case 67: return "Freezing Rain";
    case 71: return "Light Snow"; case 73: return "Snow"; case 75: return "Heavy Snow"; case 77: return "Snow Grains";
    case 80: return "Light Showers"; case 81: return "Showers"; case 82: return "Heavy Showers"; case 85: case 86: return "Snow Showers";
    case 95: return "Thunderstorms"; case 96: case 99: return "Thunderstorms With Hail";
    default: return "";
    }
}

// ---- JSON helpers for both sources
static float jf(const char *a, const char *b, const char *key) {   // a number, or NONE (null / missing)
    int ok; const char *v = json_key(a, b, key); double d = json_number(v, &ok); return ok ? (float)d : NONE;
}
static float jvalue(const char *a, const char *b, const char *key) {   // NWS: {"unitCode": ..., "value": 12.3}
    const char *f, *e = json_in(a, b, key, &f); return e ? jf(f, e, "value") : NONE;
}
