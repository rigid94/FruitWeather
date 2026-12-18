// chart.c - see chart.h. Soft edges: each pixel takes a mark's colour by how much of it covers the pixel.
#include <math.h>
#include <string.h>
#include "chart.h"

static const uint8_t BG[3] = {0, 0, 0}, GRID[3] = {44, 46, 52}, RAIN[3] = {10, 132, 255}, TEMP[3] = {255, 159, 10};
static void put(uint8_t o[CS][CS][4], int x, int y, const uint8_t c[3], float a) {
    if (x < 0 || y < 0 || x >= CS || y >= CS || a <= 0) return;
    if (a > 1) a = 1;
    for (int i = 0; i < 3; i++) o[y][x][i] = (uint8_t)(o[y][x][i] + (c[i] - o[y][x][i]) * a + .5f);
}
#define TOP 16
#define BOT (CS - 10)
void chart_draw(const struct hour *h, int n, uint8_t o[CS][CS][4], float *lo, float *hi) {
    for (int y = 0; y < CS; y++) for (int x = 0; x < CS; x++) { memcpy(o[y][x], BG, 3); o[y][x][3] = 255; }
    if (n > 24) n = 24;
    for (int x = 0; x < CS; x++) { put(o, x, TOP, GRID, 1); put(o, x, (TOP + BOT) / 2, GRID, .6f); put(o, x, BOT, GRID, 1); }
    *lo = 1e9f; *hi = -1e9f;
    for (int i = 0; i < n; i++) if (!isnan(h[i].temp)) { if (h[i].temp < *lo) *lo = h[i].temp; if (h[i].temp > *hi) *hi = h[i].temp; }
    if (*lo > *hi) { *lo = 0; *hi = 10; }
    if (*hi - *lo < 5) { float m = (*hi + *lo) / 2; *lo = m - 2.5f; *hi = m + 2.5f; }
    if (n < 2) return;
    float step = (float)(CS - 8) / (float)(n - 1), bw = step * 0.62f;
    for (int i = 0; i < n; i++) {   // rain chance: a bar per hour, full height at 100%
        if (h[i].pop <= 0) continue;
        float x = 4 + step * (float)i, top = BOT - (BOT - TOP) * (float)h[i].pop / 100;
        for (int y = (int)top; y < BOT; y++) for (int px = (int)(x - bw / 2); px <= (int)(x + bw / 2); px++) put(o, px, y, RAIN, y == (int)top ? 1 - (top - (int)top) : .55f);
    }
    static float cover[CS][CS]; memset(cover, 0, sizeof cover);   // (one caller: the phone's loop)
    for (int i = 0; i + 1 < n; i++) {
        if (isnan(h[i].temp) || isnan(h[i + 1].temp)) continue;
        float x0 = 4 + step * (float)i, x1 = x0 + step, y0 = BOT - (BOT - TOP) * (h[i].temp - *lo) / (*hi - *lo), y1 = BOT - (BOT - TOP) * (h[i + 1].temp - *lo) / (*hi - *lo);
        float dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy, r = 1.6f;
        for (int y = (int)fminf(y0, y1) - 3; y <= (int)fmaxf(y0, y1) + 3; y++) for (int x = (int)x0 - 3; x <= (int)x1 + 3; x++) {
            if (x < 0 || y < 0 || x >= CS || y >= CS) continue;
            float px = (float)x - x0, py = (float)y - y0, t = (px * dx + py * dy) / l; t = t < 0 ? 0 : t > 1 ? 1 : t;
            float a = r + .5f - hypotf(px - t * dx, py - t * dy); if (a > cover[y][x]) cover[y][x] = a;
        }
    }
    for (int y = 0; y < CS; y++) for (int x = 0; x < CS; x++) put(o, x, y, TEMP, cover[y][x]);
}
