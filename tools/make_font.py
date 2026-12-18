#!/usr/bin/env python3
"""make_font.py FONT.ttf - writes font_gen.h: a small bold font for the radar map's town names (ASCII 32..126), drawn
from FONT (DejaVu Sans Bold, its licence lets it be embedded: https://dejavu-fonts.github.io/License.html)."""
import sys
from PIL import Image, ImageDraw, ImageFont
H = 11
def main(font, out='font_gen.h'):
    f = ImageFont.truetype(font, 10); rows, glyphs, data = [], [], []
    for c in range(32, 127):
        w = max(1, int(round(f.getlength(chr(c)))))
        im = Image.new('L', (w + 2, H), 0); ImageDraw.Draw(im).text((1, 0), chr(c), font=f, fill=255)
        px = list(im.getdata()); glyphs.append((len(data), w + 2)); data += px
    with open(out, 'w', newline='\n') as o:
        o.write('// font_gen.h - the radar map\'s letters, ASCII 32..126 (made by tools/make_font.py from DejaVu Sans Bold: don\'t edit).\n')
        o.write('// Bitstream Vera / DejaVu fonts licence: https://dejavu-fonts.github.io/License.html\n')
        o.write('#define FONT_H %d\nstatic const struct { uint16_t at; uint8_t w; } FONT_G[95] = {%s};\n' % (H, ','.join('{%d,%d}' % g for g in glyphs)))
        o.write('static const uint8_t FONT_PX[] = {\n')
        for i in range(0, len(data), 40): o.write(','.join(str(v) for v in data[i:i + 40]) + ',\n')
        o.write('};\n')
if __name__ == '__main__': main(*sys.argv[1:])
