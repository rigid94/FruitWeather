// test_app.c - the whole app on a PC: FruitBasket's desktop phone (sdk/desktop), the recorded answers (fake_fetch.c) and
// a set clock. Places are public ones: a ZIP code in Topeka, Kansas, Edgewater, Florida (the recorded tornado warning of
// 2026-12-14) and London.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "phone_desktop.h"
#include "app_gen.h"
#include "fake_fetch.h"

extern long long test_wall; extern int test_toasts, test_popups, test_toast_rc, test_popup_rc; extern char test_title[96], test_body[200], test_popup[300], test_opened[200];
#define EQ(a, b) do { if (strcmp((a), (b))) { fprintf(stderr, "%s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); abort(); } } while (0)
#define HAS(a, b) do { if (!strstr((a), (b))) { fprintf(stderr, "%s:%d: \"%s\" lacks \"%s\"\n", __FILE__, __LINE__, (a), (b)); abort(); } } while (0)
static const struct desktop_screen *s;
#define START 1797277260LL   // 2026-12-14 19:41 UTC: the recorded warning is a minute old
static double clock_s; static double asked_at[20000]; static int asked_n;
static void pass(double sec) {   // ticks of a tenth of a second; never more than 20 requests a minute to the NWS
    for (int i = 0; i < (int)(sec * 10 + .5); i++) {
        int before = fake_asked; clock_s += .1; test_wall = START + (long long)clock_s;
        desktop_advance(100); assert(!desktop_wait_jobs(5000)); desktop_advance(0);
        for (int k = before; k < fake_asked; k++) asked_at[asked_n++] = clock_s;
        int n = 0; for (int k = asked_n - 1; k >= 0 && clock_s - asked_at[k] < 60; k--) n++;
        if (n > 40) { fprintf(stderr, "%d requests in a minute at %.0f s\n", n, clock_s); abort(); }
    }
}
static void page(int p) { phone_page(p); desktop_advance(0); assert(s->page == p); }
static void type(const char *text) { desktop_event(EV_FW_ADD); assert(desktop_keyboard()); assert(!desktop_keyboard_finish(PHONE_TEXT_OK, text)); desktop_advance(0); }
static int row(const char *what) { for (int i = 0; i < s->row_count; i++) if (strstr(s->rows[i].title, what)) return i; fprintf(stderr, "no row \"%s\"\n", what); abort(); }
static char *messages(int k) {   // tornado.json's first k messages as an /alerts/active answer
    FILE *f = fopen(FB_TESTDATA "/tornado.json", "rb"); static char all[200000]; size_t n = fread(all, 1, sizeof all - 1, f); all[n] = 0; fclose(f);
    char *o = malloc(n + 64); size_t m = (size_t)sprintf(o, "{\"features\":["); int depth = 0, in = 0, got = 0; const char *start = NULL;
    for (const char *p = all + 1; *p && got < k; p++) {
        if (in) { if (*p == '\\') p++; else if (*p == '"') in = 0; continue; }
        if (*p == '"') in = 1; else if (*p == '{') { if (!depth++) start = p; } else if (*p == '}' && !--depth) { if (got++) o[m++] = ','; memcpy(o + m, start, (size_t)(p + 1 - start)); m += (size_t)(p + 1 - start); }
    }
    strcpy(o + m, "]}"); return o;
}

