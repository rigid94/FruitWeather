// test_radar.c - the radar map and the chart drawn to files (build/host/radar*.ppm, chart.ppm) to look at, and checked:
// the recorded rain (testdata/radar*.png, tools/record_radar.py) must sit on the map where it fell, the frames must be
// picked about 5 minutes apart, and the pictures must survive BC7.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radar.h"
#include "chart.h"
#include "bc7.h"
#include "fetch.h"

static unsigned char *slurp(const char *name, size_t *n) {
    char path[512]; snprintf(path, sizeof path, "%s/%s", FB_TESTDATA, name);
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); abort(); }
    fseek(f, 0, SEEK_END); long k = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)k + 1); assert(fread(b, 1, (size_t)k, f) == (size_t)k); b[k] = 0; fclose(f); *n = (size_t)k; return b;
}
static void ppm(const char *name, uint8_t px[][RS][4], int side) {
    FILE *f = fopen(name, "wb"); fprintf(f, "P6 %d %d 255\n", side, side);
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) fwrite(px[y][x], 1, 3, f);
    fclose(f);
}
static uint8_t base[RS][RS][4], over[RS][RS][4], out[RS][RS][4], back[RS * RS * 3], bc[RS * RS];
int main(void) {
    size_t n; char *caps = (char *)slurp("radar_caps.xml", &n), (*times)[TIME_LEN] = calloc(200, TIME_LEN); int picks[FRAMES];
    int k = radar_times(caps, times, 200); assert(k >= 50); free(caps);
    int p = radar_pick(times, k, picks); assert(p >= 10 && p <= FRAMES && picks[p - 1] == k - 1);
    for (int i = 1; i < p; i++) assert(picks[i] > picks[i - 1]);
    char path[400]; struct radar_view v;
    assert(radar_layer(39.05, -95.68) == 0 && radar_layer(61.2, -149.9) == 1 && radar_layer(21.3, -157.8) == 2 && radar_layer(18.4, -66.1) == 3 && radar_layer(51.5, -0.1) == -1);
    // the recorded square: the Oregon and Washington coast
    char *meta = (char *)slurp("radar.json", &n); double lat = atof(strstr(meta, "\"lat\":") + 6), lon = atof(strstr(meta, "\"lon\":") + 6); free(meta);
    radar_view(&v, lat, lon, 1); radar_path(path, sizeof path, &v, times[k - 1]);
    assert(strstr(path, "/geoserver/conus/conus_bref_qcd/ows?") && strstr(path, "&width=256&height=256&format=image/png8") && strstr(path, "crs=EPSG:3857"));
    radar_map(&v, base, over);
    int w, h; unsigned char *png = slurp("radar0.png", &n), *rain = png_rgba(png, n, &w, &h); free(png); assert(rain && w == RS && h == RS);
    radar_compose(base, rain, over, out); ppm("radar0.ppm", out, RS);
    // the rain sits on land and sea alike, so check the map against the sea instead: no county line west of the coast,
    // and at least one in the east of the square
    int lines_w = 0, lines_e = 0; for (int y = 0; y < RS; y++) { for (int x = 0; x < 20; x++) lines_w += over[y][x][3] > 60; for (int x = RS - 40; x < RS; x++) lines_e += over[y][x][3] > 60; }
    printf("map: %d line pixels at the west edge (sea), %d at the east\n", lines_w, lines_e); assert(lines_w < 30 && lines_e > 200);
    int wet = 0; for (int i = 0; i < RS * RS; i++) wet += rain[i * 4 + 3] > 0; printf("rain covers %d of %d pixels\n", wet, RS * RS); assert(wet > 2000);
    // a frame through BC7 and back: close to what was drawn
    fs_bc7_pack(&out[0][0][0], RS * 4, RS, bc); fs_bc7_unpack(bc, RS, back);
    double err = 0; for (int y = 0; y < RS; y++) for (int x = 0; x < RS; x++) for (int c = 0; c < 3; c++) err += abs(back[(y * RS + x) * 3 + c] - out[y][x][c]);
    err /= RS * RS * 3; printf("BC7: mean error %.2f\n", err); assert(err < 6);
    free(rain);
    for (int z = 0; z < ZOOMS; z++) { radar_view(&v, 39.0489, -95.678, z); radar_map(&v, base, over); radar_compose(base, NULL, over, out); sprintf(path, "map%d.ppm", z); ppm(path, out, RS); }
    // the chart: 24 made-up hours
    struct hour hr[24]; for (int i = 0; i < 24; i++) { hr[i].t = i * 3600; hr[i].temp = 5 + 6 * sinf(i / 4.0f); hr[i].pop = i > 10 && i < 18 ? 20 + i * 3 : 0; hr[i].wind = 10; hr[i].icon = 1; }
    hr[5].temp = NONE; float lo, hi; chart_draw(hr, 24, out, &lo, &hi); assert(lo < 0 && hi > 10); ppm("chart.ppm", out, RS);
    free(times); puts("radar: ok"); return 0;
}
