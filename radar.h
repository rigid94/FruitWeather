// radar.h - the Radar page: our own map of the place (Census state and county lines, town names, a marker), the
// NWS's rain picture for the same square (opengeo.ncep.noaa.gov, Web Mercator) laid over it, and which past pictures to
// show. No phone, no network: tests/test_radar.c.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define RADAR_HOST "opengeo.ncep.noaa.gov"
#define RS 256                       // the picture's side
#define ZOOMS 3
#define FRAMES 12                    // the last hour, about 5 minutes apart
#define TIME_LEN 32
extern const char *const ZOOM_NAME[ZOOMS];
struct radar_view { double lat, lon, x0, y0, x1, y1; int zoom, layer; };
int radar_layer(double lat, double lon);             // which NWS radar mosaic covers the place; -1: none (outside the US)
void radar_view(struct radar_view *v, double lat, double lon, int zoom);
void radar_caps_path(char *out, size_t cap, int layer);
void radar_path(char *out, size_t cap, const struct radar_view *v, const char *time);
// The times the mosaic has (GetCapabilities), oldest first, and from them the frames to show: picks[] indexes, oldest first
int radar_times(const char *xml, char (*times)[TIME_LEN], int max);
int radar_pick(char (*times)[TIME_LEN], int n, int *picks);
// The map without rain: base (RGBx, opaque) and over (RGBA: lines, names, the marker)
void radar_map(const struct radar_view *v, uint8_t base[RS][RS][4], uint8_t over[RS][RS][4]);
// One frame: base, then rain (RGBA RS x RS, or NULL), then over -> out (RGBx)
void radar_compose(uint8_t base[RS][RS][4], const uint8_t *rain, uint8_t over[RS][RS][4], uint8_t out[RS][RS][4]);
