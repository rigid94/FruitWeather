// alerts.h - the NWS's active alerts for a place: what they say, which are worth a toast, and which were told already.
// No phone, no network, no clock of its own: tests/test_parts.c.
//   One storm is one alert however many messages the NWS sends about it: messages are matched by their VTEC event
//   (office, phenomenon, significance, number), or without one by the first message they refer to.
//   A storm toasts once; again only when its threat is raised (radar indicated -> observed, considerable -> catastrophic).
//   A warning drawn as an area toasts only when that area comes within NEAR_KM of the place: the county's other warnings
//   are listed, not told. Cancelled, expired, test and exercise messages never toast and aren't listed.
#pragma once
#include "weather.h"

#define MAX_ALERTS 24
#define MAX_POLY 96
#define NEAR_KM 8.05                  // 5 miles
#define MAX_TOLD 24
enum { LV_OFF, LV_WARNINGS, LV_WATCHES, LV_ALL, LV_N };   // the toast setting: Warnings and tornado / severe storm watches is the default
static const char *const LEVEL_NAME[LV_N] = {"Off", "Warnings", "Warnings and Watches", "Everything"};
enum { K_OTHER, K_STATEMENT, K_ADVISORY, K_WATCH, K_WARNING };

struct alert {
    char key[40];                     // the storm: "KMLB.TO.W.0008", or the first message's id
    char event[64], headline[200], area[200], sender[64];
    char text[1400], instruction[600];
    long long sent, expires;          // expires: when it ends ("ends", else "expires")
    int off;                          // the UTC offset its times were written in
    int kind, threat, cancel;         // K_*; threat 0..3 (see threat_of); cancel: a cancel or expiry message
    int npoly; float poly[MAX_POLY][2];   // its area (lon, lat), if it has one
    int near;                         // -1: no area; 0: its area is further than NEAR_KM; 1: within
};
struct told { char key[40]; int threat; long long until; };

static int kind_of(const char *event) {
    size_t n = strlen(event);
#define ENDS(s) (n >= sizeof(s) - 1 && !strcmp(event + n - (sizeof(s) - 1), s))
    if (ENDS(" Warning") || ENDS(" Emergency")) return K_WARNING;
    if (ENDS(" Watch")) return K_WATCH;
    if (ENDS(" Advisory")) return K_ADVISORY;
    if (ENDS(" Statement") || ENDS(" Outlook") || ENDS(" Message")) return K_STATEMENT;
    return K_OTHER;
#undef ENDS
}
// Toast it at this setting?
static int worth_toast(const struct alert *a, int level) {
    if (level == LV_OFF || a->cancel) return 0;
    if (a->kind == K_WARNING) return a->near != 0;
    if (a->kind == K_WATCH) return level >= LV_ALL || (level >= LV_WATCHES && (!strcmp(a->event, "Tornado Watch") || !strcmp(a->event, "Severe Thunderstorm Watch")));
    return level >= LV_ALL && a->kind == K_ADVISORY;
}
// The NWS's damage threat tags: 1 observed, 2 considerable, 3 catastrophic / destructive
static int threat_of(const char *a, const char *b) {
    static const char *const K[] = {"tornadoDetection", "tornadoDamageThreat", "thunderstormDamageThreat", "flashFloodDamageThreat", "flashFloodDetection"};
    const char *pa, *pb = json_in(a, b, "parameters", &pa); int t = 0; if (!pb) return 0;
    for (int i = 0; i < 5; i++) {
        const char *v = json_key(pa, pb, K[i]); char s[40]; if (!v || *v != '[') continue;
        for (v++; js_space(*v); v++) {}
        json_string(s, sizeof s, v);
        int x = !strcmp(s, "OBSERVED") ? 1 : !strcmp(s, "CONSIDERABLE") ? 2 : !strcmp(s, "CATASTROPHIC") || !strcmp(s, "DESTRUCTIVE") ? 3 : 0;
        if (x > t) t = x;
    }
    return t;
}
static const char *threat_text(int t) { return t == 1 ? "Observed" : t == 2 ? "Considerable damage threat" : t == 3 ? "Catastrophic threat" : ""; }

// ---- distance from the place to an area (a flat map around the place: fine for a few miles)
static double area_km(const struct alert *a, double lat, double lon) {
    if (a->npoly < 3) return -1;
    double kx = 111.32 * cos(lat * M_PI / 180), ky = 110.57, best = 1e9; int inside = 0;
    for (int i = 0, j = a->npoly - 1; i < a->npoly; j = i++) {
        double xi = (a->poly[i][0] - lon) * kx, yi = (a->poly[i][1] - lat) * ky, xj = (a->poly[j][0] - lon) * kx, yj = (a->poly[j][1] - lat) * ky;
        if ((yi > 0) != (yj > 0) && 0 < (xj - xi) * (0 - yi) / (yj - yi) + xi) inside = !inside;
        double dx = xj - xi, dy = yj - yi, l = dx * dx + dy * dy, t = l > 0 ? -(xi * dx + yi * dy) / l : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
        double d = hypot(xi + t * dx, yi + t * dy); if (d < best) best = d;
    }
    return inside ? 0 : best;
}

