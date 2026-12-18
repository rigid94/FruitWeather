#!/usr/bin/env python3
"""record_radar.py - saves radar test pictures in testdata/: where in the lower 48 it rains most right now (a public point,
nobody's home), and three past pictures of the 300 km square around it as the app asks for them (radar.c's view, zoom 1)."""
import io, json, math, os, re, time, urllib.request
from PIL import Image
import numpy as np
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'testdata'); UA = {'User-Agent': 'FruitWeather/0.1 (FruitBasket phone app)'}
W = 'https://opengeo.ncep.noaa.gov/geoserver/conus/conus_bref_qcd/ows?service=WMS&version=1.3.0&request='
def get(u): time.sleep(1); return urllib.request.urlopen(urllib.request.Request(u, headers=UA), timeout=40).read()
R = 6378137
mx = lambda lon: R * math.radians(lon); my = lambda lat: R * math.log(math.tan(math.pi / 4 + math.radians(lat) / 2))
ilat = lambda y: math.degrees(2 * math.atan(math.exp(y / R)) - math.pi / 2)
caps = get(W + 'GetCapabilities').decode()
times = re.search(r'<Dimension name="time"[^>]*>([^<]*)<', caps).group(1).split(',')
x0, x1, y0, y1 = mx(-125), mx(-67), my(25), my(49.5)
big = np.asarray(Image.open(io.BytesIO(get(W + 'GetMap&layers=conus_bref_qcd&styles=&crs=EPSG:3857&bbox=%.0f,%.0f,%.0f,%.0f&width=1024&height=512&format=image/png&transparent=true&time=%s' % (x0, y0, x1, y1, times[-1])))).convert('RGBA'))
a = (big[:, :, 3] > 0).astype(float); k = 24
s = np.array([[a[j:j + k, i:i + k].sum() for i in range(0, 1024 - k, 8)] for j in range(0, 512 - k, 8)]); j, i = np.unravel_index(s.argmax(), s.shape)
lon = math.degrees((x0 + (i * 8 + k / 2) / 1024 * (x1 - x0)) / R); lat = ilat(y1 - (j * 8 + k / 2) / 512 * (y1 - y0))
lat, lon = round(lat, 2), round(lon, 2); print('rain around', lat, lon, 'cover', s.max())
half = 150000 / math.cos(math.radians(lat)); cx, cy = mx(lon), my(lat)
for n, t in enumerate([times[-1], times[-12], times[-24]]):
    png = get(W + 'GetMap&layers=conus_bref_qcd&styles=&crs=EPSG:3857&bbox=%.0f,%.0f,%.0f,%.0f&width=256&height=256&format=image/png8&transparent=true&time=%s' % (cx - half, cy - half, cx + half, cy + half, t))
    open(os.path.join(OUT, 'radar%d.png' % n), 'wb').write(png); print('radar%d.png' % n, len(png), t)
json.dump({'lat': lat, 'lon': lon, 'zoom': 1, 'times': [times[-1], times[-12], times[-24]]}, open(os.path.join(OUT, 'radar.json'), 'w'))
open(os.path.join(OUT, 'radar_caps.xml'), 'w').write(caps)
