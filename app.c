// FruitWeather: the forecast, rain radar and storm alerts on the phone. In the US the data is the National Weather
// Service's (nws.h); elsewhere the forecast is Open-Meteo's (openmeteo.h) and there is no radar or alerts. While the game
// runs, the first saved place's alerts are checked every minute, and a warning for it is a toast (alerts.h decides).
// Texts, ints and pages: layout.py. Requests run on the SDK's two workers: lane 0 the weather, alerts and place search,
// lane 1 the radar's pictures, one request per lane at a time.
// Test triggers (empty files in the app's folder): "probe" checks everything now and logs how it went, "sample" shows a
// made-up alert marked TEST (and its toast), "probetoast" shows a toast.
// The log never holds a place's name or coordinates.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "phone.h"
#include "proto.h"
#include "app_gen.h"
#include "nws.h"
#include "openmeteo.h"
#include "alerts.h"
#include "places.h"
#include "radar.h"
#include "chart.h"
#include "bc7.h"
#include "fetch.h"

enum { PAGE_NOW, PAGE_FORECAST, PAGE_RADAR, PAGE_ALERTS, PAGE_PLACES, PAGE_SETTINGS, PAGE_ALERT };
enum { R_POINT, R_STATIONS, R_OBS, R_FORECAST, R_HOURLY, R_OM, R_ALERTS, R_GEO, R_CAPS, R_FRAME };
static const char *const KIND[] = {"point", "stations", "observation", "forecast", "hourly", "forecast (Open-Meteo)", "alerts", "place search", "radar times", "radar picture"};
#define ROWS PHONE_ROWS_MAX
#define OBS_S 600                // how old each part may get while the phone shows the app
#define FORECAST_S 1800
#define OM_S 900
#define ALERTS_S 60              // the NWS asks for no more than about once a minute, also when it fails
#define CAPS_S 120
#define STALE_S 300              // alerts not checked for this long: the pages say so
#define MAX_TOASTS 6
#define MAX_FOUND 20

struct req {
    int kind, lane, gen, frame; char host[48], path[720]; double lat, lon; char zones[64]; long long now;
    int net, status, ok; char why[200];
    // what was read
    struct point pt; char station_name[64]; struct wx *wx; struct alert *al; int nal; struct found *found; int nfound;
    char (*times)[TIME_LEN]; int ntimes; unsigned char *rgba;
};
struct toast { char title[96], body[200]; int popup; long long until; double next; };

// ---- everything here belongs to the main loop (app_init, app_tick, app_event and the jobs' done callbacks)
static struct places places; static int gen;                 // gen: the place's generation (answers for an older one are dropped)
static struct point pt; static int pt_state;                   // 0 not asked, 1 known, -1 none (outside the NWS's area)
static struct wx wx; static long long t_obs, t_fc, t_hr, t_om, t_st;   // when each part arrived (0: not yet)
static char weather_err[160];
static struct alert *al; static int nal; static long long al_ok, al_due_wall, al_since; static int al_fails; static char al_err[160];
static struct told_list told; static int sample_alert;
static int level = LV_WATCHES, fahrenheit = 1, h24, view_days, zoom = 1, playing = 1;
static int page, dirty = 1, busy[2]; static double hold[2], tick_now, paint_t;
static long long wall_start;
static struct toast toasts[MAX_TOASTS]; static int ntoasts;
// the place search
static int asking, searching; static char typed[64]; static struct found found[MAX_FOUND]; static int nfound, found_mode, found_outside;   // found_mode: the Places page shows results
static int geo_wanted; static char geo_query[64];
static int shown_alert = -1;
// the radar
static struct radar_view view; static int view_ok;
static uint8_t (*rbase)[RS][4], (*rover)[RS][4], (*rout)[RS][4];
static struct frame { char time[TIME_LEN]; uint8_t *bc; int want; } frames[FRAMES]; static int nframes, frame_at = -1, frame_sent = -1, rgen;
static double caps_due, frame_t;
static uint8_t chart_bc[CS * CS]; static int chart_dirty = 1;

#ifdef FB_TEST   // the PC test sets the clock and reads what the app did
long long test_wall; const char *test_places; int test_toasts, test_popups, test_toast_rc, test_popup_rc; char test_title[96], test_body[200], test_popup[300], test_opened[200];
unsigned long long test_feed;
static long long wall(void) { return test_wall; }
static int TOAST(const char *t, const char *b) { if (!test_toast_rc) { test_toasts++; snprintf(test_title, sizeof test_title, "%s", t); snprintf(test_body, sizeof test_body, "%s", b); } return test_toast_rc; }
static int NOTIFY(const char *m) { if (!test_popup_rc) { test_popups++; snprintf(test_popup, sizeof test_popup, "%s", m); } return test_popup_rc; }
static uint64_t SYM(const char *n) { return !strcmp(n, "FEED_MGR") ? test_feed : 0; }
static int SYMS_READY(void) { return 1; }
#else
static long long wall(void) { return (long long)time(NULL); }
#define TOAST phone_toast
#define NOTIFY phone_notify
#define SYM phone_sym
#define SYMS_READY phone_syms_ready
#endif

static const struct place *cur(void) { return places.n ? &places.p[0] : NULL; }
static int us_place(void) { return cur() && cur()->us && pt_state >= 0; }
static int pref_in(const char *key, int fallback, int max) { int v = phone_pref_int(key, fallback); return v < 0 || v > max ? fallback : v; }
static void save_places(void) { char t[600]; places_text(&places, t, sizeof t); phone_pref_set_text("places", t); phone_pref_save(); }
static void save_told(void) { char t[1500]; told_text(&told, t, sizeof t); phone_pref_set_text("told", t); phone_pref_save(); }
static void zones_of(char *out, size_t cap) { snprintf(out, cap, "%s%s%s%s%s", pt.county, pt.zone[0] ? "," : "", pt.zone, strcmp(pt.fire, pt.zone) && pt.fire[0] ? "," : "", strcmp(pt.fire, pt.zone) ? pt.fire : ""); }