// ---- reading /alerts/active
static void vtec_key(char *out, size_t cap, const char *v, int *cancel) {   // "/O.CAN.KMLB.TO.W.0008.2612..../" -> "KMLB.TO.W.0008"
    char act[4], office[5], ph[3], sig[2]; int etn;
    if (sscanf(v, "/%*1[OTEX].%3[A-Z].%4[A-Z].%2[A-Z].%1[A-Z].%4d", act, office, ph, sig, &etn) == 5) {
        snprintf(out, cap, "%s.%s.%s.%04d", office, ph, sig, etn); if (!strcmp(act, "CAN") || !strcmp(act, "EXP")) *cancel = 1;
    }
}
// Does the message name one of `zones` ("KSC177,KSZ039")? An empty list takes every message
static int for_zones(const char *a, const char *b, const char *zones) {
    if (!zones || !zones[0]) return 1;
    const char *ga, *gb = json_in(a, b, "geocode", &ga), *ua, *ub = gb ? json_in(ga, gb, "UGC", &ua) : NULL;
    if (!ub) return 0;
    for (const char *z = zones; *z;) {
        size_t n = strcspn(z, ","); char q[16];
        if (n > 0 && n < 12) { snprintf(q, sizeof q, "\"%.*s\"", (int)n, z); for (const char *p = ua; (p = strstr(p, q)) && p < ub;) return 1; }
        z += n; if (*z == ',') z++;
    }
    return 0;
}
static void read_alert(const char *f, const char *fe, struct alert *x, double lat, double lon, const char *zones) {
    memset(x, 0, sizeof *x);
    const char *a, *b = json_in(f, fe, "properties", &a); if (!b || !for_zones(a, b, zones)) return;
    char s[48], mt[16];
    json_string(x->event, sizeof x->event, json_key(a, b, "event")); json_string(x->headline, sizeof x->headline, json_key(a, b, "headline"));
    json_string(x->area, sizeof x->area, json_key(a, b, "areaDesc")); json_string(x->sender, sizeof x->sender, json_key(a, b, "senderName"));
    json_string(x->text, sizeof x->text, json_key(a, b, "description")); json_string(x->instruction, sizeof x->instruction, json_key(a, b, "instruction"));
    json_string(s, sizeof s, json_key(a, b, "sent")); iso_time(s, &x->sent, &x->off);
    json_string(s, sizeof s, json_key(a, b, "ends")); if (iso_time(s, &x->expires, NULL)) { json_string(s, sizeof s, json_key(a, b, "expires")); iso_time(s, &x->expires, NULL); }
    json_string(mt, sizeof mt, json_key(a, b, "messageType")); x->cancel = !strcmp(mt, "Cancel");
    json_string(s, sizeof s, json_key(a, b, "status")); if (strcmp(s, "Actual")) x->cancel = 1;   // (Test, Exercise, System, Draft)
    x->kind = kind_of(x->event); x->threat = threat_of(a, b);
    const char *pa, *pb = json_in(a, b, "parameters", &pa), *v = pb ? json_key(pa, pb, "VTEC") : NULL;
    if (v && *v == '[') { char vt[80]; for (v++; js_space(*v); v++) {} json_string(vt, sizeof vt, v); vtec_key(x->key, sizeof x->key, vt, &x->cancel); }
    if (!x->key[0]) {   // the first message it refers to, else its own id (the part after the last "." groups: the id is long)
        const char *ra, *re = json_in(a, b, "references", &ra), *r, *rend, *p = ra; char id[200] = "";
        if (re && (r = json_next(&p, re, &rend))) json_string(id, sizeof id, json_key(r, rend, "identifier"));
        if (!id[0]) json_string(id, sizeof id, json_key(a, b, "id"));
        const char *k = strstr(id, "2.49.0.1.840.0."); snprintf(x->key, sizeof x->key, "%s", k ? k + 15 : id);
    }
    const char *g, *ge = json_in(f, fe, "geometry", &g), *c, *ce;
    if (ge && (ce = json_in(g, ge, "coordinates", &c))) {   // [[[lon, lat], ...]]: the first ring
        const char *q = c + 1; while (q < ce && *q != '[') q++;
        for (q++; q < ce && x->npoly < MAX_POLY;) {
            while (q < ce && *q != '[' && *q != ']') q++;
            if (q >= ce || *q == ']') break;
            float lo, la; if (sscanf(q, "[%f ,%f", &lo, &la) != 2 && sscanf(q, "[%f,%f", &lo, &la) != 2) break;
            x->poly[x->npoly][0] = lo; x->poly[x->npoly][1] = la; x->npoly++;
            while (q < ce && *q != ']') q++;
            q++;
        }
    }
    double km = area_km(x, lat, lon); x->near = km < 0 ? -1 : km <= NEAR_KM;
}
static int by_kind(const void *p, const void *q) {   // warnings first, then the latest sent
    const struct alert *a = p, *b = q;
    if (a->kind != b->kind) return b->kind - a->kind;
    return a->sent < b->sent ? 1 : a->sent > b->sent ? -1 : 0;
}
// The alerts that stand now: one per storm (its latest message), none cancelled or over. How many; -1: not an alerts answer
// zones: the place's ("KSC177,KSZ039"): a message for other zones only (a cancel for the next county) is left out
static int parse_alerts(const char *body, struct alert *out, int max, double lat, double lon, const char *zones, long long now) {
    const char *e0 = body + strlen(body), *fa, *fe = json_in(body, e0, "features", &fa), *f, *ffe, *p = fa;
    if (!fe) return -1;
    static struct alert x; int n = 0, gone_n = 0; static char gone[MAX_ALERTS * 2][40];   // (one caller: the request worker)
    while ((f = json_next(&p, fe, &ffe))) {
        read_alert(f, ffe, &x, lat, lon, zones);
        if (!x.event[0]) continue;
        if (x.cancel || (x.expires && x.expires <= now)) { if (gone_n < MAX_ALERTS * 2) snprintf(gone[gone_n++], 40, "%s", x.key); continue; }
        int k = 0; while (k < n && strcmp(out[k].key, x.key)) k++;
        if (k < n) { if (x.sent >= out[k].sent) out[k] = x; continue; }
        if (n < max) out[n++] = x;
    }
    for (int i = n - 1; i >= 0; i--) for (int g = 0; g < gone_n; g++) if (!strcmp(out[i].key, gone[g])) {   // (a cancel newer than the storm's last message)
        memmove(&out[i], &out[i + 1], sizeof out[0] * (size_t)(--n - i)); break;
    }
    qsort(out, (size_t)n, sizeof out[0], by_kind);
    return n;
}

