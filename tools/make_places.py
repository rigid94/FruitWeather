#!/usr/bin/env python3
"""make_places.py GAZETTEER.zip SUB_EST.csv - writes places_gen.h: every US city, town and census place with its centre
and how many people live there, so the app can find a city by name without asking anyone.

Sources, both public domain, from the US Census Bureau:
  www2.census.gov/geo/docs/maps-data/data/gazetteer/2024_Gazetteer/2024_Gaz_place_national.zip
  www2.census.gov/programs-surveys/popest/datasets/2020-2024/cities/totals/sub-est2024.csv
Sorted by population, so the first match is the likely one. Places the estimates leave out have 0."""
import csv, io, os, re, sys, zipfile

KIND = re.compile(r"\s+(city and borough|consolidated government \(balance\)|metropolitan government \(balance\)|metro government \(balance\)|unified government \(balance\)|metro township|metropolitan government|consolidated government|unified government|urban county|municipality|corporation|city \(balance\)|\(balance\)|zona urbana|comunidad|borough|village|town|city|CDP|urbana)$")
FIPS = {}

def main(gaz, est):
    pop = {}
    for r in csv.DictReader(open(est, encoding='latin-1')):
        if r['SUMLEV'] in ('162', '170', '172'): pop[r['STATE'] + r['PLACE']] = int(r['POPESTIMATE2024'])
    with zipfile.ZipFile(gaz) as z: text = z.read(z.namelist()[0]).decode('utf-8', 'replace')
    lines = text.splitlines(); head = [h.strip() for h in lines[0].split('\t')]; ix = {h: i for i, h in enumerate(head)}; out = []
    for l in lines[1:]:
        f = [x.strip() for x in l.split('\t')]; name = f[ix['NAME']]
        while KIND.search(name) and KIND.sub('', name): name = KIND.sub('', name)
        out.append((pop.get(f[ix['GEOID']], 0), f[ix['USPS']], name, float(f[ix['INTPTLAT']]), float(f[ix['INTPTLONG']])))
    out.sort(key=lambda p: (-p[0], p[2], p[1]))
    blob, at = bytearray(), []
    for p in out: at.append(len(blob)); blob += p[2].encode() + b'\0'
    with io.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'places_gen.h'), 'w', newline='\n', encoding='utf-8') as f:
        f.write("// places_gen.h - US cities, towns and census places, the largest first (made by tools/make_places.py: don't edit).\n")
        f.write('// From the US Census Bureau: 2024 place Gazetteer and 2024 population estimates (public domain).\n')
        f.write('// name: where it starts in PLACE_NAMES; latitude and longitude x 10000; people; state\n')
        f.write('static const struct place_row { uint32_t name; int32_t lat, lon, pop; char st[3]; } PLACES[] = {\n')
        for i in range(0, len(out), 5):
            f.write(''.join('{%d,%d,%d,%d,"%s"},' % (at[k], round(out[k][3] * 10000), round(out[k][4] * 10000), out[k][0], out[k][1]) for k in range(i, min(i + 5, len(out)))) + '\n')
        f.write('};\n#define PLACES_N %d\nstatic const char PLACE_NAMES[] =\n' % len(out))
        for i in range(0, len(out), 8):
            f.write('"' + ''.join(p[2].replace('\\', '\\\\').replace('"', '\\"') + '\\0" "' for p in out[i:i + 8])[:-2] + '\n')
        f.write(';\n')
    print(len(out), 'places,', len(blob), 'bytes of names,', sum(p[0] > 0 for p in out), 'with people;', [(p[2], p[1], p[0]) for p in out[:12]])

if __name__ == '__main__': main(*sys.argv[1:3])