int main(void) {
    test_wall = START;
    desktop_start(); desktop_caps(PH_CAP_EXT | PH_CAP_ROWS | PH_CAP_SHOWN | PH_CAP_TOAST | PH_CAP_LIVE_PAGE | PH_CAP_LIVE_VISIBLE); desktop_phone(1, 1, 1);
    s = desktop_screen(); desktop_advance(0);
    EQ(s->texts[0], "No place yet"); HAS(s->texts[4], "Don't rely on FruitWeather"); assert(!s->ints[1]);
    pass(20); assert(!fake_asked);                                   // no place: nothing is asked

    // a ZIP code, found with no request
    desktop_event(EV_FW_PLACES); desktop_advance(0); assert(s->page == 4); HAS(s->texts[0], "No places yet"); assert(!s->ints[2]);
    type("66612"); assert(s->page == 4 && s->row_count == 1); EQ(s->rows[0].title, "Topeka, KS 66612"); assert(!fake_asked);
    desktop_event(PHONE_EV_ROW(0)); desktop_advance(0); assert(s->page == 0); EQ(s->texts[0], "Topeka, KS 66612");
    pass(15);
    assert(fake_n[FK_POINT] == 1 && fake_n[FK_STATIONS] == 1 && fake_n[FK_OBS] == 1 && fake_n[FK_FORECAST] == 1 && fake_n[FK_HOURLY] == 1 && fake_n[FK_ALERTS] == 1 && !fake_n[FK_OM]);
    EQ(fake_last_alerts, "/alerts/active?zone=KSC177,KSZ039");
    EQ(s->texts[1], "34\xC2\xB0"); EQ(s->texts[2], "Clear"); assert(s->ints[0] == 2);                       // 1°C, a moon
    HAS(s->texts[4], "Feels like 27\xC2\xB0"); HAS(s->texts[4], "Wind W 8 mph"); HAS(s->texts[4], "Humidity 86%");
    EQ(s->texts[7], "Thursday: 46\xC2\xB0 / 26\xC2\xB0, rain 3%"); HAS(s->texts[6], "Observed"); HAS(s->texts[6], "No alerts in effect for Topeka, KS 66612");
    assert(!s->ints[1]);
    // alerts again a minute later, while the game runs with the phone away; the forecast isn't asked again then
    desktop_phone(1, 0, 0); desktop_game(77, "01.002.001"); int fc = fake_n[FK_FORECAST]; pass(61); assert(fake_n[FK_ALERTS] == 2 && fake_n[FK_FORECAST] == fc);
    desktop_phone(1, 1, 1); desktop_advance(0);

    // the forecast: 24 hours with a chart, then 7 days
    page(1); EQ(s->texts[0], "Next 24 Hours"); assert(s->ints[2] == 0 && s->row_count == 24);
    HAS(s->rows[0].title, "Now"); HAS(s->rows[0].title, "31\xC2\xB0"); HAS(s->rows[0].subtitle, "Rain 0%, wind 10 mph"); assert(s->rows[0].icon == 2);
    assert(s->pictures[PIC_CHART].data && s->pictures[PIC_CHART].size == 65536); HAS(s->texts[1], "From the National Weather Service");
    EQ(s->texts[6], "3 AM");
    desktop_event(EV_FW_VIEW); desktop_advance(0); EQ(s->texts[0], "7 Days"); assert(s->ints[2] == 1 && s->row_count == 8);
    EQ(s->rows[0].title, "Overnight   low 27\xC2\xB0"); EQ(s->rows[1].title, "Thursday   46\xC2\xB0 / 26\xC2\xB0"); HAS(s->rows[6].subtitle, "rain");
    desktop_event(EV_FW_UNITS); desktop_advance(0); page(1); EQ(s->rows[1].title, "Thursday   8\xC2\xB0 / -3\xC2\xB0");
    desktop_event(EV_FW_UNITS); desktop_event(EV_FW_VIEW); desktop_advance(0);

    // the radar: times, then pictures, only while its page is up
    assert(!fake_n[FK_CAPS]); page(2); pass(10);
    assert(fake_n[FK_CAPS] == 1 && fake_n[FK_MAP] >= 10 && fake_n[FK_MAP] <= 12); assert(s->ints[2] == 1 && s->pictures[PIC_RADAR].data);
    HAS(s->texts[0], "of"); EQ(s->texts[1], "Region"); EQ(s->texts[2], "Playing");
    const void *before = s->pictures[PIC_RADAR].data; pass(1); assert(s->pictures[PIC_RADAR].data != before);   // (it moves)
    desktop_event(EV_FW_PLAY); desktop_advance(0); EQ(s->texts[2], "Paused"); HAS(s->texts[0], "latest");
    desktop_event(EV_FW_ZOOM); pass(5); EQ(s->texts[1], "Wide"); assert(fake_n[FK_CAPS] == 2);
    int maps = fake_n[FK_MAP]; page(0); pass(130); assert(fake_n[FK_MAP] == maps && fake_n[FK_CAPS] == 2);   // (not on the page: none)

    // a second place, by town: the warning's
    desktop_event(EV_FW_PLACES); desktop_advance(0); type("Edgewater, FL"); assert(s->row_count >= 2);
    EQ(s->rows[0].title, "Edgewater, FL"); EQ(s->rows[s->row_count - 1].title, "Search outside the US");
    fake_alerts = messages(1); int toasts = test_toasts;
    desktop_event(PHONE_EV_ROW(0)); desktop_advance(0); pass(5);
    EQ(fake_last_alerts, "/alerts/active?zone=FLC127,KSZ039");
    assert(test_toasts == toasts + 1); EQ(test_title, "Tornado Warning"); EQ(test_body, "For Edgewater, FL until 3:15 PM.");
    assert(s->ints[1] == 1); HAS(s->texts[5], "Tornado Warning until");
    desktop_event(EV_FW_OPEN_ALERTS); desktop_advance(0); assert(s->page == 3 && s->row_count == 1); EQ(s->rows[0].title, "Tornado Warning");
    HAS(s->rows[0].subtitle, "Brevard"); HAS(s->texts[0], "1 alert for Edgewater, FL");
    desktop_event(PHONE_EV_ROW(0)); desktop_advance(0); assert(s->page == 6); EQ(s->texts[4], "Tornado Warning"); HAS(s->texts[6], "Maytown");
    HAS(s->texts[8], "What to do: Move to an interior room"); HAS(s->texts[9], "NWS Melbourne");
    // its update: quiet; the cancel and expiry: gone
    free(fake_alerts); fake_alerts = messages(3); page(3); pass(61); assert(test_toasts == toasts + 1 && s->row_count == 1);
    free(fake_alerts); fake_alerts = messages(6); pass(61); assert(test_toasts == toasts + 1 && s->row_count == 0); HAS(s->texts[0], "No alerts in effect");
    // a toast that can't be shown becomes a PS5 popup
    free(fake_alerts); fake_alerts = NULL; test_toast_rc = PHONE_TOAST_OFF; desktop_trigger("probetoast"); pass(1); assert(test_popups == 1); HAS(test_popup, "TEST Severe Thunderstorm Warning");
    test_toast_rc = 0;
    // the made-up alert
    desktop_trigger("sample"); pass(1); assert(s->row_count == 1); EQ(s->rows[0].title, "TEST Tornado Warning"); EQ(test_title, "TEST Tornado Warning");
    // no network for 6 minutes: the pages say since when
    fake_down = 1; pass(360); HAS(s->texts[0], "Alerts not checked since"); page(0); HAS(s->texts[6], "Alerts not checked since"); fake_down = 0;
    pass(70); HAS(s->texts[6], "No alerts in effect");

    // abroad: Open-Meteo, and no radar or alerts
    desktop_event(EV_FW_PLACES); desktop_advance(0); EQ(s->rows[0].title, "Edgewater, FL"); EQ(s->rows[1].title, "Topeka, KS 66612");
    type("London"); int geo = fake_n[FK_GEO];
    int k = row("Search outside the US"); desktop_event(PHONE_EV_ROW(k)); pass(3); assert(fake_n[FK_GEO] == geo + 1);
    EQ(s->rows[0].title, "London"); EQ(s->rows[0].subtitle, "England, United Kingdom");
    int alerts = fake_n[FK_ALERTS]; desktop_event(PHONE_EV_ROW(0)); desktop_advance(0); pass(5);
    assert(fake_n[FK_OM] == 1); EQ(s->texts[0], "London"); EQ(s->texts[2], "Mostly Clear"); HAS(s->texts[6], "Open-Meteo.com"); HAS(s->texts[6], "Alerts cover the US only");
    pass(120); assert(fake_n[FK_ALERTS] == alerts);
    page(2); pass(2); HAS(s->texts[0], "Radar covers the US only"); assert(!s->ints[2]);
    page(3); EQ(s->texts[0], "Alerts cover the US only."); assert(!s->row_count);
    // a name only abroad: straight to Open-Meteo
    page(0); desktop_event(EV_FW_PLACES); desktop_advance(0); type("Qqqqzz"); pass(2); assert(fake_n[FK_GEO] == geo + 2);
    // three places saved; removing the first shows the next
    desktop_event(EV_FW_PLACES); desktop_advance(0); assert(s->row_count == 3 && s->ints[2] == 1); EQ(s->texts[1], "London");
    desktop_event(EV_FW_REMOVE); desktop_advance(0); assert(s->row_count == 2); EQ(s->rows[0].title, "Edgewater, FL");
    // settings
    desktop_event(EV_FW_SETTINGS); desktop_advance(0); assert(s->page == 5); EQ(s->texts[0], "Warnings and Watches"); EQ(s->texts[1], "\xC2\xB0" "F, mph");
    desktop_event(EV_FW_LEVEL); desktop_advance(0); EQ(s->texts[0], "Everything"); desktop_event(PHONE_EV_LEFT | EV_FW_LEVEL); desktop_event(PHONE_EV_LEFT | EV_FW_LEVEL); desktop_advance(0); EQ(s->texts[0], "Warnings");
    desktop_event(EV_FW_CLOCK); desktop_advance(0); EQ(s->texts[2], "24-hour");
    desktop_event(EV_FW_LINK_OM); EQ(test_opened, "https://open-meteo.com/");
    // a broken server: the old data stays, a line says why
    page(0); pass(10); EQ(s->texts[2], "Clear"); fake_status = 503; desktop_event(EV_FW_REFRESH); pass(5); EQ(s->texts[2], "Clear"); fake_status = 0;
    desktop_stop(); puts("app: ok"); return 0;
}
