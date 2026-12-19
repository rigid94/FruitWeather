# make            build/fruitweather.elf (needs FruitBasket running on the console)
# make release    build/install-fruitweather.elf, the installer
# make test       the PC tests (no network, no console): readers and alert rules, radar and chart, the whole app
# make live       a PC check against the real servers: one request to each, through the app's own TLS
# make check      slug, version, icon and app.json, before a release
# make places / map / font   rewrite the generated tables (tools/: the Census files and a font are needed)
# On Windows: sh wsl-build.sh <targets> in WSL. The app goes to the console only with the game closed.
APP := fruitweather
NET_SRCS := net/conn.c net/http.c net/rng.c
APP_SRCS := fetch.c gz.c radar.c chart.c bc7.c $(NET_SRCS)
# two workers: the radar's pictures never wait behind an alert check; the Radar tab (page 2) is the live page
APP_CFLAGS := -Wno-unreachable-code-generic-assoc -Inet -Ivendor/bearssl/inc -DPHONE_JOB_WORKERS=2 -DPHONE_JOB_STACK_BYTES=524288 -DPHONE_LIVE_PAGE=2
APP_LIBS := build/libbearssl.a -lSceNet -lSceRandom
# FruitBasket's source (its SDK builds the app): the official v0.3.4 clone next to this folder, or FRUITBASKET=
FRUITBASKET ?= ../fruitbasket-v0.3.4-official
ifeq ($(wildcard $(FRUITBASKET)/sdk/app.mk),)
$(error FruitBasket not found at $(FRUITBASKET): git clone --branch v0.3.4 https://github.com/hadobedo/FruitBasket, or set FRUITBASKET=)
endif
export FRUITBASKET
APP_TEST := test-pc
include $(FRUITBASKET)/sdk/app.mk
$(LAYOUT_OUTPUTS): art.py icon.png

HDRS := json.h weather.h nws.h openmeteo.h alerts.h places.h radar.h chart.h bc7.h fetch.h net/net.h net/trust_anchors.h places_gen.h zips_gen.h map_gen.h font_gen.h
$(B)/$(APP).elf: $(B)/libbearssl.a $(HDRS)

# ---- BearSSL (vendor/bearssl, MIT): one static library for the console, one for the PC
BR_SRCS := $(wildcard vendor/bearssl/src/*.c vendor/bearssl/src/*/*.c)
BR_FLAGS := -O2 -w -Ivendor/bearssl/inc -Ivendor/bearssl/src
vpath %.c $(sort $(dir $(BR_SRCS)))
BR_OBJS := $(patsubst %.c,$(B)/br/%.o,$(notdir $(BR_SRCS)))
$(B)/br/%.o: %.c
	@mkdir -p $(B)/br
	@$(CC) -target x86_64-sie-ps5 $(BR_FLAGS) -c -o $@ $<
$(B)/libbearssl.a: $(BR_OBJS)
	@rm -f $@
	@llvm-ar rcs $@ $(BR_OBJS)

# ---- PC builds
HB := $(B)/host
HOSTCC ?= cc
SAN ?= -fsanitize=address,undefined -fno-omit-frame-pointer
HOST_CFLAGS := -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-format-truncation -D_GNU_SOURCE -I. -Inet -Itests -Ivendor/bearssl/inc -DFB_TESTDATA='"$(CURDIR)/testdata"'
HBR_OBJS := $(patsubst %.c,$(HB)/br/%.o,$(notdir $(BR_SRCS)))
$(HB)/br/%.o: %.c
	@mkdir -p $(HB)/br
	@$(HOSTCC) $(BR_FLAGS) -c -o $@ $<
$(HB)/libbearssl.a: $(HBR_OBJS)
	@rm -f $@
	@ar rcs $@ $(HBR_OBJS)

$(HB)/test_parts: tests/test_parts.c $(HDRS)
	@mkdir -p $(HB)
	$(HOSTCC) $(HOST_CFLAGS) $(SAN) -o $@ tests/test_parts.c -lm
$(HB)/test_radar: tests/test_radar.c radar.c chart.c bc7.c gz.c $(HDRS)
	@mkdir -p $(HB)
	$(HOSTCC) $(HOST_CFLAGS) -O2 $(SAN) -o $@ tests/test_radar.c radar.c chart.c bc7.c gz.c -lm
# the whole app on FruitBasket's desktop phone, with a fake fetch (no network)
PHONE_FLAGS := -DFB_TEST -I$(RT) -I$(B) -I$(DESKTOP) -DPHONE_JOB_WORKERS=2 -DPHONE_LIVE_PAGE=2
$(HB)/test_app: tests/test_app.c tests/fake_fetch.c app.c radar.c chart.c bc7.c gz.c $(HDRS) $(LAYOUT_OUTPUTS)
	@mkdir -p $(HB)/run
	$(HOSTCC) $(HOST_CFLAGS) $(SAN) $(PHONE_FLAGS) -o $@ $(DESKTOP)/phone.c app.c radar.c chart.c bc7.c gz.c tests/fake_fetch.c tests/test_app.c -lm -pthread
test-pc: $(HB)/test_parts $(HB)/test_radar $(HB)/test_app
	$(HB)/test_parts
	cd $(HB) && ./test_radar
	cd $(HB)/run && rm -f *.log && ../test_app
	@echo "all tests passed"

$(HB)/live: tests/live.c fetch.c gz.c radar.c $(NET_SRCS) $(HDRS) $(HB)/libbearssl.a
	$(HOSTCC) $(HOST_CFLAGS) -o $@ tests/live.c fetch.c gz.c radar.c $(NET_SRCS) $(HB)/libbearssl.a -lm -lpthread
live: $(HB)/live
	$(HB)/live

places:
	python3 tools/make_places.py
map:
	python3 tools/make_map.py
font:
	python3 tools/make_font.py /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
ta:
	sh tools/mkta.sh

.PHONY: test-pc live places map font ta
