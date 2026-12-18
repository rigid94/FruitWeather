// places.h - finding a US place with no request: ZIP codes (zips_gen.h) and towns (places_gen.h), both from the Census
// Bureau. The saved places, as the settings keep them. No phone, no network: tests/test_parts.c.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "zips_gen.h"
#include "places_gen.h"
#include "openmeteo.h"

#define MAX_PLACES 5
struct place { char name[64]; double lat, lon; int us; };
struct places { struct place p[MAX_PLACES]; int n; };

static const char *const STATE_NAMES[][2] = {
    {"AL", "Alabama"}, {"AK", "Alaska"}, {"AZ", "Arizona"}, {"AR", "Arkansas"}, {"CA", "California"}, {"CO", "Colorado"}, {"CT", "Connecticut"},
    {"DE", "Delaware"}, {"DC", "District of Columbia"}, {"FL", "Florida"}, {"GA", "Georgia"}, {"HI", "Hawaii"}, {"ID", "Idaho"}, {"IL", "Illinois"},
    {"IN", "Indiana"}, {"IA", "Iowa"}, {"KS", "Kansas"}, {"KY", "Kentucky"}, {"LA", "Louisiana"}, {"ME", "Maine"}, {"MD", "Maryland"},
    {"MA", "Massachusetts"}, {"MI", "Michigan"}, {"MN", "Minnesota"}, {"MS", "Mississippi"}, {"MO", "Missouri"}, {"MT", "Montana"},
    {"NE", "Nebraska"}, {"NV", "Nevada"}, {"NH", "New Hampshire"}, {"NJ", "New Jersey"}, {"NM", "New Mexico"}, {"NY", "New York"},
    {"NC", "North Carolina"}, {"ND", "North Dakota"}, {"OH", "Ohio"}, {"OK", "Oklahoma"}, {"OR", "Oregon"}, {"PA", "Pennsylvania"},
    {"RI", "Rhode Island"}, {"SC", "South Carolina"}, {"SD", "South Dakota"}, {"TN", "Tennessee"}, {"TX", "Texas"}, {"UT", "Utah"},
    {"VT", "Vermont"}, {"VA", "Virginia"}, {"WA", "Washington"}, {"WV", "West Virginia"}, {"WI", "Wisconsin"}, {"WY", "Wyoming"}, {"PR", "Puerto Rico"},
};
#define STATES_N ((int)(sizeof STATE_NAMES / sizeof STATE_NAMES[0]))

