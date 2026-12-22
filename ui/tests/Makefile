# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# Off-device host tests for diskOS pure-logic modules (arch#5 harness).
# Native x86-64 build with sanitizers + CFG_* paths pointed at a temp dir. Does NOT touch the
# device build (separate dir, separate Makefile). Run: make -C tests run
CC ?= cc
CFLAGS := -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
TDIR := /tmp/diskos_cfgtest
DEFS := -DCFG_PATH='"$(TDIR)/diskos.conf"' -DCFG_DIR='"$(TDIR)"' \
        -DLEGACY_CONF='"$(TDIR)/nolegacy1"' -DLEGACY_SWIPE='"$(TDIR)/nolegacy2"'

config_test: ../config.c config_test.c ../config.h
	$(CC) $(CFLAGS) $(DEFS) -I.. ../config.c config_test.c -o $@

playstate_test: ../playstate.c playstate_test.c ../playstate.h
	$(CC) $(CFLAGS) -I.. ../playstate.c playstate_test.c -o $@

wifi_test: wifi_test.c ../wifi_logic.h
	$(CC) $(CFLAGS) -I.. wifi_test.c -o $@

bt_test: bt_test.c ../bt_prepare.c ../bt_prepare.h ../bt_codec_observe.c ../bt_codec_observe.h ../bt_tx_logic.h ../bt_rx_logic.h ../bt_avrcp_proto.h
	$(CC) $(CFLAGS) -Ihost_stubs -I.. ../bt_prepare.c ../bt_codec_observe.c bt_test.c -o $@

DBUS_CFLAGS := $(shell pkg-config --cflags dbus-1)
DBUS_LIBS   := $(shell pkg-config --libs dbus-1)

avrcp_test: avrcp_test.c ../bt_avrcp.c ../bt_avrcp.h ../bt_avrcp_proto.h ../../src/avrcp/diskos_avrcpd.c
	$(CC) $(CFLAGS) -DDISKOS_HOST_TEST -Ihost_stubs -I.. $(DBUS_CFLAGS) ../bt_avrcp.c avrcp_test.c $(DBUS_LIBS) -o $@

charger_test: charger_test.c ../charger_i2c.c ../charger_i2c.h
	$(CC) $(CFLAGS) -DCHARGER_CORE_ONLY -I.. ../charger_i2c.c charger_test.c -o $@

autoeq_test: autoeq_test.c ../autoeq.c ../autoeq.h
	$(CC) $(CFLAGS) -DAUTOEQ_MAP_PATH='"$(TDIR)/bt_eq.conf"' -I.. ../autoeq.c autoeq_test.c -lm -o $@

jack_test: jack_test.c ../jack_detect.c ../jack_detect.h
	$(CC) $(CFLAGS) -DJACK_CORE_ONLY -I.. ../jack_detect.c jack_test.c -o $@

usage_test: usage_test.c ../usage_logic.h
	$(CC) $(CFLAGS) -I.. usage_test.c -o $@

wifiscan_test: ../wifiscan.c wifiscan_test.c ../wifiscan.h
	$(CC) $(CFLAGS) -I.. ../wifiscan.c wifiscan_test.c -o $@

v130_test: v130_test.c
	$(CC) $(CFLAGS) v130_test.c -o $@

motion_test: ../motion.c motion_test.c ../motion.h
	$(CC) $(CFLAGS) -ffp-contract=off -I.. ../motion.c motion_test.c -o $@ -lm

thirdparty_apps_test: ../thirdparty_apps.c thirdparty_apps_test.c ../thirdparty_apps.h ../jsmn.h
	$(CC) $(CFLAGS) -DTHIRDPARTY_TEST_PATHS -I.. ../thirdparty_apps.c thirdparty_apps_test.c -o $@

.PHONY: run clean
run: config_test playstate_test wifi_test bt_test avrcp_test charger_test autoeq_test jack_test usage_test wifiscan_test v130_test motion_test thirdparty_apps_test
	./config_test
	@echo "--- playstate ---"
	./playstate_test
	@echo "--- wifi ---"
	./wifi_test
	@echo "--- bt ---"
	./bt_test
	@echo "--- avrcp ---"
	./avrcp_test
	@echo "--- charger ---"
	./charger_test
	@echo "--- autoeq ---"
	./autoeq_test
	@echo "--- jack ---"
	./jack_test
	@echo "--- usage ---"
	./usage_test
	@echo "--- wifiscan ---"
	./wifiscan_test
	@echo "--- v130 ---"
	./v130_test
	@echo "--- motion ---"
	./motion_test
	@echo "--- thirdparty_apps ---"
	./thirdparty_apps_test

clean:
	rm -f config_test playstate_test wifi_test bt_test avrcp_test charger_test autoeq_test jack_test usage_test wifiscan_test v130_test motion_test thirdparty_apps_test