// ---- toasts (FruitScores' rule: the game's toast, or the PS5's popup when the game holds toasts back; never both)
static void tell(const char *title, const char *body, long long until) {
    if (ntoasts == MAX_TOASTS) { memmove(toasts, toasts + 1, sizeof toasts[0] * (MAX_TOASTS - 1)); ntoasts--; }
    struct toast *t = &toasts[ntoasts++]; snprintf(t->title, sizeof t->title, "%s", title); snprintf(t->body, sizeof t->body, "%s", body);
    t->popup = 0; t->next = 0; t->until = until;
}
#define TOAST_KIND 12
static uint64_t feed_addr;
static int toasts_held(void) {   // FruitDabs' find: the game's toast queue says it shows no toasts now (read only)
    uint64_t q = 0; uint32_t kinds = 0; uint8_t shown_now = 1;
    if (!feed_addr && SYMS_READY()) feed_addr = SYM("FEED_MGR");
    if (!feed_addr || phone_game_read(feed_addr, &q, sizeof q) || !q) return 0;
    if (phone_game_read(q + 0x14c4, &kinds, sizeof kinds) || phone_game_read(q + 0x1464 + TOAST_KIND, &shown_now, 1)) return 0;
    return !(kinds >> TOAST_KIND & 1) && !shown_now;
}
static int toast_send(struct toast *t) {   // 1: said; 0: ask again shortly
    if (!t->popup && toasts_held()) { t->popup = 1; phone_log("alert: %s (no toast: the game holds them back now)", t->title); }
    if (!t->popup) {
        int r = phone_toasts_supported() ? TOAST(t->title, t->body) : PHONE_TOAST_OFF;
        if (r == PHONE_TOAST_LIMITED || r == PHONE_TOAST_BUSY) return 0;
        if (r == PHONE_TOAST_NOGAME && phone_game_pid()) return 0;   // (the game is loading: try again)
        if (!r) { phone_log("alert: %s (toast)", t->title); return 1; }
        t->popup = 1;
    }
    char m[300]; snprintf(m, sizeof m, "%s: %s", t->title, t->body);
    int r = NOTIFY(m); if (r == -2) return 0;
    if (r) { phone_log("alert: %s (PS5 popup failed: %d)", t->title, r); return 0; }   // (kept until it expires)
    phone_log("alert: %s (PS5 popup)", t->title); return 1;
}
static void toast_tick(void) {
    if (!ntoasts || tick_now < toasts[0].next) return;
    struct toast *t = &toasts[0];
    if (wall() > t->until) phone_log("alert: %s (dropped: it ended before it could be shown)", t->title);
    else if (!toast_send(t)) { t->next = tick_now + (t->popup ? 5 : .5); return; }
    ntoasts--; memmove(toasts, toasts + 1, sizeof toasts[0] * (size_t)ntoasts);
}
static void alert_toast(const struct alert *a) {
    char until[40], body[200]; clock_text(until, sizeof until, a->expires, a->off, h24, 1, wall());
    snprintf(body, sizeof body, "%s%s until %s.%s%s", cur() ? "For " : "", cur() ? cur()->name : "", until, a->threat ? " " : "", threat_text(a->threat));
    if (!cur()) snprintf(body, sizeof body, "Until %s.", until);
    char title[96]; snprintf(title, sizeof title, "%s", a->event);
    tell(title, body, a->expires > wall() ? a->expires : wall() + 600);
}

