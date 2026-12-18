// radar.c - see radar.h.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radar.h"
#include "map_gen.h"
#include "places_gen.h"
#include "font_gen.h"

#define EARTH 6378137.0
const char *const ZOOM_NAME[ZOOMS] = {"Close", "Region", "Wide"};
static const double ZOOM_KM[ZOOMS] = {50, 150, 450};   // half the square's side, true distance
static const struct { const char *ws, *layer; double lo0, la0, lo1, la1; } LAYERS[] = {
    {"conus", "conus_bref_qcd", -130, 20, -60, 55}, {"alaska", "alaska_bref_qcd", -176, 50, -126, 72},
    {"hawaii", "hawaii_bref_qcd", -164, 15, -151, 26}, {"carib", "carib_bref_qcd", -90, 10, -60, 25}, {"guam", "guam_bref_qcd", 140, 9, 150, 18}};

static double mx(double lon) { return EARTH * lon * M_PI / 180; }
static double my(double lat) { return EARTH * log(tan(M_PI / 4 + lat * M_PI / 360)); }
int radar_layer(double lat, double lon) {
    for (int i = 0; i < 5; i++) if (lon >= LAYERS[i].lo0 && lon <= LAYERS[i].lo1 && lat >= LAYERS[i].la0 && lat <= LAYERS[i].la1) return i;
    return -1;
}
void radar_view(struct radar_view *v, double lat, double lon, int zoom) {
    if (zoom < 0 || zoom >= ZOOMS) zoom = 1;
    double half = ZOOM_KM[zoom] * 1000 / cos(lat * M_PI / 180), x = mx(lon), y = my(lat);
    v->lat = lat; v->lon = lon; v->zoom = zoom; v->layer = radar_layer(lat, lon);
    v->x0 = x - half; v->x1 = x + half; v->y0 = y - half; v->y1 = y + half;
}
void radar_caps_path(char *out, size_t cap, int layer) {
    snprintf(out, cap, "/geoserver/%s/%s/ows?service=WMS&version=1.3.0&request=GetCapabilities", LAYERS[layer].ws, LAYERS[layer].layer);
}
void radar_path(char *out, size_t cap, const struct radar_view *v, const char *time) {
    snprintf(out, cap, "/geoserver/%s/%s/ows?service=WMS&version=1.3.0&request=GetMap&layers=%s&styles=&crs=EPSG:3857&bbox=%.0f,%.0f,%.0f,%.0f"
             "&width=%d&height=%d&format=image/png8&transparent=true&time=%s", LAYERS[v->layer].ws, LAYERS[v->layer].layer, LAYERS[v->layer].layer,
             v->x0, v->y0, v->x1, v->y1, RS, RS, time);
}
int radar_times(const char *xml, char (*times)[TIME_LEN], int max) {
    const char *p = strstr(xml, "<Dimension name=\"time\""); int n = 0;
    if (!p || !(p = strchr(p, '>'))) return 0;
    for (p++; *p && *p != '<' && n < max;) {
        size_t l = strcspn(p, ",<");
        if (l > 15 && l < TIME_LEN) {
            int ok = 1; for (size_t i = 0; i < l; i++) if (!strchr("0123456789-:.TZ", p[i])) ok = 0;
            if (ok) { memcpy(times[n], p, l); times[n][l] = 0; n++; }
        }
        p += l; if (*p == ',') p++;
    }
    return n;
}
static long long secs(const char *t) {   // "2026-12-17T07:03:49.000Z"
    int y, mo, d, h, mi, s; if (sscanf(t, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    y -= mo <= 2; long long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1), doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (era * 146097 + (long long)doe - 719468) * 86400 + h * 3600 + mi * 60 + s;
}
int radar_pick(char (*times)[TIME_LEN], int n, int *picks) {
    int k = 0, back[FRAMES]; if (n < 1) return 0;
    long long last = secs(times[n - 1]), prev = 0;
    for (int i = n - 1; i >= 0 && k < FRAMES; i--) {
        long long t = secs(times[i]); if (last - t > 3600) break;
        if (k && prev - t < 270) continue;
        back[k++] = i; prev = t;
    }
    for (int i = 0; i < k; i++) picks[i] = back[k - 1 - i];
    return k;
}

// ---- drawing
static void blend(uint8_t px[4], const uint8_t c[3], float a) {
    if (a <= 0) return;
    if (a > 1) a = 1;
    float o = px[3] / 255.0f, na = a + o * (1 - a);
    for (int i = 0; i < 3; i++) px[i] = (uint8_t)((c[i] * a + px[i] * o * (1 - a)) / (na > 0 ? na : 1) + 0.5f);
    px[3] = (uint8_t)(na * 255 + 0.5f);
}
static void splat(uint8_t o[RS][RS][4], float x, float y, const uint8_t c[3], float a) {   // a point, shared by its four pixels
    int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - ix, fy = y - iy;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        int px = ix + i, py = iy + j; if (px < 0 || py < 0 || px >= RS || py >= RS) continue;
        float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * a;
        if (w > 0.01f) blend(o[py][px], c, w);
    }
}
static void seg(uint8_t o[RS][RS][4], float x0, float y0, float x1, float y1, const uint8_t c[3], float a) {
    float l = hypotf(x1 - x0, y1 - y0); int n = (int)(l * 2) + 1;
    if ((x0 < -4 && x1 < -4) || (y0 < -4 && y1 < -4) || (x0 > RS + 4 && x1 > RS + 4) || (y0 > RS + 4 && y1 > RS + 4)) return;
    for (int i = 0; i <= n; i++) { float t = (float)i / (float)n; splat(o, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, c, a * 0.55f); }
}
static float sx(const struct radar_view *v, double lon) { return (float)((mx(lon) - v->x0) / (v->x1 - v->x0) * RS); }
static float sy(const struct radar_view *v, double lat) { return (float)((v->y1 - my(lat)) / (v->y1 - v->y0) * RS); }
static int text_w(const char *s) { int w = 0; for (; *s; s++) if (*s >= 32 && *s < 127) w += FONT_G[*s - 32].w - 1; return w; }
static void text(uint8_t o[RS][RS][4], int x, int y, const char *s, const uint8_t c[3]) {
    static const uint8_t DARK[3] = {8, 10, 14};
    for (int pass = 0; pass < 2; pass++) {   // a dark edge, then the letters
        int cx = x;
        for (const char *p = s; *p; p++) {
            if (*p < 32 || *p >= 127) continue;
            int g = *p - 32, w = FONT_G[g].w;
            for (int j = 0; j < FONT_H; j++) for (int i = 0; i < w; i++) {
                float a = FONT_PX[FONT_G[g].at + j * w + i] / 255.0f; if (a <= 0) continue;
                if (pass == 0) { for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int px = cx + i + dx, py = y + j + dy; if (px >= 0 && py >= 0 && px < RS && py < RS) blend(o[py][px], DARK, a * 0.8f); } }
                else { int px = cx + i, py = y + j; if (px >= 0 && py >= 0 && px < RS && py < RS) blend(o[py][px], c, a); }
            }
            cx += w - 1;
        }
    }
}
void radar_map(const struct radar_view *v, uint8_t base[RS][RS][4], uint8_t over[RS][RS][4]) {
    static const uint8_t BG[3] = {22, 26, 34}, COUNTY[3] = {120, 128, 142}, STATE[3] = {200, 206, 216}, NAME[3] = {236, 238, 242}, MARK[3] = {255, 255, 255}, MARK_IN[3] = {255, 69, 58};
    for (int y = 0; y < RS; y++) for (int x = 0; x < RS; x++) { memcpy(base[y][x], BG, 3); base[y][x][3] = 255; }
    memset(over, 0, (size_t)RS * RS * 4);
    // lines (degrees x 1000): what the square shows, a little around it
    double lo0 = v->x0 / EARTH * 180 / M_PI, lo1 = v->x1 / EARTH * 180 / M_PI, la0 = (2 * atan(exp(v->y0 / EARTH)) - M_PI / 2) * 180 / M_PI, la1 = (2 * atan(exp(v->y1 / EARTH)) - M_PI / 2) * 180 / M_PI;
    for (int pass = 0; pass < 2; pass++)   // counties under states
        for (int i = 0; i < MAP_LINES_N; i++) {
            const struct map_line *l = &MAP_LINES[i]; if (l->state != pass) continue;
            if (pass == 0 && v->zoom == ZOOMS - 1) continue;   // (the wide view: states only)
            if (l->x1 / 1000.0 < lo0 || l->x0 / 1000.0 > lo1 || l->y1 / 1000.0 < la0 || l->y0 / 1000.0 > la1) continue;
            float px = 0, py = 0;
            for (unsigned k = 0; k < l->n; k++) {
                float x = sx(v, MAP_XY[l->from + k][0] / 1000.0), y = sy(v, MAP_XY[l->from + k][1] / 1000.0);
                if (k) seg(over, px, py, x, y, pass ? STATE : COUNTY, pass ? 0.9f : 0.45f);
                px = x; py = y;
            }
        }
    // town names: the largest first, none over another or over the marker
    static const int MINPOP[ZOOMS] = {8000, 40000, 250000};
    int box[12][4], nb = 0, cx = RS / 2, cy = RS / 2;
    box[nb][0] = cx - 8; box[nb][1] = cy - 8; box[nb][2] = cx + 8; box[nb][3] = cy + 8; nb++;
    for (int i = 0; i < PLACES_N && nb < 10 && PLACES[i].pop >= MINPOP[v->zoom]; i++) {
        double la = PLACES[i].lat / 10000.0, lo = PLACES[i].lon / 10000.0; if (lo < lo0 || lo > lo1 || la < la0 || la > la1) continue;
        const char *nm = PLACE_NAMES + PLACES[i].name; int w = text_w(nm), x = (int)sx(v, lo), y = (int)sy(v, la);
        int b[4] = {x - w / 2 - 2, y - FONT_H - 2, x + w / 2 + 2, y + 3};
        if (b[0] < 2 || b[2] > RS - 2 || b[1] < 2 || b[3] > RS - 2) continue;
        int clash = 0; for (int k = 0; k < nb && !clash; k++) clash = b[0] < box[k][2] && b[2] > box[k][0] && b[1] < box[k][3] && b[3] > box[k][1];
        if (clash) continue;
        memcpy(box[nb++], b, sizeof b);
        splat(over, (float)x, (float)y, NAME, 1); splat(over, (float)x + .5f, (float)y + .5f, NAME, 1);
        text(over, x - w / 2, y - FONT_H - 1, nm, NAME);
    }
    // the place: a red dot in a white ring
    for (int y = cy - 7; y <= cy + 7; y++) for (int x = cx - 7; x <= cx + 7; x++) {
        float d = hypotf((float)x - cx + .5f, (float)y - cy + .5f);
        float ring = 1.2f - fabsf(d - 4.5f), dot = 3.2f - d, edge = 1.2f - fabsf(d - 6.0f);
        if (edge > 0) blend(over[y][x], (const uint8_t[3]){0, 0, 0}, edge > 1 ? .7f : edge * .7f);
        if (ring > 0) blend(over[y][x], MARK, ring > 1 ? 1 : ring);
        if (dot > 0) blend(over[y][x], MARK_IN, dot > 1 ? 1 : dot);
    }
}
void radar_compose(uint8_t base[RS][RS][4], const uint8_t *rain, uint8_t over[RS][RS][4], uint8_t out[RS][RS][4]) {
    for (int y = 0; y < RS; y++) for (int x = 0; x < RS; x++) {
        float c[3] = {base[y][x][0], base[y][x][1], base[y][x][2]};
        if (rain) { const uint8_t *r = rain + ((size_t)y * RS + x) * 4; float a = r[3] / 255.0f * 0.9f; for (int i = 0; i < 3; i++) c[i] += (r[i] - c[i]) * a; }
        float a = over[y][x][3] / 255.0f; for (int i = 0; i < 3; i++) c[i] += (over[y][x][i] - c[i]) * a;
        for (int i = 0; i < 3; i++) out[y][x][i] = (uint8_t)(c[i] + 0.5f);
        out[y][x][3] = 255;
    }
}