// ---- what was told: kept across restarts as "key threat until;..." in the settings
struct told_list { struct told t[MAX_TOLD]; int n; };
static void told_read(struct told_list *l, const char *s, long long now) {
    l->n = 0;
    while (*s && l->n < MAX_TOLD) {
        struct told t; int used = 0;
        if (sscanf(s, "%39s %d %lld%n", t.key, &t.threat, &t.until, &used) == 3 && t.until > now) l->t[l->n++] = t;
        s += used ? used : 1; while (*s == ';' || *s == ' ') s++;
        if (!used) break;
    }
}
static void told_text(const struct told_list *l, char *out, size_t cap) {
    size_t n = 0; out[0] = 0;
    for (int i = 0; i < l->n; i++) {
        int k = snprintf(out + n, cap - n, "%s%s %d %lld", i ? ";" : "", l->t[i].key, l->t[i].threat, l->t[i].until);
        if (k < 0 || n + (size_t)k >= cap) break;
        n += (size_t)k;
    }
}
// Should this alert toast now? 1: yes (and it's noted as told); 0: no
static int alert_tell(struct told_list *l, const struct alert *a, int level, long long now) {
    if (!worth_toast(a, level)) return 0;
    for (int i = l->n - 1; i >= 0; i--) if (l->t[i].until <= now) { l->t[i] = l->t[--l->n]; }   // (over: forgotten)
    for (int i = 0; i < l->n; i++) if (!strcmp(l->t[i].key, a->key)) {
        if (a->threat <= l->t[i].threat) return 0;
        l->t[i].threat = a->threat; return 1;
    }
    if (l->n == MAX_TOLD) { memmove(l->t, l->t + 1, sizeof l->t[0] * (MAX_TOLD - 1)); l->n--; }
    struct told *t = &l->t[l->n++]; snprintf(t->key, sizeof t->key, "%s", a->key); t->threat = a->threat;
    t->until = a->expires > now ? a->expires + 3600 : now + 6 * 3600;   // (an hour past its end: a late update doesn't tell it again)
    return 1;
}
// Which icon goes with an alert (the weather icons)
static int alert_icon(const char *ev) {
    if (strstr(ev, "Tornado") || strstr(ev, "Thunderstorm") || strstr(ev, "Hurricane") || strstr(ev, "Tropical") || strstr(ev, "Storm Surge")) return WI_STORM;
    if (strstr(ev, "Flood") || strstr(ev, "Rain")) return WI_RAIN;
    if (strstr(ev, "Winter") || strstr(ev, "Snow") || strstr(ev, "Ice") || strstr(ev, "Blizzard") || strstr(ev, "Freez") || strstr(ev, "Frost") || strstr(ev, "Cold") || strstr(ev, "Chill")) return WI_SNOW;
    if (strstr(ev, "Fog") || strstr(ev, "Smoke") || strstr(ev, "Dust") || strstr(ev, "Air")) return WI_FOG;
    if (strstr(ev, "Heat")) return WI_SUN;
    return WI_CLOUD;
}
