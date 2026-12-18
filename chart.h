// chart.h - the Forecast page's 24 hours: rain chance as bars, temperature as a line, drawn into one 256 x 256 picture
// that the page stretches to its width. No phone: tests/test_radar.c draws it to a file.
#pragma once
#include <stdint.h>
#include "weather.h"
#define CS 256
// h: the hours (up to 24 drawn); *lo, *hi: the temperature scale it used (°C)
void chart_draw(const struct hour *h, int n, uint8_t out[CS][CS][4], float *lo, float *hi);
