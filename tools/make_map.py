#!/usr/bin/env python3
"""make_map.py STATES.zip COUNTIES.zip - writes map_gen.h: state and county lines for the radar's map.

Sources, public domain, from the US Census Bureau: cb_2024_us_state_5m.zip and cb_2024_us_county_5m.zip in
www2.census.gov/geo/tiger/GENZ2024/shp. Lines shared by two counties are kept once. Points are longitude and latitude x 1000
(about 100 m), thinned to what the closest zoom can show."""
import io, os, struct, sys, zipfile
STEP = {'state': .004, 'county': .006}     # degrees a left-out point may lie off its line

def rings(path):
    with zipfile.ZipFile(path) as z: b = z.read([n for n in z.namelist() if n.endswith('.shp')][0])
    at = 100
    while at < len(b):
        n = struct.unpack('>i', b[at + 4:at + 8])[0] * 2; r = b[at + 8:at + 8 + n]; at += 8 + n
        if struct.unpack('<i', r[:4])[0] != 5: continue
        parts, pts = struct.unpack('<ii', r[36:44]); s = list(struct.unpack('<%di' % parts, r[44:44 + 4 * parts])) + [pts]; o = 44 + 4 * parts
        p = struct.unpack('<%dd' % (2 * pts), r[o:o + 16 * pts])
        for i in range(parts): yield [(round(p[2 * k] * 1e4), round(p[2 * k + 1] * 1e4)) for k in range(s[i], s[i + 1])]

def thin(line, eps):
    keep = [False] * len(line); keep[0] = keep[-1] = True; todo = [(0, len(line) - 1)]
    while todo:
        a, b = todo.pop(); (x0, y0), (x1, y1) = line[a], line[b]; dx, dy = x1 - x0, y1 - y0; l = dx * dx + dy * dy; worst, at = -1, 0
        for i in range(a + 1, b):
            px, py = line[i][0] - x0, line[i][1] - y0; t = max(0, min(1, (px * dx + py * dy) / l)) if l else 0
            d = (px - t * dx) ** 2 + (py - t * dy) ** 2
            if d > worst: worst, at = d, i
        if worst > (eps * 1e4) ** 2: keep[at] = True; todo += [(a, at), (at, b)]
    return [p for p, k in zip(line, keep) if k]

def lines(path, drop):
    """The rings' edges, each once and not those in `drop`, joined to lines; cut where three or more lines meet, so both sides thin alike."""
    ed = set(); rs = list(rings(path))
    for r in rs:
        for a, b in zip(r, r[1:]):
            if a != b: ed.add((a, b) if a < b else (b, a))
    every = set(ed); ed -= drop; nb = {}
    for a, b in ed: nb.setdefault(a, []).append(b); nb.setdefault(b, []).append(a)
    left = set(ed); out = []
    def walk(a, b):
        l = [a]
        while True:
            e = (a, b) if a < b else (b, a)
            if e not in left: break
            left.discard(e); l.append(b)
            if len(nb[b]) != 2: break
            n = nb[b][0] if nb[b][0] != a else nb[b][1]; a, b = b, n
        return l
    for p in sorted(nb):
        if len(nb[p]) != 2:
            for q in nb[p]:
                if ((p, q) if p < q else (q, p)) in left: out.append(walk(p, q))
    for a, b in sorted(ed):
        if (a, b) in left: out.append(walk(a, b))
    return out, every

def main(st, co):
    s, e = lines(st, set()); c, _ = lines(co, e); pts, rows = [], []
    for kind, ls in ((1, s), (0, c)):
        for l in ls:
            l = thin(l, STEP['state' if kind else 'county']); l = [(round(x / 10), round(y / 10)) for x, y in l]
            if len(l) == 2 and l[0] == l[1]: continue
            xs, ys = [p[0] for p in l], [p[1] for p in l]
            if max(xs) - min(xs) > 300000: continue
            rows.append((len(pts), len(l), kind, min(xs), min(ys), max(xs), max(ys))); pts += l
    with io.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'map_gen.h'), 'w', newline='\n') as f:
        f.write("// map_gen.h - state and county lines of the United States (made by tools/make_map.py: don't edit).\n")
        f.write("// From the US Census Bureau's 2024 cartographic boundary files, 1:5,000,000 (public domain). Degrees x 1000.\n")
        f.write('// from, n: its points in MAP_XY (longitude, latitude); state: 1 a state line or coast, 0 a county line; then its box\n')
        f.write('static const struct map_line { uint32_t from; uint16_t n; uint8_t state; int32_t x0, y0, x1, y1; } MAP_LINES[] = {\n')
        for i in range(0, len(rows), 5): f.write(''.join('{%d,%d,%d,%d,%d,%d,%d},' % r for r in rows[i:i + 5]) + '\n')
        f.write('};\n#define MAP_LINES_N %d\nstatic const int32_t MAP_XY[][2] = {\n' % len(rows))
        for i in range(0, len(pts), 12): f.write(''.join('{%d,%d},' % p for p in pts[i:i + 12]) + '\n')
        f.write('};\n')
    print(len(rows), 'lines,', len(pts), 'points; longest', max(r[1] for r in rows))

if __name__ == '__main__': main(*sys.argv[1:3])
