#!/usr/bin/env python3
"""preview.py shot BROWSER_EXE PROFILE_DIR: pictures of build/preview/*.html side by side in build/preview/all.png.
preview.py html: the five pages with sample texts (layout.py's PREVIEW_STATES); needs FRUITBASKET."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); P = os.path.join(HERE, 'build', 'preview')
PAGES = ['now', 'forecast', 'radar', 'alerts', 'places', 'settings', 'alert']
if sys.argv[1] == 'html':
    for i, s in enumerate(PAGES): subprocess.run([sys.executable, os.path.join(os.environ['FRUITBASKET'], 'sdk', 'tools', 'render.py'), HERE, '--state', s, '--int', 'PhoneNav._widgetHeaderText=%d' % i, '--no-png', '--out', os.path.join(P, s + '.html')], check=True)
else:
    from PIL import Image
    ims = []
    for s in PAGES:
        png = os.path.join(P, s + '.png')
        subprocess.run([sys.argv[2], '--headless=new', '--disable-gpu', '--user-data-dir=' + sys.argv[3], '--window-size=480,860', '--screenshot=' + png, 'file:///' + os.path.join(P, s + '.html').replace('\\', '/')], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        ims.append(Image.open(png).convert('RGB'))
    o = Image.new('RGB', (sum(i.width for i in ims), ims[0].height)); x = 0
    for i in ims: o.paste(i, (x, 0)); x += i.width
    o.save(os.path.join(P, 'all.png')); print(o.size)