// ---- requests
static void *work(void *arg) {
    struct req *q = arg; char *body = NULL; size_t n = 0;
    q->net = fetch(q->host, q->path, &body, &n, &q->status, q->why, sizeof q->why);
    if (q->net || q->status != 200 || !body) {
        if (!q->net && q->status == 404 && q->kind == R_POINT && body && strstr(body, "Data Unavailable")) q->ok = -2;   // (outside the NWS's area)
        free(body); return q;
    }
    switch (q->kind) {
    case R_POINT: q->ok = !parse_point(body, &q->pt); break;
    case R_STATIONS: q->pt = pt; q->ok = !parse_stations(body, &q->pt, q->station_name, sizeof q->station_name); break;
    case R_OBS: case R_FORECAST: case R_HOURLY: case R_OM:
        if (!(q->wx = calloc(1, sizeof *q->wx))) break;
        q->ok = q->kind == R_OBS ? !parse_observation(body, q->wx) : q->kind == R_FORECAST ? !parse_forecast(body, q->wx) : q->kind == R_HOURLY ? !parse_hourly(body, q->wx) : !parse_om(body, q->wx, q->now);
        break;
    case R_ALERTS:
        if (!(q->al = calloc(MAX_ALERTS, sizeof *q->al))) break;
        q->nal = parse_alerts(body, q->al, MAX_ALERTS, q->lat, q->lon, q->zones, q->now); q->ok = q->nal >= 0; break;
    case R_GEO:
        if (!(q->found = calloc(10, sizeof *q->found))) break;
        q->nfound = parse_geo(body, q->found, 10); q->ok = q->nfound >= 0; break;
    case R_CAPS:
        if (!(q->times = calloc(200, TIME_LEN))) break;
        q->ntimes = radar_times(body, q->times, 200); q->ok = q->ntimes > 0; break;
    case R_FRAME: { int w, h; q->rgba = png_rgba(body, n, &w, &h); q->ok = q->rgba && w == RS && h == RS; break; }
    }
    free(body); return q;
}
static void failure(char *out, size_t cap, const struct req *q, const char *what) {
    if (q->net) snprintf(out, cap, "Couldn't reach the %s: %s.", what, net_strerror(q->net));
    else if (q->status == 429 || q->status == 403) snprintf(out, cap, "The %s server is busy. Trying again shortly.", what);
    else if (q->status && q->status != 200) snprintf(out, cap, "The %s aren't available right now (the server answered %d).", what, q->status);
    else snprintf(out, cap, "The %s couldn't be read.", what);
}
static void take_wx(struct req *q) {   // one part of the weather into wx
    struct wx *w = q->wx;
    if (q->kind == R_OBS) {
        wx.have_now = w->have_now; wx.now_t = w->now_t; memcpy(wx.now_text, w->now_text, sizeof wx.now_text); wx.now_icon = w->now_icon;
        wx.temp = w->temp; wx.feels = w->feels; wx.wind = w->wind; wx.gust = w->gust; wx.humidity = w->humidity; wx.pressure = w->pressure; wx.wind_dir = w->wind_dir;
        t_obs = wall();
    } else if (q->kind == R_FORECAST) { memcpy(wx.d, w->d, sizeof wx.d); wx.nd = w->nd; memcpy(wx.detail, w->detail, sizeof wx.detail); wx.off = w->off; t_fc = wall(); }
    else if (q->kind == R_HOURLY) { memcpy(wx.h, w->h, sizeof wx.h); wx.nh = w->nh; wx.off = w->off; t_hr = wall(); chart_dirty = 1; }
    else { char st[64]; memcpy(st, wx.station, sizeof st); wx = *w; memcpy(wx.station, st, sizeof st); t_om = wall(); chart_dirty = 1; }
    wx.src = q->kind == R_OM ? SRC_OM : SRC_NWS; wx.got = wall();
}
static void take_alerts(struct req *q) {
    al_ok = wall(); al_fails = 0; al_err[0] = 0;
    free(al); al = q->al; nal = q->nal; q->al = NULL;
    int saved = 0;
    for (int i = 0; i < nal; i++) if (alert_tell(&told, &al[i], level, wall())) { alert_toast(&al[i]); saved = 1; }
    if (saved) save_told();
    if (shown_alert >= nal) shown_alert = -1;
}
static void frame_take(int i, const uint8_t *rgba) {
    if (!rbase || i < 0 || i >= nframes) return;
    if (!frames[i].bc && !(frames[i].bc = malloc(RS * RS))) return;
    radar_compose(rbase, rgba, rover, rout); fs_bc7_pack(&rout[0][0][0], RS * 4, RS, frames[i].bc);
    if (frame_at < 0 || i == nframes - 1) frame_at = i;
    frame_sent = -1;
}
static void take_times(struct req *q) {
    int picks[FRAMES], n = radar_pick(q->times, q->ntimes, picks); struct frame old[FRAMES]; int nold = nframes;
    memcpy(old, frames, sizeof old); memset(frames, 0, sizeof frames);
    for (int i = 0; i < n; i++) {   // frames already here are kept
        snprintf(frames[i].time, TIME_LEN, "%s", q->times[picks[i]]); frames[i].want = 1;
        for (int k = 0; k < nold; k++) if (old[k].bc && !strcmp(old[k].time, frames[i].time)) { frames[i].bc = old[k].bc; old[k].bc = NULL; frames[i].want = 0; }
    }
    for (int k = 0; k < nold; k++) free(old[k].bc);
    nframes = n; if (frame_at >= n) frame_at = n - 1;
    if (frame_at >= 0 && !frames[frame_at].bc) frame_at = -1;
    for (int i = n - 1; frame_at < 0 && i >= 0; i--) if (frames[i].bc) frame_at = i;
    frame_sent = -1;
}
static void done(void *result, int st, void *arg) {
    struct req *q = arg; (void)result; busy[q->lane] = 0;
    int mine = q->lane ? q->gen == rgen : q->gen == gen;
    if (st == PHONE_JOB_DONE && mine) {
        dirty = 1;
        if (q->ok > 0) {
            hold[q->lane] = 0;
            switch (q->kind) {
            case R_POINT: pt = q->pt; pt_state = 1; break;
            case R_STATIONS: pt.station[0] = 0; snprintf(pt.station, sizeof pt.station, "%s", q->pt.station); snprintf(wx.station, sizeof wx.station, "%s", q->station_name); t_st = wall(); break;
            case R_OBS: case R_FORECAST: case R_HOURLY: case R_OM: take_wx(q); weather_err[0] = 0; break;
            case R_ALERTS: take_alerts(q); break;
            case R_GEO:
                if (!searching) break;
                for (int i = 0; i < q->nfound && nfound < MAX_FOUND; i++) found[nfound++] = q->found[i];
                searching = 0; found_outside = 0; break;
            case R_CAPS: take_times(q); break;
            case R_FRAME: if (q->frame < nframes && !strcmp(frames[q->frame].time, q->path + strlen(q->path) - strlen(frames[q->frame].time))) frame_take(q->frame, q->rgba); break;
            }
        } else if (q->ok == -2) { pt_state = -1; phone_log("the place is outside the NWS's area: using Open-Meteo"); }
        else {
            char what[24]; snprintf(what, sizeof what, "%s", q->kind == R_ALERTS ? "alerts" : q->kind == R_GEO ? "place search" : q->kind >= R_CAPS ? "radar" : "weather");
            phone_log("request failed: %s: net %d, HTTP %d %s", KIND[q->kind], q->net, q->status, q->why);
            if (q->kind == R_ALERTS) { al_fails++; failure(al_err, sizeof al_err, q, "alerts"); }
            else if (q->kind == R_GEO) { searching = 0; failure(weather_err, sizeof weather_err, q, "place search"); }
            else if (q->kind == R_FRAME) frames[q->frame].want = 0;   // (left out of the animation)
            else if (q->kind != R_CAPS) failure(weather_err, sizeof weather_err, q, "forecasts");
            double wait = q->status == 429 || q->status == 403 ? 30 : q->net ? 60 : 20;
            hold[q->lane] = tick_now + (q->kind == R_ALERTS ? 0 : wait);
            if (q->kind == R_CAPS) caps_due = tick_now + 30;
        }
    }
    free(q->wx); free(q->al); free(q->found); free(q->times); free(q->rgba); free(q);
}
static int ask(int kind) {
    struct req *q = calloc(1, sizeof *q); if (!q) return -1;
    const struct place *p = cur(); q->kind = kind; q->lane = kind >= R_CAPS; q->gen = q->lane ? rgen : gen; q->now = wall();
    if (p) { q->lat = p->lat; q->lon = p->lon; }
    snprintf(q->host, sizeof q->host, "%s", kind == R_OM ? OM_HOST : kind == R_GEO ? GEO_HOST : kind >= R_CAPS ? RADAR_HOST : NWS_HOST);
    switch (kind) {
    case R_POINT: points_path(q->path, sizeof q->path, p->lat, p->lon); break;
    case R_STATIONS: stations_path(q->path, sizeof q->path, &pt); break;
    case R_OBS: observation_path(q->path, sizeof q->path, &pt); break;
    case R_FORECAST: case R_HOURLY: forecast_path(q->path, sizeof q->path, &pt, kind == R_HOURLY); break;
    case R_OM: om_path(q->path, sizeof q->path, p->lat, p->lon); break;
    case R_ALERTS: zones_of(q->zones, sizeof q->zones); snprintf(q->path, sizeof q->path, "/alerts/active?zone=%s", q->zones); break;
    case R_GEO: geo_path(q->path, sizeof q->path, geo_query); break;
    case R_CAPS: radar_caps_path(q->path, sizeof q->path, view.layer); break;
    }
    if (kind == R_FRAME) {
        int k = -1; for (int i = nframes - 1; i >= 0 && k < 0; i--) if (frames[i].want) k = i;   // the newest first
        if (k < 0) { free(q); return -1; }
        q->frame = k; frames[k].want = 0; radar_path(q->path, sizeof q->path, &view, frames[k].time);
    }
    if (phone_job(work, q, done) <= 0) { free(q); return -1; }
    busy[q->lane] = 1;
    if (kind == R_ALERTS) al_due_wall = wall() + ALERTS_S;
    if (kind == R_CAPS) caps_due = tick_now + CAPS_S;
    return 0;
}
static int on_screen(void) { return phone_shown() == 1; }
static void pump(void) {
    long long w = wall(); int shown = on_screen();
    if (!busy[0] && tick_now >= hold[0]) {
        const struct place *p = cur();
        if (geo_wanted) { geo_wanted = 0; if (!ask(R_GEO)) return; }
        if (p && p->us && !pt_state && (shown || (level && phone_game_pid()))) { ask(R_POINT); return; }
        int alerts_wanted = us_place() && pt_state == 1 && (shown || (level && phone_game_pid()));
        if (alerts_wanted && w >= al_due_wall) { ask(R_ALERTS); return; }
        if (p && shown) {
            if (us_place() && pt_state == 1) {
                if (!pt.station[0] && (!t_st || w - t_st > FORECAST_S)) { t_st = w; ask(R_STATIONS); return; }
                if (pt.station[0] && (!t_obs || w - t_obs > OBS_S)) { t_obs = w - OBS_S + 60; ask(R_OBS); return; }   // (a failure waits a minute)
                if (!t_fc || w - t_fc > FORECAST_S) { t_fc = w - FORECAST_S + 60; ask(R_FORECAST); return; }
                if (!t_hr || w - t_hr > FORECAST_S) { t_hr = w - FORECAST_S + 60; ask(R_HOURLY); return; }
            } else if (pt_state < 0 || !p->us) {
                if (!t_om || w - t_om > OM_S) { t_om = w - OM_S + 60; ask(R_OM); return; }
            }
        }
    }
    if (!busy[1] && tick_now >= hold[1] && view_ok && page == PAGE_RADAR && shown) {
        if (tick_now >= caps_due) { ask(R_CAPS); return; }
        ask(R_FRAME);
    }
}

