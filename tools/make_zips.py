#!/usr/bin/env python3
"""make_zips.py - write zips_gen.h: every US ZIP code area's centre point, so the app can turn a ZIP code into a
place without asking anyone.

Source: the US Census Bureau's ZCTA Gazetteer file (public domain), e.g.
https://www2.census.gov/geo/docs/maps-data/data/gazetteer/2024_Gazetteer/2024_Gaz_zcta_national.zip
Usage: python3 tools/make_zips.py 2024_Gaz_zcta_national.zip   (or the .txt inside it)"""
import io, os, sys, zipfile

def rows(path):
    if path.endswith('.zip'):
        with zipfile.ZipFile(path) as z:
            text = z.read([n for n in z.namelist() if n.endswith('.txt')][0]).decode('latin-1')
    else:
        text = open(path, encoding='latin-1').read()
    lines = text.splitlines(); head = [h.strip() for h in lines[0].split('\t')]
    zi, la, lo = head.index('GEOID'), head.index('INTPTLAT'), head.index('INTPTLONG')
    for line in lines[1:]:
        f = [x.strip() for x in line.split('\t')]
        if len(f) > lo and f[zi].isdigit() and len(f[zi]) == 5:
            yield int(f[zi]), float(f[la]), float(f[lo])

def main():
    src = sys.argv[1]; out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'zips_gen.h')
    data = sorted(rows(src))
    with io.open(out, 'w', newline='\n') as f:
        f.write('// zips_gen.h - US ZIP code areas and their centre points (made by tools/make_zips.py: don\'t edit).\n')
        f.write('// From the US Census Bureau\'s %s (public domain). %d areas, sorted by ZIP code.\n' % (os.path.basename(src), len(data)))
        f.write('// zip, latitude x 10000, longitude x 10000\n')
        f.write('static const struct zip_row { int32_t zip, lat, lon; } ZIPS[] = {\n')
        for i in range(0, len(data), 6):
            f.write(''.join('{%d,%d,%d},' % (z, round(a * 10000), round(o * 10000)) for z, a, o in data[i:i + 6]) + '\n')
        f.write('};\n#define ZIPS_N %d\n' % len(data))
    print('%s: %d ZIP code areas' % (os.path.normpath(out), len(data)))

if __name__ == '__main__': main()
