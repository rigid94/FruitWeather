"""art.py - FruitWeather's drawings (our own, no source images): the eight weather icons (the order of weather.h's WI_*),
the four tab icons, and the home icon (tools/make_icon.py)."""
import math
from PIL import Image, ImageDraw, ImageFilter

SUN, MOON, CLOUD, DARK, RAIN, BOLT, SNOW, FOG = (255, 196, 40), (236, 230, 205), (232, 236, 244), (150, 158, 174), (64, 156, 255), (255, 214, 10), (225, 240, 255), (190, 196, 208)
S = 512
def _sun(d, cx, cy, r, rays=True):
    if rays:
        for i in range(8):
            a = math.pi * i / 4; d.line([(cx + math.cos(a) * r * 1.35, cy + math.sin(a) * r * 1.35), (cx + math.cos(a) * r * 1.75, cy + math.sin(a) * r * 1.75)], fill=SUN, width=int(r * .22))
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=SUN)
def _moon(im, cx, cy, r):
    m = Image.new('L', im.size, 0); md = ImageDraw.Draw(m); md.ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
    md.ellipse((cx - r * .35, cy - r * 1.05, cx + r * 1.45, cy + r * .75), fill=0); im.paste(MOON + (255,), (0, 0), m)
def _cloud(d, x, y, s, c=CLOUD):   # a cloud whose base runs from x to x + s at y
    r = s * .2
    d.rounded_rectangle((int(x), int(y - r * 1.6), int(x + s), int(y)), radius=int(r * .7), fill=c)
    d.ellipse((x + s * .12, y - s * .5, x + s * .52, y - s * .1), fill=c); d.ellipse((x + s * .38, y - s * .66, x + s * .86, y - s * .18), fill=c)
def weather(kind):
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    if kind == 'sun': _sun(d, 256, 256, 120)
    elif kind == 'moon': _moon(im, 256, 256, 170)
    elif kind == 'partly': _sun(d, 190, 190, 92); _cloud(d, 96, 420, 360)
    elif kind == 'cloud': _cloud(d, 60, 380, 400)
    elif kind == 'rain':
        _cloud(d, 60, 300, 400, DARK)
        for x in (150, 250, 350): d.line([(x + 20, 340), (x - 14, 440)], fill=RAIN, width=34)
    elif kind == 'storm':
        _cloud(d, 60, 290, 400, DARK)
        d.polygon([(280, 290), (190, 400), (250, 400), (210, 500), (330, 360), (265, 360), (310, 290)], fill=BOLT)
    elif kind == 'snow':
        _cloud(d, 60, 290, 400, DARK)
        for x, y in ((150, 380), (256, 440), (362, 380)):
            for i in range(3):
                a = math.pi * i / 3; d.line([(x - math.cos(a) * 38, y - math.sin(a) * 38), (x + math.cos(a) * 38, y + math.sin(a) * 38)], fill=SNOW, width=16)
    elif kind == 'fog':
        _cloud(d, 60, 250, 400, DARK)
        for y, a, b in ((320, 70, 442), (390, 110, 402), (460, 70, 442)): d.rounded_rectangle((a, y - 18, b, y + 18), radius=18, fill=FOG)
    return im
WEATHER = ['sun', 'moon', 'partly', 'cloud', 'rain', 'storm', 'snow', 'fog']

def tab(kind):
    """White masks for the tab bar (look tints them)."""
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); w = (255, 255, 255, 255); L = 34
    if kind == 'now':        # a sun with a cloud's edge
        d.ellipse((150, 150, 362, 362), outline=w, width=L)
        for i in range(8):
            a = math.pi * i / 4; d.line([(256 + math.cos(a) * 160, 256 + math.sin(a) * 160), (256 + math.cos(a) * 222, 256 + math.sin(a) * 222)], fill=w, width=L)
    elif kind == 'forecast': # a calendar
        d.rounded_rectangle((70, 100, 442, 440), 40, outline=w, width=L); d.rectangle((70, 100, 442, 190), fill=w)
        for x in (160, 352): d.rectangle((x - 17, 60, x + 17, 130), fill=w)
        for x in (160, 256, 352):
            for y in (270, 360): d.rectangle((x - 26, y - 22, x + 26, y + 22), fill=w)
    elif kind == 'radar':    # rings and a sweep
        for r in (200, 120): d.ellipse((256 - r, 256 - r, 256 + r, 256 + r), outline=w, width=28)
        d.pieslice((56, 56, 456, 456), 270, 330, fill=w); d.ellipse((232, 232, 280, 280), fill=w)
    else:                    # alerts: a triangle with "!"
        d.polygon([(256, 56), (470, 440), (42, 440)], fill=w)
        d.rounded_rectangle((236, 170, 276, 330), 18, fill=(0, 0, 0, 0)); d.ellipse((234, 360, 278, 404), fill=(0, 0, 0, 0))
    return im

def home(size=1024):
    """The home icon: a sky-blue tile, an orange with a cloud passing in front and three rain drops."""
    k = size / 1024; im = Image.new('RGBA', (size, size), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for y in range(size):   # sky: light at the top
        t = y / size; d.line([(0, y), (size, y)], fill=(int(70 + 30 * (1 - t)), int(150 + 50 * (1 - t)), int(230 + 20 * (1 - t)), 255))
    o = (512 * k, 430 * k, 250 * k)
    d.ellipse((o[0] - o[2], o[1] - o[2], o[0] + o[2], o[1] + o[2]), fill=(255, 140, 20, 255))
    for i in range(14):
        a = math.pi * 2 * i / 14; x, y = o[0] + math.cos(a) * 160 * k, o[1] + math.sin(a) * 160 * k; d.ellipse((x - 9 * k, y - 9 * k, x + 9 * k, y + 9 * k), fill=(255, 168, 60, 255))
    d.ellipse((o[0] - 22 * k, o[1] - 22 * k, o[0] + 22 * k, o[1] + 22 * k), fill=(255, 190, 90, 255))
    d.ellipse((520 * k, 140 * k, 680 * k, 230 * k), fill=(60, 170, 70, 255))           # leaf
    d.line([(512 * k, 190 * k), (500 * k, 120 * k)], fill=(100, 60, 30, 255), width=int(22 * k))
    _cloud(d, 140 * k, 760 * k, 640 * k, (250, 252, 255, 255))
    for x in (330, 512, 694): d.line([((x + 25) * k, 810 * k), ((x - 15) * k, 930 * k)], fill=(255, 255, 255, 255), width=int(40 * k))
    m = Image.new('L', (size, size), 0); ImageDraw.Draw(m).rounded_rectangle((0, 0, size - 1, size - 1), int(220 * k), fill=255)
    im.putalpha(Image.composite(im.getchannel('A'), m, m).point(lambda v: v)); return im