// ---- the radar
static void radar_setup(void) {   // the map for the place and zoom; the pictures start over
    const struct place *p = cur(); rgen++;
    for (int i = 0; i < nframes; i++) { free(frames[i].bc); frames[i].bc = NULL; }
    nframes = 0; frame_at = -1; frame_sent = -1; caps_due = 0; view_ok = 0;
    if (!p || radar_layer(p->lat, p->lon) < 0) return;
    if (!rbase && (!(rbase = malloc(RS * RS * 4)) || !(rover = malloc(RS * RS * 4)) || !(rout = malloc(RS * RS * 4)))) { free(rbase); free(rover); rbase = rover = NULL; return; }
    radar_view(&view, p->lat, p->lon, zoom); radar_map(&view, rbase, rover); view_ok = 1;
}
static void radar_tick(void) {
    if (page != PAGE_RADAR || !view_ok || !phone_live_picture_visible()) { frame_sent = -1; return; }
    int have = 0; for (int i = 0; i < nframes; i++) have += frames[i].bc != NULL;
    if (!have) {   // the map alone until the first picture
        if (frame_sent != -2) { radar_compose(rbase, NULL, rover, rout); static uint8_t bc[RS * RS]; fs_bc7_pack(&rout[0][0][0], RS * 4, RS, bc); if (!phone_picture(PIC_RADAR, bc, sizeof bc)) frame_sent = -2; }
        return;
    }
    if (playing && tick_now >= frame_t) {   // about 4 a second, a second's rest on the newest
        int k = frame_at; do k = (k + 1) % nframes; while (!frames[k].bc);
        frame_at = k; frame_t = tick_now + (k == nframes - 1 ? 1.2 : 0.25); dirty = 1;
    }
    if (frame_at >= 0 && frames[frame_at].bc && frame_at != frame_sent && !phone_picture(PIC_RADAR, frames[frame_at].bc, RS * RS)) frame_sent = frame_at;
}

