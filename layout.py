#!/usr/bin/env python3
"""FruitWeather: the forecast, rain radar and storm alerts on the phone, with a toast when a warning comes for your place.

Pages: 0 Now, 1 Forecast, 2 Radar, 3 Alerts (the tabs), 4 Places, 5 Settings (from Now), 6 Alert (from Alerts).
Pages 1, 3 and 4 show the same list (an app has one): app.c fills it for the page on screen. Text 3 is the home card's.
  Now       TEXT 0 place, 1 temperature, 2 sky, 4 details, 5 the top alert, 6 status line, 7 today
            INT 0 the weather icon (WI_*), INT 1 = 1 while there is an alert to show
  Forecast  TEXT 0 hourly or 7 days, 1 status line, 4 / 5 the chart's top and bottom temperature, 6 / 7 / 8 its hours
            INT 2 = 0 hourly (the chart shows), 1 days
  Radar     TEXT 0 the frame's time, 1 zoom, 2 play or pause, 4 a note; INT 2 = 1 while the radar shows
  Alerts    TEXT 0 status line
  Places    TEXT 0 note, 1 the first place's name; INT 2 = 1 while there is one to remove
  Settings  TEXT 0 toasts, 1 units, 2 clock
  Alert     TEXT 4 its name, 5 when and where, 6 and 7 what it says, 8 what to do, 9 who sent it"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get('FRUITBASKET') or os.path.join(HERE, '..', 'fruitbasket-v0.3.4-official'), 'sdk', 'layout'))
from phonekit import App, look
from phonekit import picture as P
from phonekit.look import pt
from phonekit.ui import *
from phonekit.game import drop, named, set_bool
from PIL import Image
import art

TABS = [('Now', 'now'), ('Forecast', 'forecast'), ('Radar', 'radar'), ('Alerts', 'alerts')]
_icon = look.icon
look.icon = lambda kind: art.tab(kind) if kind in ('now', 'forecast', 'radar', 'alerts') else _icon(kind)

app = App(name='FruitWeather', slug='fruitweather', glyph='APP_ICON_MAP_SMALL', icon=os.path.join(HERE, 'icon.png'), version='0.1.2', author='rigid94',
          description='Forecast, rain radar and storm alerts from the National Weather Service. Unofficial.',
          parents={4: 0, 5: 0, 6: 3}, **look.app_args(len(TABS)))

# The radar: the live page's picture (slot 0, registered first), the first free 256 texture
blank = Image.new('RGB', (256, 256), (22, 26, 34))
RADAR = app.picture(blank, 256, slot='radar')
# Small pictures from the far end of the pool: the other apps take theirs from the front, so they rarely want the same ones
_free = [t for t, v in P.POOL.items() if v[0] == 128 and t not in set(P.ICONS.values()) | set(P.SHARED.values()) | {x for ts in P.RESERVED.values() for x in ts}][::-1]
_pic = app.picture
def picture(src, size=128, corner=0.0, fit=False, tex=None, slot=None):
    if tex is None and size == 128 and not slot:
        mine = {p[0] for p in app.pictures}
        tex = next((t for t in _free if t not in mine), None)
    return _pic(src, size, corner=corner, fit=fit, tex=tex, slot=slot)
app.picture = picture
# The chart: a 256 texture of its own (the first free one is the radar's). ps5-mvfg's home icon also uses this one
CHART = _pic(Image.new('RGB', (256, 256), (0, 0, 0)), 256, tex='audio_mix_vyb_01', slot='chart')
ICONS = [app.picture(art.weather(k), 128, fit=True) for k in art.WEATHER]

look.use(app, {0: 'FruitWeather', 1: 'Forecast', 2: 'Radar', 3: 'Alerts', 4: 'Places', 5: 'Settings', 6: 'Alert'}, TABS)
X = pt(15)
def line(name, i, size=pt(15), m=None, color=look.GRAY, **k):
    return label(name, ' ', 'WIDGET_SUBHEADER_TEXT', LP(m=m or (X, pt(12), X, pt(8))), color=color, size=size, binding=bind_text(TEXT(i)), wrap=True, **k)
def note(name, text_, m=None):
    return label(name, text_, 'WIDGET_SUBHEADER_TEXT', LP(m=m or (X, pt(12), X, pt(4))), color=look.GRAY, size=pt(13), wrap=True)
def rows():
    r = list_view('LIST_Rows', rows=32, icons=ICONS, bg=look.CELL, focus_bg=look.HILITE, sub_color=look.GRAY, empty=' ')
    return r
def rest(name, item):
    """Something the selector can stop on (Cross does nothing): long text scrolls a step at a time. In a column of its own."""
    return stack('NAV_' + name, [panel('STOP_' + name, [rect('RECT_Hi', color=look.HILITE, radius=pt(12), lp=FILL(m=(pt(6), 0, pt(6), 0)), binding=focus_binding()), item],
                                       LP(), [focusable(), selectable(event('LOOK_NOP'))])], LP(), padding=0, behaviors=[nav(None)])

@app.screen
def now():
    big = image('IMG_Now', ICONS[0], LP(pt(84), pt(84), ha='HALIGN_LEFT', m=(X, pt(16), 0, 0)),
                binding=merge(S('BindingSet', S('LinkRequests', icon_map(INT(0), ICONS, first=1))), bind_if('Visible', INT(0), 1, op='GREATER_EQUAL')))
    temp = label('TXT_Temp', ' ', 'WIDGET_HEADER_TEXT', LP(ha='HALIGN_LEFT', m=(pt(112), pt(14), 0, 0)), color=look.INK, size=pt(48), binding=bind_text(TEXT(1)))
    sky = label('TXT_Sky', ' ', 'WIDGET_SUBHEADER_TEXT', LP(m=(pt(112), pt(72), X, 0)), color=look.INK, size=pt(17), binding=bind_text(TEXT(2)), ellipsis=True)
    head = rest('Head', panel('PAN_Head', [big, temp, sky], LP(h=pt(112))))
    details = line('TXT_Details', 4, size=pt(15), m=(X, pt(6), X, pt(4)), color=look.INK, rich=True)
    today = line('TXT_Today', 7, size=pt(15), m=(X, pt(2), X, pt(8)))
    alert_row = panel('ROW_Alert', [rect('RECT_Cell', color=look.CELL, lp=FILL()), rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=focus_binding()),
                                     label('TXT_Alert', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(X, 0, X, 0)), color=look.RED, size=pt(17),
                                           binding=bind_text(TEXT(5)), ellipsis=True)], LP(h=pt(44)), [focusable(), selectable(event('FW_OPEN_ALERTS'))])
    alert = look.group('Alert', [alert_row])
    alert_box = stack('BOX_Alert', [alert], LP(m=(0, pt(4), 0, pt(4))), padding=0, binding=bind_if('Visible', INT(1), 1))
    actions = look.group('NowActions', [
        look.cell('ROW_Places', 'Places', value_binding=bind_text(TEXT(0)), ev='FW_PLACES'),
        look.cell('ROW_Refresh', 'Refresh', text_color=look.LINK, ev='FW_REFRESH'),
        look.cell('ROW_Settings', 'Settings', ev='FW_SETTINGS', sep=False)])
    return stack('STACK_Now', [head, details, today, alert_box, actions, line('TXT_Status', 6, size=pt(13))], LP(), padding=0)

@app.page(1)
def forecast():
    show = look.group('Show', [look.cell('ROW_View', 'Show', value_binding=bind_text(TEXT(0)), ev='FW_VIEW', adjust=True, sep=False)])
    W, H = look.W - 2 * X, pt(150)
    tag = lambda nm, i, m, right=False: label(nm, ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT' if right else 'HALIGN_LEFT', m=m), color=look.GRAY, size=pt(11),
                                            halign='RIGHT' if right else None, binding=bind_text(TEXT(i)))
    chart = panel('PAN_Chart', [image('IMG_Chart', CHART, LP(W, H, ha='HALIGN_LEFT'), fill=True), tag('TXT_Hi', 4, (pt(4), pt(10), 0, 0)), tag('TXT_Lo', 5, (pt(4), H - pt(22), 0, 0))],
                  LP(W, H, ha='HALIGN_LEFT', m=(X, pt(10), 0, 0)))
    foot = panel('PAN_Hours', [tag('TXT_H0', 6, (X, 0, 0, 0)), label('TXT_H1', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_CENTER'), color=look.GRAY, size=pt(11), binding=bind_text(TEXT(7))),
                               tag('TXT_H2', 8, (0, 0, X, 0), right=True)], LP(h=pt(18), m=(0, pt(4), 0, 0)))
    legend = note('TXT_Legend', 'Orange: temperature. Blue bars: chance of rain.', m=(X, pt(2), X, 0))
    box = stack('BOX_Chart', [chart, foot, legend], LP(), padding=0, binding=bind_if('Visible', INT(2), 0))
    return stack('STACK_Forecast', [show, box, line('TXT_FStatus', 1, size=pt(13)), rows()], LP(), padding=0)

@app.page(2)
def radar():
    pic = image('IMG_Radar', RADAR, LP(look.W, look.W, ha='HALIGN_LEFT'), fill=True, binding=bind_if('Visible', INT(2), 1))
    when = line('TXT_When', 0, size=pt(15), m=(X, pt(8), X, pt(6)), color=look.INK)
    ctl = look.group('RadarCtl', [
        look.cell('ROW_Zoom', 'Zoom', value_binding=bind_text(TEXT(1)), ev='FW_ZOOM', adjust=True),
        look.cell('ROW_Play', 'Animation', value_binding=bind_text(TEXT(2)), ev='FW_PLAY', adjust=True, sep=False)])
    return stack('STACK_Radar', [pic, when, ctl, line('TXT_RNote', 4, size=pt(13))], LP(), padding=0)

@app.page(3)
def alerts():
    ref = look.group('AlertsRefresh', [look.cell('ROW_ARefresh', 'Check Now', text_color=look.LINK, ev='FW_CHECK', sep=False)])
    return stack('STACK_Alerts', [line('TXT_AStatus', 0, size=pt(14)), ref, panel('PAN_AGap', [], LP(h=pt(8))), rows()], LP(), padding=0)

@app.page(4)
def places():
    act = look.group('PlacesAct', [
        look.cell('ROW_Add', 'Add a Place', text_color=look.LINK, ev='FW_ADD'),
        look.cell('ROW_Remove', 'Remove', value_binding=bind_text(TEXT(1)), text_color=look.RED, ev='FW_REMOVE', enabled=(INT(2), 1), sep=False)])
    return stack('STACK_Places', [line('TXT_PNote', 0, size=pt(14)), act, panel('PAN_PGap', [], LP(h=pt(8))), rows()], LP(), padding=0)

@app.page(5)
def settings():
    alerts = look.group('SAlerts', [look.cell('ROW_Level', 'Toasts For', value_binding=bind_text(TEXT(0)), ev='FW_LEVEL', adjust=True, sep=False)])
    units = look.group('SUnits', [
        look.cell('ROW_Units', 'Units', value_binding=bind_text(TEXT(1)), ev='FW_UNITS', adjust=True),
        look.cell('ROW_Clock', 'Clock', value_binding=bind_text(TEXT(2)), ev='FW_CLOCK', adjust=True, sep=False)])
    links = look.group('SLinks', [
        look.cell('ROW_Nws', 'weather.gov (browser)', text_color=look.LINK, ev='FW_LINK_NWS'),
        look.cell('ROW_Om', 'Open-Meteo.com (browser)', text_color=look.LINK, ev='FW_LINK_OM', sep=False)])
    safety = note('TXT_Safety', "Don't rely on FruitWeather as your only warning. It works only while GTA VI and the app are running, and alerts can arrive late "
                  "or not at all. Keep phone emergency alerts or a NOAA Weather Radio on.", m=(X, pt(8), X, pt(4)))
    how = note('TXT_How', 'Alerts are checked every minute while the game runs, for your first place. A warning toasts when its area comes within '
               '5 miles of that place; watches and the rest are listed.')
    privacy = note('TXT_Privacy', "The weather servers get your places' coordinates to answer. Places are kept only on this console. "
                   "US places are found without asking anyone.")
    credit = note('TXT_Credit', 'Data from the National Weather Service. Not affiliated with or endorsed by it. Outside the US, weather data by '
                  'Open-Meteo.com (CC BY 4.0), place names from GeoNames. US places and map lines: US Census Bureau.', m=(X, pt(12), X, pt(16)))
    return stack('STACK_Settings', [look.section('SEC_Alerts', 'Alerts'), alerts, safety, how, look.section('SEC_Units', 'Display'), units,
                                    look.section('SEC_Sources', 'Sources'), links, privacy, credit], LP(), padding=0)

@app.page(6)
def alert():
    name = label('TXT_AName', ' ', 'WIDGET_HEADER_TEXT', LP(m=(X, pt(12), X, pt(2))), color=look.RED, size=pt(22), binding=bind_text(TEXT(4)), wrap=True)
    when = line('TXT_AWhen', 5, size=pt(14), m=(X, pt(4), X, pt(8)), color=look.LINK)
    body = lambda nm, i, color=look.INK: rest(nm, line('TXT_' + nm, i, size=pt(14), m=(X, pt(8), X, pt(8)), color=color))
    return stack('STACK_Alert', [rest('AHead', stack('STACK_AHead', [name, when], LP(), padding=0)), body('AText1', 6), body('AText2', 7), body('ADo', 8, look.INK),
                                 line('TXT_AFrom', 9, size=pt(12), m=(X, pt(8), X, pt(16)))], LP(), padding=0)

PREVIEW_STATES = {   # tools/preview.py: made-up values (a public place)
    'now': {'ints': {INT(0): 3, INT(1): 1}, 'texts': {TEXT(0): 'Topeka, KS', TEXT(1): '46\xb0', TEXT(2): 'Partly Cloudy',
            TEXT(4): 'Feels like 41\xb0~n~Wind NW 13 mph, gusts 25~n~Humidity 62%', TEXT(5): 'Winter Storm Watch until Sat 6:00 AM',
            TEXT(6): 'Observed at Topeka airport, 3:53 PM. Alerts checked 4:02 PM.', TEXT(7): 'Today 46\xb0 / 26\xb0, rain 10%'}},
    'forecast': {'rows': 6, 'ints': {INT(2): 0}, 'texts': {TEXT(0): 'Next 24 Hours', TEXT(1): 'Updated 3:26 PM.', TEXT(4): '46\xb0', TEXT(5): '26\xb0',
                 TEXT(6): '4 PM', TEXT(7): '4 AM', TEXT(8): '3 PM'}},
    'radar': {'ints': {INT(2): 1}, 'texts': {TEXT(0): '3:58 PM  (12 of 12)', TEXT(1): 'Region', TEXT(2): 'Playing', TEXT(4): 'The last hour. Left and Right change the zoom.'}},
    'alerts': {'rows': 2, 'texts': {TEXT(0): '2 alerts for Topeka, KS. Checked 4:02 PM.'}},
    'places': {'rows': 3, 'ints': {INT(2): 1}, 'texts': {TEXT(0): 'The first place is the one shown and watched for alerts.', TEXT(1): 'Topeka, KS'}},
    'settings': {'texts': {TEXT(0): 'Warnings and Watches', TEXT(1): '\xb0F, mph', TEXT(2): '12-hour'}},
    'alert': {'texts': {TEXT(4): 'Tornado Warning', TEXT(5): 'Until 3:15 PM. Brevard, Seminole and Volusia counties.', TEXT(6): 'At 240 PM EST, a severe thunderstorm capable of producing a tornado was located 6 miles south of Maytown...',
              TEXT(7): ' ', TEXT(8): 'Move to an interior room on the lowest floor of a well-built building away from windows.', TEXT(9): 'NWS Melbourne FL'}},
}

if __name__ == '__main__': app.main()
