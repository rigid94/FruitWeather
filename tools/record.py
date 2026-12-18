#!/usr/bin/env python3
"""record.py - saves real answers for the tests in testdata/: forecasts for Topeka, KS and London (public places, nobody's
home), a few radar pictures, and one whole tornado warning of the past week as it was sent: first alert, updates, cancel."""
import gzip, io, json, os, re, time, urllib.parse, urllib.request
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'testdata'); UA = {'User-Agent': 'FruitWeather/0.1 (FruitBasket phone app)', 'Accept-Encoding': 'gzip'}
API, MAP = 'https://api.weather.gov', 'https://opengeo.ncep.noaa.gov/geoserver/conus/conus_bref_qcd/ows?service=WMS&version=1.3.0&request='
def get(u):
    time.sleep(1); r = urllib.request.urlopen(urllib.request.Request(u, headers=UA), timeout=40); b = r.read()
    return gzip.decompress(b) if r.headers.get('Content-Encoding') == 'gzip' else b
def save(n, b):
    open(os.path.join(OUT, n), 'wb').write(b); print(n, len(b)); return b

pt = json.loads(save('points.json', get(API + '/points/39.0489,-95.678')))['properties']
save('forecast.json', get(pt['forecast'])); save('hourly.json', get(pt['forecastHourly']))
st = json.loads(save('stations.json', get(pt['observationStations'] + '?limit=3')))
save('observation.json', get(API + '/stations/%s/observations/latest' % st['features'][0]['properties']['stationIdentifier']))
save('openmeteo.json', get('https://api.open-meteo.com/v1/forecast?latitude=51.51&longitude=-0.13&timezone=auto&timeformat=unixtime&forecast_days=7&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m,wind_direction_10m,wind_gusts_10m&hourly=temperature_2m,precipitation_probability,weather_code,is_day,wind_speed_10m,wind_direction_10m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max'))
save('geocoding.json', get('https://geocoding-api.open-meteo.com/v1/search?name=London&count=10&language=en&format=json'))

# ---- the tornado warning with the most messages among the latest, and a watch
d = json.loads(get(API + '/alerts?event=' + urllib.parse.quote('Tornado Warning') + '&limit=200')); by = {}
for f in d['features']:
    for v in f['properties']['parameters'].get('VTEC', []):
        m = re.match(r'/O\.(\w+)\.(\w+)\.(\w+)\.(\w)\.(\d+)', v)
        if m: by.setdefault(m.groups()[1:], []).append((f['properties']['sent'], m.group(1), f))
key = max((k for k, l in by.items() if any(a == 'NEW' for _, a, _ in l) and any(a in ('CAN', 'EXP') for _, a, _ in l)), key=lambda k: len(by[k]))
msgs = sorted(by[key], key=lambda x: x[0]); print('tornado warning', key, [(s, a) for s, a, _ in msgs])
for i, (_, a, f) in enumerate(msgs): print(a, {k: v for k, v in f['properties']['parameters'].items() if 'hreat' in k or 'etection' in k or 'Gust' in k or 'Hail' in k})
save('tornado.json', json.dumps([f for _, _, f in msgs], indent=0).encode())
import collections
print(collections.Counter((k, tuple(v)) for f in d['features'] for k, v in f['properties']['parameters'].items() if 'hreat' in k or 'etection' in k))
w = json.loads(get(API + '/alerts?event=' + urllib.parse.quote('Tornado Watch') + '&limit=60'))['features']
save('watch.json', json.dumps([f for f in w if f['properties']['messageType'] == 'Alert'][:1], indent=0).encode())
s = json.loads(get(API + '/alerts?event=' + urllib.parse.quote('Special Weather Statement') + '&limit=60'))['features']
save('statement.json', json.dumps([f for f in s if f['properties']['references']][:1] or s[:1], indent=0).encode())

save('radar_caps.xml', get(MAP + 'GetCapabilities'))