// ---- the screens
static void set_place(void) {   // a new first place: everything starts over
    gen++; pt_state = 0; memset(&pt, 0, sizeof pt); memset(&wx, 0, sizeof wx); t_obs = t_fc = t_hr = t_om = t_st = 0; weather_err[0] = 0;
    free(al); al = NULL; nal = 0; al_ok = 0; al_due_wall = 0; al_since = wall(); al_fails = 0; al_err[0] = 0; shown_alert = -1; hold[0] = 0;
    chart_dirty = 1; radar_setup(); dirty = 1;
    phone_log("place changed (%d saved)", places.n);
}
static void clock_of(char *out, size_t cap, long long t) { clock_text(out, cap, t, wx.got ? wx.off : 0, h24, 1, wall()); }
static int alerts_stale(void) { return us_place() && pt_state == 1 && wall() - (al_ok ? al_ok : al_since) > STALE_S; }
static void alerts_line(char *out, size_t cap) {
    char t[40];
    if (!cur()) { snprintf(out, cap, "Add a place to see its alerts."); return; }
    if (!us_place()) { snprintf(out, cap, "Alerts cover the US only."); return; }
    if (alerts_stale()) { clock_of(t, sizeof t, al_ok ? al_ok : al_since); snprintf(out, cap, "Alerts not checked since %s.%s%s", t, al_err[0] ? " " : "", al_err); return; }
    if (!al_ok) { snprintf(out, cap, "Checking alerts..."); return; }
    clock_of(t, sizeof t, al_ok);
    if (!nal) snprintf(out, cap, "No alerts in effect for %s as of %s.", cur()->name, t);
    else snprintf(out, cap, "%d alert%s for %s. Checked %s.", nal, nal == 1 ? "" : "s", cur()->name, t);
}
static void paint_now(void) {
    const struct place *p = cur(); char a[160], b[160], c[160], t[512];
    phone_text(0, p ? p->name : "No place yet");
    if (!p) {
        phone_text(1, " "); phone_text(2, "Add a place to start"); phone_int(0, 0); phone_int(1, 0); phone_text(7, " ");
        phone_text(4, "Choose Places, then Add a Place: a US ZIP code or town, or a city anywhere.~n~~n~Don't rely on FruitWeather as your only warning. It works only while "
                      "GTA VI and the app are running, and alerts can arrive late or not at all. Keep phone emergency alerts or a NOAA Weather Radio on.");
        phone_text(6, " "); return;
    }
    int has = wx.have_now; float temp = has ? wx.temp : wx.nh ? wx.h[0].temp : NONE;
    temp_text(a, sizeof a, temp, fahrenheit); phone_text(1, isnan(temp) ? "--" : a);
    phone_text(2, wx.now_text[0] ? wx.now_text : !wx.got ? (weather_err[0] ? "No data yet" : "Loading...") : " ");
    phone_int(0, wx.now_icon ? wx.now_icon : wx.nh ? wx.h[0].icon : 0);
    t[0] = 0;
    if (has) {
        temp_text(a, sizeof a, wx.feels, fahrenheit); wind_text(b, sizeof b, wx.wind, wx.gust, wx.wind_dir, fahrenheit);
        size_t n = 0;
        if (!isnan(wx.feels) && fabsf(wx.feels - wx.temp) >= 1) n += (size_t)snprintf(t + n, sizeof t - n, "Feels like %s~n~", a);
        n += (size_t)snprintf(t + n, sizeof t - n, "Wind %s", b);
        if (!isnan(wx.humidity)) n += (size_t)snprintf(t + n, sizeof t - n, "~n~Humidity %d%%", (int)lroundf(wx.humidity));
    }
    phone_text(4, t[0] ? t : " ");
    // today: the first day with a high, its low and rain chance
    int k = 0; while (k < wx.nd && isnan(wx.d[k].hi)) k++;
    if (k < wx.nd) {
        const struct day *d = &wx.d[k]; temp_text(a, sizeof a, d->hi, fahrenheit); temp_text(b, sizeof b, d->lo, fahrenheit);
        if (isnan(d->lo) && k + 1 < wx.nd) temp_text(b, sizeof b, wx.d[k + 1].lo, fahrenheit);
        snprintf(t, sizeof t, "%s: %s / %s%s%s", k == 0 && wx.src == SRC_OM ? "Today" : d->name, a, b, d->pop > 0 ? ", rain " : "", "");
        if (d->pop > 0) { size_t n = strlen(t); snprintf(t + n, sizeof t - n, "%d%%", d->pop); }
        phone_text(7, t);
    } else phone_text(7, " ");
    // the top alert
    if (us_place() && nal) { clock_of(c, sizeof c, al[0].expires); snprintf(t, sizeof t, "%s until %s%s", al[0].event, c, nal > 1 ? " (more)" : ""); phone_text(5, t); phone_int(1, 1); }
    else phone_int(1, 0);
    // where it came from
    size_t n = 0; t[0] = 0;
    if (weather_err[0] && !wx.got) n += (size_t)snprintf(t, sizeof t, "%s ", weather_err);
    if (has && wx.src == SRC_NWS) { clock_of(c, sizeof c, wx.now_t); n += (size_t)snprintf(t + n, sizeof t - n, "Observed %s%s%s. ", c, wx.station[0] ? " at " : "", wx.station); }
    else if (wx.src == SRC_OM) n += (size_t)snprintf(t + n, sizeof t - n, "Weather data by Open-Meteo.com. ");
    alerts_line(b, sizeof b); if (us_place() || !cur()->us) snprintf(t + n, sizeof t - n, "%s", b);
    phone_text(6, t[0] ? t : " ");
}
static void paint_forecast(void) {
    char a[64], b[64], t[300], sub[255]; int n = 0;
    phone_text(0, view_days ? "7 Days" : "Next 24 Hours"); phone_int(2, view_days);
    if (!view_days) {
        int first = 0; while (first < wx.nh && wx.h[first].t + 3600 <= wall()) first++;   // (the hour now first)
        for (int i = first; i < wx.nh && n < 24; i++, n++) {
            const struct hour *h = &wx.h[i]; hour_text(a, sizeof a, h->t, wx.off, h24); temp_text(b, sizeof b, h->temp, fahrenheit);
            snprintf(t, sizeof t, "%s   %s", n ? a : "Now", b);
            int mph = fahrenheit, v = isnan(h->wind) ? -1 : (int)lroundf(mph ? h->wind / 1.609344f : h->wind);
            snprintf(sub, sizeof sub, "Rain %d%%%s", h->pop < 0 ? 0 : h->pop, "");
            if (v >= 0) { size_t m = strlen(sub); snprintf(sub + m, sizeof sub - m, ", wind %d %s", v, mph ? "mph" : "km/h"); }
            phone_list_row(0, n, h->icon ? h->icon : WI_CLOUD, t, sub);
        }
        if (chart_dirty && n) {
            static uint8_t px[CS][CS][4]; float lo, hi; chart_draw(&wx.h[first], n, px, &lo, &hi); fs_bc7_pack(&px[0][0][0], CS * 4, CS, chart_bc);
            if (!phone_picture(PIC_CHART, chart_bc, sizeof chart_bc)) chart_dirty = 0;
            temp_text(a, sizeof a, hi, fahrenheit); phone_text(4, a); temp_text(a, sizeof a, lo, fahrenheit); phone_text(5, a);
            hour_text(a, sizeof a, wx.h[first].t, wx.off, h24); phone_text(6, a);
            hour_text(a, sizeof a, wx.h[first + n / 2].t, wx.off, h24); phone_text(7, a);
            hour_text(a, sizeof a, wx.h[first + n - 1].t, wx.off, h24); phone_text(8, a);
        }
    } else {
        for (int i = 0; i < wx.nd && n < ROWS; i++, n++) {
            const struct day *d = &wx.d[i]; temp_text(a, sizeof a, d->hi, fahrenheit); temp_text(b, sizeof b, d->lo, fahrenheit);
            if (isnan(d->hi)) snprintf(t, sizeof t, "%s   low %s", d->name, b); else snprintf(t, sizeof t, "%s   %s / %s", d->name, a, b);
            snprintf(sub, sizeof sub, "%s%s", d->text, "");
            if (d->pop > 0) { size_t m = strlen(sub); snprintf(sub + m, sizeof sub - m, ", rain %d%%", d->pop); }
            phone_list_row(0, n, d->icon ? d->icon : WI_CLOUD, t, sub);
        }
    }
    phone_list_count(0, n);
    if (!cur()) snprintf(t, sizeof t, "Add a place first: Now, then Places.");
    else if (!wx.got) snprintf(t, sizeof t, "%s", weather_err[0] ? weather_err : "Loading...");
    else { clock_of(a, sizeof a, wx.got); snprintf(t, sizeof t, "Updated %s. %s", a, wx.src == SRC_OM ? "Weather data by Open-Meteo.com." : "From the National Weather Service."); }
    if (wx.got && !n) snprintf(t, sizeof t, "%s", view_days ? "No daily forecast yet." : "No hourly forecast yet.");
    phone_text(1, t);
}
static void paint_radar(void) {
    char t[200], a[48];
    phone_text(1, ZOOM_NAME[zoom]); phone_text(2, playing ? "Playing" : "Paused"); phone_int(2, view_ok);
    if (!cur()) { phone_text(0, "Add a place to see its radar."); phone_text(4, " "); return; }
    if (!view_ok) { phone_text(0, "Radar covers the US only."); phone_text(4, "The NWS's radar covers the US, Alaska, Hawaii, Puerto Rico and Guam."); return; }
    int have = 0; for (int i = 0; i < nframes; i++) have += frames[i].bc != NULL;
    if (frame_at >= 0 && frames[frame_at].bc) {
        long long tt; if (iso_time(frames[frame_at].time, &tt, NULL)) tt = 0;
        clock_text(a, sizeof a, tt, wx.got ? wx.off : 0, h24, 0, wall());
        int pos = 0; for (int i = 0; i <= frame_at; i++) pos += frames[i].bc != NULL;
        snprintf(t, sizeof t, "%s   (%d of %d)%s", a, pos, have, frame_at == nframes - 1 ? "  latest" : "");
    } else snprintf(t, sizeof t, "Loading the radar...");
    phone_text(0, t);
    phone_text(4, "The last hour of rain and snow. Blue is light, then green, yellow and red for heavy. Left and Right change the zoom. Radar: NWS.");
}
static void paint_alerts(void) {
    char t[300], sub[255], c[48]; int n = 0;
    alerts_line(t, sizeof t); phone_text(0, t);
    for (int i = 0; us_place() && i < nal && n < ROWS; i++, n++) {
        clock_of(c, sizeof c, al[i].expires);
        snprintf(t, sizeof t, "%s%s", al[i].event, al[i].threat ? ": " : ""); if (al[i].threat) { size_t m = strlen(t); snprintf(t + m, sizeof t - m, "%s", threat_text(al[i].threat)); }
        snprintf(sub, sizeof sub, "Until %s - %s", c, al[i].area);
        phone_list_row(0, n, alert_icon(al[i].event), t, sub);
    }
    phone_list_count(0, n);
}
static void split_text(const char *s, char *a, char *b, size_t cap) {   // s into two texts of up to cap - 1 bytes, at a space
    size_t n = strlen(s); a[0] = b[0] = 0;
    if (n < cap) { snprintf(a, cap, "%s", s); return; }
    size_t k = cap - 1; while (k > cap / 2 && s[k] != ' ') k--;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
    memcpy(a, s, k); a[k] = 0;
    const char *r = s + k; while (*r == ' ') r++;
    if (strlen(r) < cap) snprintf(b, cap, "%s", r);
    else { size_t m = cap - 4; while (m > 0 && ((unsigned char)r[m] & 0xC0) == 0x80) m--; memcpy(b, r, m); memcpy(b + m, "...", 4); }
}
static void paint_alert(void) {
    if (shown_alert < 0 || shown_alert >= nal) { phone_text(4, "This alert has ended."); for (int i = 5; i <= 9; i++) phone_text(i, " "); return; }
    const struct alert *x = &al[shown_alert]; char t[512], c[48], d[48], a[PH_TEXTLEN], b[PH_TEXTLEN];
    snprintf(t, sizeof t, "%s%s%s", x->event, x->threat ? "~n~" : "", threat_text(x->threat)); phone_text(4, t);
    clock_of(c, sizeof c, x->expires); clock_of(d, sizeof d, x->sent);
    snprintf(t, sizeof t, "Until %s. %s", c, x->area); phone_text(5, t);
    split_text(x->text[0] ? x->text : x->headline, a, b, 500); phone_text(6, a[0] ? a : " "); phone_text(7, b[0] ? b : " ");
    if (x->instruction[0]) { snprintf(t, sizeof t, "What to do: %.480s", x->instruction); phone_text(8, t); } else phone_text(8, " ");
    snprintf(t, sizeof t, "From %s, sent %s.", x->sender[0] ? x->sender : "the National Weather Service", d); phone_text(9, t);
}
static void paint_places(void) {
    char t[300]; int n = 0;
    if (found_mode) {
        for (int i = 0; i < nfound && n < ROWS - 1; i++, n++) phone_list_row(0, n, 0, found[i].name, found[i].where);
        if (found_outside && n < ROWS) phone_list_row(0, n++, 0, "Search outside the US", "Asks Open-Meteo.com for the name");
        if (searching) snprintf(t, sizeof t, "Looking for \"%s\"...", typed);
        else if (!nfound) snprintf(t, sizeof t, "No place matches \"%s\".%s%s", typed, weather_err[0] ? " " : "", weather_err);
        else snprintf(t, sizeof t, "Places matching \"%s\". Choose one to show it and watch it for alerts.", typed);
        phone_text(0, t); phone_int(2, 0); phone_text(1, " ");
    } else {
        for (int i = 0; i < places.n; i++, n++) phone_list_row(0, n, 0, places.p[i].name, i == 0 ? (places.p[i].us ? "Shown and watched for alerts" : "Shown (alerts cover the US only)") : "Choose to show it");
        phone_text(0, places.n ? "The first place is the one shown and watched for alerts." : "No places yet. Add a US ZIP code or town, or a city anywhere.");
        phone_int(2, places.n > 0); phone_text(1, places.n ? places.p[0].name : " ");
    }
    phone_list_count(0, n);
}
static void paint_settings(void) {
    phone_text(0, LEVEL_NAME[level]); phone_text(1, fahrenheit ? "\xC2\xB0" "F, mph" : "\xC2\xB0" "C, km/h"); phone_text(2, h24 ? "24-hour" : "12-hour");
}
static void paint(void) {
    if (!dirty && tick_now - paint_t < 30) return;   // (every 30 s anyway: ages and "not checked since")
    dirty = 0; paint_t = tick_now;
    switch (page) {
    case PAGE_NOW: paint_now(); break;
    case PAGE_FORECAST: paint_forecast(); break;
    case PAGE_RADAR: paint_radar(); break;
    case PAGE_ALERTS: paint_alerts(); break;
    case PAGE_PLACES: paint_places(); break;
    case PAGE_SETTINGS: paint_settings(); break;
    case PAGE_ALERT: paint_alert(); break;
    }
}