static int zip_find(const char *text, double *lat, double *lon, int *zip_out) {
    while (*text == ' ') text++;
    int n = 0, zip = 0;
    while (n < 5 && text[n] >= '0' && text[n] <= '9') zip = zip * 10 + (text[n++] - '0');
    if (n != 5 || (text[5] && text[5] != ' ' && text[5] != '-')) return -1;
    int a = 0, b = ZIPS_N - 1;
    while (a <= b) {
        int m = (a + b) / 2;
        if (ZIPS[m].zip == zip) { *lat = ZIPS[m].lat / 10000.0; *lon = ZIPS[m].lon / 10000.0; if (zip_out) *zip_out = zip; return 0; }
        if (ZIPS[m].zip < zip) a = m + 1; else b = m - 1;
    }
    return -1;
}
// The town with people nearest to a point (for a ZIP code's name); -1: none within 30 km
static int nearest_place(double lat, double lon) {
    double kx = cos(lat * M_PI / 180), best = 0.3 * 0.3; int k = -1;
    for (int i = 0; i < PLACES_N && PLACES[i].pop >= 1000; i++) {
        double dy = PLACES[i].lat / 10000.0 - lat, dx = (PLACES[i].lon / 10000.0 - lon) * kx, d = dx * dx + dy * dy;
        if (d < best) { best = d; k = i; }
    }
    return k;
}
static int same_text(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0; return 1; }
// "Topeka", "topeka ks", "Topeka, Kansas", "New York": towns whose name starts with the words, the largest first. How many
static int town_find(const char *text, int *out, int max) {
    char q[64], st[4] = ""; snprintf(q, sizeof q, "%s", text);
    for (char *c = q; *c; c++) if (*c == ',') *c = ' ';
    size_t n = strlen(q); while (n && q[n - 1] == ' ') q[--n] = 0;
    char *s = q; while (*s == ' ') s++;
    for (int i = 0; i < STATES_N && !st[0]; i++) {   // a state at the end: its two letters or its name
        for (int k = 0; k < 2 && !st[0]; k++) {
            size_t l = strlen(STATE_NAMES[i][k]), m = strlen(s);
            if (m > l + 1 && s[m - l - 1] == ' ' && same_text(s + m - l, STATE_NAMES[i][k], l)) { snprintf(st, sizeof st, "%s", STATE_NAMES[i][0]); s[m - l - 1] = 0; }
        }
    }
    n = strlen(s); while (n && s[n - 1] == ' ') s[--n] = 0;
    if (!n) return 0;
    int k = 0;
    for (int pass = 0; pass < 2 && k < max; pass++)   // whole names first ("Paris" before "Parishville"), then the names it starts
        for (int i = 0; i < PLACES_N && k < max; i++) {
            const char *nm = PLACE_NAMES + PLACES[i].name; size_t l = strlen(nm);
            if (st[0] && strcmp(PLACES[i].st, st)) continue;
            if (l < n || !same_text(nm, s, n)) continue;
            if ((l == n) != (pass == 0)) continue;
            out[k++] = i;
        }
    return k;
}
static void town_name(char *out, size_t cap, int i) { snprintf(out, cap, "%s, %s", PLACE_NAMES + PLACES[i].name, PLACES[i].st); }
// The US's own places and territories, roughly (Open-Meteo's answers say for themselves)
static int in_us(double lat, double lon) {
    return (lat > 24 && lat < 50 && lon > -125.5 && lon < -66) || (lat > 51 && lat < 72 && lon > -180 && lon < -129) ||
           (lat > 18.5 && lat < 22.5 && lon > -161 && lon < -154) || (lat > 17.5 && lat < 18.8 && lon > -68 && lon < -64.5) ||
           (lat > 13 && lat < 21 && lon > 144 && lon < 146.5);
}

// ---- saved places: "name|lat|lon|us" joined with ";" (names never hold either sign: they're replaced)
static void places_read(struct places *l, const char *s) {
    l->n = 0;
    while (*s && l->n < MAX_PLACES) {
        struct place p; char name[64]; int used = 0;
        if (sscanf(s, "%63[^|;]|%lf|%lf|%d%n", name, &p.lat, &p.lon, &p.us, &used) == 4 && p.lat >= -90 && p.lat <= 90 && p.lon >= -180 && p.lon <= 180) {
            snprintf(p.name, sizeof p.name, "%s", name); l->p[l->n++] = p;
        }
        s += strcspn(s, ";"); if (*s) s++;
    }
}
static void places_text(const struct places *l, char *out, size_t cap) {
    size_t n = 0; out[0] = 0;
    for (int i = 0; i < l->n; i++) {
        char nm[64]; snprintf(nm, sizeof nm, "%s", l->p[i].name); for (char *c = nm; *c; c++) if (*c == '|' || *c == ';') *c = ' ';
        int k = snprintf(out + n, cap - n, "%s%s|%.4f|%.4f|%d", i ? ";" : "", nm, l->p[i].lat, l->p[i].lon, l->p[i].us);
        if (k < 0 || n + (size_t)k >= cap) break;
        n += (size_t)k;
    }
}
// Put p first (the place shown and watched): a place already saved moves up, a new one pushes the last out
static void places_front(struct places *l, const struct place *p) {
    int at = l->n;
    for (int i = 0; i < l->n; i++) if (fabs(l->p[i].lat - p->lat) < 1e-4 && fabs(l->p[i].lon - p->lon) < 1e-4) at = i;
    if (at == l->n) { if (l->n < MAX_PLACES) l->n++; at = l->n - 1; }
    memmove(&l->p[1], &l->p[0], sizeof l->p[0] * (size_t)at); l->p[0] = *p;
}
static void places_drop(struct places *l, int i) { if (i < 0 || i >= l->n) return; memmove(&l->p[i], &l->p[i + 1], sizeof l->p[0] * (size_t)(l->n - i - 1)); l->n--; }
