// fake_fetch.h - the PC test's stand-in for fetch.c: the four servers answer with the recorded answers in testdata/.
#pragma once
extern int fake_asked, fake_n[10];   // requests so far: all; by kind (FK_*)
enum { FK_POINT, FK_STATIONS, FK_OBS, FK_FORECAST, FK_HOURLY, FK_ALERTS, FK_OM, FK_GEO, FK_CAPS, FK_MAP };
extern char fake_last[800], fake_last_alerts[200];
extern int fake_status;          // not 0: every request is answered with this HTTP status
extern int fake_down;            // 1: every request fails (no network)
extern char *fake_alerts;        // what /alerts/active answers (NULL: no alerts)