// ---- what the player does
static void go(int p) { page = p; dirty = 1; phone_page(p); }
static void choose_place(const struct place *p) {
    places_front(&places, p); save_places(); found_mode = 0; set_place(); go(PAGE_NOW);
}
static void search(const char *text) {
    double lat, lon; int zip, idx[MAX_FOUND];
    snprintf(typed, sizeof typed, "%s", text); nfound = 0; found_outside = 0; searching = 0; weather_err[0] = 0; found_mode = 1;
    if (!zip_find(text, &lat, &lon, &zip)) {
        struct found *f = &found[nfound++]; int k = nearest_place(lat, lon); char town[64] = "";
        if (k >= 0) town_name(town, sizeof town, k);
        snprintf(f->name, sizeof f->name, "%s%s%05d", town, town[0] ? " " : "ZIP ", zip); snprintf(f->where, sizeof f->where, "ZIP code %05d, United States", zip);
        f->lat = lat; f->lon = lon; f->us = 1;
    } else {
        int n = town_find(text, idx, MAX_FOUND - 1);
        for (int i = 0; i < n; i++) {
            struct found *f = &found[nfound++]; town_name(f->name, sizeof f->name, idx[i]);
            const char *st = PLACES[idx[i]].st; const char *sn = st; for (int s = 0; s < STATES_N; s++) if (!strcmp(STATE_NAMES[s][0], st)) sn = STATE_NAMES[s][1];
            snprintf(f->where, sizeof f->where, "%s, United States", sn); f->lat = PLACES[idx[i]].lat / 10000.0; f->lon = PLACES[idx[i]].lon / 10000.0; f->us = 1;
        }
        if (n) found_outside = 1;
        else { snprintf(geo_query, sizeof geo_query, "%s", text); geo_wanted = 1; searching = 1; }
    }
    phone_log("search: %d US matches%s", nfound, searching ? ", asking Open-Meteo" : "");
    go(PAGE_PLACES);
}
static void typed_text(void) {
    char t[PHONE_TEXT_MAX * 3 + 1]; int was = asking; asking = 0;
    if (!was || phone_text_input_result(t, sizeof t) != PHONE_TEXT_OK) return;
    for (char *c = t; *c; c++) if (*c == '~' || *c == '|' || *c == ';') *c = ' ';
    size_t a = strspn(t, " "), n = strlen(t); while (n > a && t[n - 1] == ' ') t[--n] = 0;
    if (!t[a]) return;
    if (n - a > 60) { n = a + 60; while (n > a && ((unsigned char)t[n] & 0xC0) == 0x80) n--; t[n] = 0; }
    search(t + a);
}
static void row_chosen(int i) {
    if (page == PAGE_ALERTS && i < nal) { shown_alert = i; go(PAGE_ALERT); }
    else if (page == PAGE_PLACES && found_mode) {
        if (i < nfound) {
            struct place p; snprintf(p.name, sizeof p.name, "%s", found[i].name); p.lat = found[i].lat; p.lon = found[i].lon;
            p.us = found[i].us || in_us(p.lat, p.lon); choose_place(&p);
        } else if (found_outside && i == nfound) { snprintf(geo_query, sizeof geo_query, "%s", typed); geo_wanted = 1; searching = 1; nfound = 0; found_outside = 0; dirty = 1; }
    } else if (page == PAGE_PLACES && i < places.n && i > 0) { struct place p = places.p[i]; choose_place(&p); }
    else if (page == PAGE_PLACES && i == 0) go(PAGE_NOW);
}
static int step(int v, int n, int left) { return (v + (left ? n - 1 : 1)) % n; }
static void open_url(const char *u) {
#ifdef FB_TEST
    snprintf(test_opened, sizeof test_opened, "%s", u);
#endif
    if (phone_open_url(u)) phone_log("the browser didn't open");
}
static void make_sample(void) {   // a made-up alert marked TEST, at the top of the list, and its toast
    struct alert *n = calloc(MAX_ALERTS, sizeof *n); if (!n) return;
    struct alert *x = &n[0]; long long w = wall();
    snprintf(x->key, sizeof x->key, "TEST"); snprintf(x->event, sizeof x->event, "TEST Tornado Warning"); snprintf(x->area, sizeof x->area, "A made-up county (a test)");
    snprintf(x->sender, sizeof x->sender, "FruitWeather (a test, not the NWS)");
    snprintf(x->text, sizeof x->text, "THIS IS A TEST. No warning is in effect. This made-up alert shows how a warning looks in FruitWeather.");
    snprintf(x->instruction, sizeof x->instruction, "Nothing: this is a test.");
    x->sent = w; x->expires = w + 1800; x->kind = K_WARNING; x->near = 1; x->off = wx.got ? wx.off : 0;
    for (int i = 0; i < nal && i + 1 < MAX_ALERTS; i++) n[i + 1] = al[i];
    int k = nal + 1 < MAX_ALERTS ? nal + 1 : MAX_ALERTS;
    free(al); al = n; nal = k; sample_alert = 1; dirty = 1;
    tell("TEST Tornado Warning", "A test of FruitWeather's alerts. No warning is in effect.", w + 600);
    phone_log("sample alert");
}
static void handle(int ev) {
    int left = PHONE_EV_IS_LEFT(ev), e = left ? ev & 0x7f : ev;
    if (PHONE_EV_IS_ROW(ev)) row_chosen(PHONE_EV_ROW_OF(ev));
    else if (ev >= PHONE_EV_PAGE(0) && ev <= PHONE_EV_PAGE(PAGE_ALERT)) {
        int was = page; page = ev - PHONE_EV_PAGE(0); dirty = 1;
        if (page == PAGE_PLACES && was != PAGE_PLACES && !asking && !searching) found_mode = found_mode && was == PAGE_PLACES;
        if (page == PAGE_FORECAST) chart_dirty = 1;
        if (page == PAGE_RADAR) { frame_sent = -1; caps_due = 0; }
    }
    else if (ev == PHONE_EV_SHOWN) { dirty = 1; chart_dirty = 1; frame_sent = -1; }
    else if (ev == PHONE_EV_GAME) { feed_addr = 0; dirty = 1; }
    else if (ev == PHONE_EV_TEXT) typed_text();
    else if (ev == EV_FW_OPEN_ALERTS) go(PAGE_ALERTS);
    else if (ev == EV_FW_PLACES) { found_mode = 0; go(PAGE_PLACES); }
    else if (ev == EV_FW_SETTINGS) go(PAGE_SETTINGS);
    else if (ev == EV_FW_REFRESH) { t_obs = t_fc = t_hr = t_om = 0; al_due_wall = 0; hold[0] = 0; dirty = 1; }
    else if (ev == EV_FW_CHECK) { al_due_wall = 0; hold[0] = 0; dirty = 1; }
    else if (e == EV_FW_VIEW) { view_days = !view_days; phone_pref_set_int("days", view_days); chart_dirty = 1; dirty = 1; }
    else if (e == EV_FW_ZOOM) { zoom = step(zoom, ZOOMS, left); phone_pref_set_int("zoom", zoom); radar_setup(); dirty = 1; }
    else if (e == EV_FW_PLAY) { playing = !playing; frame_t = 0; if (!playing && nframes) { frame_at = nframes - 1; while (frame_at > 0 && !frames[frame_at].bc) frame_at--; } dirty = 1; }
    else if (ev == EV_FW_ADD) { if (!phone_text_input("US ZIP code, town, or a city anywhere", "", 60)) asking = 1; }
    else if (ev == EV_FW_REMOVE) { if (places.n) { places_drop(&places, 0); save_places(); set_place(); } dirty = 1; }
    else if (e == EV_FW_LEVEL) { level = step(level, LV_N, left); phone_pref_set_int("level", level); dirty = 1; }
    else if (e == EV_FW_UNITS) { fahrenheit = !fahrenheit; phone_pref_set_int("fahrenheit", fahrenheit); chart_dirty = 1; dirty = 1; }
    else if (e == EV_FW_CLOCK) { h24 = !h24; phone_pref_set_int("h24", h24); chart_dirty = 1; dirty = 1; }
    else if (ev == EV_FW_LINK_NWS) open_url("https://www.weather.gov/");
    else if (ev == EV_FW_LINK_OM) open_url("https://open-meteo.com/");
}

// ---- the app
void app_init(void) {
    char t[1600]; phone_pref_text("places", t, sizeof t, ""); places_read(&places, t);
#ifdef FB_TEST
    if (test_places) places_read(&places, test_places);
#endif
    phone_pref_text("told", t, sizeof t, ""); told_read(&told, t, wall());
    level = pref_in("level", LV_WATCHES, LV_N - 1); fahrenheit = pref_in("fahrenheit", 1, 1); h24 = pref_in("h24", 0, 1);
    view_days = pref_in("days", 0, 1); zoom = pref_in("zoom", 1, ZOOMS - 1);
    wall_start = wall(); set_place();
    phone_log("started: %d places, the first %s, toasts: %s", places.n, !places.n ? "none" : places.p[0].us ? "in the US" : "outside the US", LEVEL_NAME[level]);
    paint();
}
void app_tick(double now) {
    tick_now = now;
    if (phone_trigger("probe")) { t_obs = t_fc = t_hr = t_om = 0; al_due_wall = 0; hold[0] = hold[1] = 0; caps_due = 0; phone_log("probe: everything is asked again"); }
    if (phone_trigger("sample")) make_sample();
    if (phone_trigger("probetoast")) tell("TEST Severe Thunderstorm Warning", "A test toast from FruitWeather. No warning is in effect.", wall() + 120);
    pump(); radar_tick(); toast_tick(); paint();
}
void app_event(int ev) { handle(ev); paint(); }
void app_stop(void) {
    free(al); al = NULL; nal = 0;
    for (int i = 0; i < nframes; i++) { free(frames[i].bc); frames[i].bc = NULL; }
    free(rbase); free(rover); free(rout); rbase = rover = rout = NULL;
}
