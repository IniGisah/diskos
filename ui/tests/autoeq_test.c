/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "autoeq.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void test_parse_peaking_and_shelves(void){
    const char *sample =
        "# AutoEQ export\r\n"
        "Preamp: -6.4 dB\r\n"
        "Filter 1: ON LSC Fc 105 Hz Gain 4.5 dB Q 0.70\r\n"
        "Filter 2: ON PK Fc 240 Hz Gain -3.2 dB Q 1.41\r\n"
        "Filter 3: OFF PK Fc 500 Hz Gain 5.0 dB Q 1.00\r\n"
        "Filter 4: ON HSC Fc 10000 Hz Gain -2.0 dB Q 0.71\r\n"
        "Filter 5: ON PEQ Fc 3500 Hz Gain 2.5 dB Q 2.20\r\n";

    autoeq_preset_t p;
    /* Skip shelves mode */
    assert(autoeq_parse(sample, 0, &p) == 0);
    assert(fabs(p.preamp_db - (-6.4)) < 1e-6);
    assert(p.shelf_count == 2);
    assert(p.count == 2);
    assert(p.bands[0].freq_hz == 240 && fabs(p.bands[0].gain_db - (-3.2)) < 1e-6);
    assert(p.bands[1].freq_hz == 3500 && fabs(p.bands[1].q - 2.20) < 1e-6);

    /* Approximate shelves mode */
    assert(autoeq_parse(sample, 1, &p) == 0);
    assert(p.shelf_count == 2);
    assert(p.count == 4);
    assert(p.bands[0].is_shelf == 1 && p.bands[0].freq_hz == 105);
    assert(p.bands[1].is_shelf == 0 && p.bands[1].freq_hz == 240);
    assert(p.bands[2].is_shelf == 1 && p.bands[2].freq_hz == 10000);
}

static void test_clamping_and_cap(void){
    const char *txt =
        "Preamp: -20.0 dB\n"
        "Filter 1: ON PK Fc 10 Hz Gain 18.0 dB Q 0.01\n"
        "Filter 2: ON PK Fc 25000 Hz Gain -15.0 dB Q 40.0\n"
        "Filter 3: ON PK Fc 100 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 4: ON PK Fc 200 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 5: ON PK Fc 300 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 6: ON PK Fc 400 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 7: ON PK Fc 500 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 8: ON PK Fc 600 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 9: ON PK Fc 700 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 10: ON PK Fc 800 Hz Gain 1.0 dB Q 1.0\n"
        "Filter 11: ON PK Fc 900 Hz Gain 1.0 dB Q 1.0\n";
    autoeq_preset_t p;
    assert(autoeq_parse(txt, 0, &p) == 0);
    assert(fabs(p.preamp_db - (-12.0)) < 1e-6);
    assert(p.count == 10);
    assert(p.truncated_count == 1);
    assert(p.bands[0].freq_hz == 20 && fabs(p.bands[0].gain_db - 12.0) < 1e-6 && fabs(p.bands[0].q - 0.1) < 1e-6);
    assert(p.bands[1].freq_hz == 20000 && fabs(p.bands[1].gain_db - (-12.0)) < 1e-6 && fabs(p.bands[1].q - 20.0) < 1e-6);

    assert(autoeq_parse("", 0, &p) == -1);
    assert(autoeq_parse("# empty comment\n", 0, &p) == -1);
}

static void test_formatters(void){
    autoeq_preset_t p = { .preamp_db = -4.5, .count = 1 };
    p.bands[0] = (autoeq_band_t){ .freq_hz = 105, .gain_db = 3.2, .q = 1.41, .is_shelf = 0 };

    char json[1200];
    assert(autoeq_format_peq_json(&p, json, sizeof json) == 0);
    assert(strstr(json, "{\"filterType\":0,\"frequency\":105,\"position\":0,\"gain\":\"3.2\",\"qValue\":\"1.41\"}") != NULL);
    assert(strstr(json, "\"position\":9,\"gain\":\"0.0\",\"qValue\":\"0.70\"") != NULL);

    char frame[200];
    assert(autoeq_format_band_frame(0, &p.bands[0], frame, sizeof frame) == 0);
    assert(strncmp(frame, "0678", 4) == 0);
    unsigned len = 0;
    assert(sscanf(frame + 4, "%4x", &len) == 1);
    assert(len == strlen(frame));

    char mframe[20];
    assert(autoeq_format_master_frame(-4.5, mframe, sizeof mframe) == 0);
    /* -45 = 0xFFD3 */
    assert(strcmp(mframe, "0630000CFFD3") == 0);
}

static void test_map_and_names(void){
    mkdir("/tmp/diskos_cfgtest", 0755);
    unlink("/tmp/diskos_cfgtest/bt_eq.conf");

    char mac[13];
    assert(autoeq_norm_mac("aa:bb:cc:dd:ee:ff", mac) == 0);
    assert(strcmp(mac, "AABBCCDDEEFF") == 0);
    assert(autoeq_norm_mac("bad", mac) == -1);

    assert(autoeq_map_get("WIRED") == -1);
    assert(autoeq_map_set("WIRED", 0) == 0);
    assert(autoeq_map_set("wired_35", 12) == 0);
    assert(autoeq_map_set("WIRED_44", 13) == 0);
    assert(autoeq_map_set("aa:bb:cc:dd:ee:ff", 11) == 0);
    assert(autoeq_map_get("WIRED") == 0);
    assert(autoeq_map_get("WIRED_35") == 12);
    assert(autoeq_map_get("wired_44") == 13);
    assert(autoeq_map_get("AA:BB:CC:DD:EE:FF") == 11);

    char nm[AUTOEQ_NAME_MAX];
    assert(autoeq_slot_name_set(11, "Sennheiser HD 650") == 0);
    assert(autoeq_slot_name_get(11, nm, sizeof nm) == 0);
    assert(strcmp(nm, "Sennheiser HD 650") == 0);
    assert(autoeq_slot_name_set(11, NULL) == 0);
    assert(autoeq_slot_name_get(11, nm, sizeof nm) == -1);

    autoeq_display_name_from_filename("/tmp/sdcard/EQ/Sony WH-1000XM4 ParametricEQ.txt", nm, sizeof nm);
    assert(strcmp(nm, "Sony WH-1000XM4") == 0);
}

static void test_squiglink_and_graphiceq(void){
    /* 1. Realistic >1,200-byte single-line squig.link Wavelet GraphicEQ export with UTF-8 BOM */
    char geq[2560];
    size_t n = 0;
    n += (size_t)snprintf(geq + n, sizeof geq - n, "\xEF\xBB\xBFGraphicEQ:");
    for(int i = 0; i < 127; i++){
        double f = 20.0 * pow(19871.0 / 20.0, (double)i / 126.0);
        double g = -2.0;
        if(f >= 50.0 && f <= 200.0) g = 3.0;
        else if(f >= 3000.0 && f <= 6000.0) g = -4.0;
        n += (size_t)snprintf(geq + n, sizeof geq - n, "%s %.0f %.1f", i ? ";" : "", f, g);
    }
    assert(strlen(geq) > 1200);

    autoeq_preset_t p;
    assert(autoeq_parse(geq, 0, &p) == 0);
    assert(p.count == 10);
    assert(fabs(p.preamp_db - (-3.0)) < 0.05);
    assert(p.bands[0].freq_hz == 32 && fabs(p.bands[0].q - 1.41) < 1e-6);
    assert(p.bands[1].freq_hz == 64 && fabs(p.bands[1].gain_db - 3.0) < 0.1);
    assert(p.bands[2].freq_hz == 125 && fabs(p.bands[2].gain_db - 3.0) < 0.1);
    assert(p.bands[7].freq_hz == 4000 && fabs(p.bands[7].gain_db - (-4.0)) < 0.1);

    /* Negative-only GraphicEQ curve should leave preamp at 0.0 */
    const char *geq_neg = "GraphicEQ: 20 -3.0; 100 -1.5; 1000 -2.0; 10000 -4.0\n";
    assert(autoeq_parse(geq_neg, 0, &p) == 0);
    assert(p.count == 10);
    assert(fabs(p.preamp_db - 0.0) < 1e-6);

    /* 2. Real squig.link Parametric EQ export with UTF-8 BOM + CRLF + LSQ/HSQ */
    const char *squig_peq =
        "\xEF\xBB\xBFPreamp: -4.4 dB\r\n"
        "Filter 1: ON PK Fc 20 Hz Gain 4.2 dB Q 0.700\r\n"
        "Filter 2: ON LSQ Fc 105 Hz Gain 2.5 dB Q 0.707\r\n"
        "Filter 3: ON HSQ Fc 8000 Hz Gain -1.5 dB Q 0.707\r\n";
    assert(autoeq_parse(squig_peq, 0, &p) == 0);
    assert(fabs(p.preamp_db - (-4.4)) < 1e-6);
    assert(p.count == 1 && p.shelf_count == 2);
    assert(p.bands[0].freq_hz == 20 && fabs(p.bands[0].gain_db - 4.2) < 1e-6);

    /* 3. Quirks: comma decimals, kHz units, omitted ON, Fc:/Gain=/Q=, inline #, CR-only, new aliases */
    const char *quirks =
        "Preamp: -4,5 dB # headroom\r"
        "Filter 1: PK Fc 1.5 kHz Gain -3,2 dB Q 1,41 # bell without ON\r"
        "Filter 2: ON BELL Fc: 2.5kHz Gain=2.0 Q=2.0\r"
        "Filter 3: ON LSF Fc 80 Hz Gain 3.0 dB Q 0.71\r";
    assert(autoeq_parse(quirks, 0, &p) == 0);
    assert(fabs(p.preamp_db - (-4.5)) < 1e-6);
    assert(p.count == 2 && p.shelf_count == 1);
    assert(p.bands[0].freq_hz == 1500 && fabs(p.bands[0].gain_db - (-3.2)) < 1e-6 && fabs(p.bands[0].q - 1.41) < 1e-6);
    assert(p.bands[1].freq_hz == 2500 && fabs(p.bands[1].gain_db - 2.0) < 1e-6 && fabs(p.bands[1].q - 2.0) < 1e-6);

    char nm[AUTOEQ_NAME_MAX];
    autoeq_display_name_from_filename("/tmp/sdcard/EQ/Moondrop_Chu_2_GraphicEQ.txt", nm, sizeof nm);
    assert(strcmp(nm, "Moondrop_Chu_2") == 0);

    /* 4. Exact user squig.link export: 7 ON PK bands + 3 OFF PK bands with Fc 0 / Q 0.000 and CRLF */
    const char *user_squig =
        "Preamp: -6.8 dB\r\n"
        "Filter 1: ON PK Fc 95 Hz Gain 2.6 dB Q 0.500\r\n"
        "Filter 2: ON PK Fc 800 Hz Gain -0.5 dB Q 1.000\r\n"
        "Filter 3: ON PK Fc 2000 Hz Gain 1.3 dB Q 2.000\r\n"
        "Filter 4: ON PK Fc 4300 Hz Gain 5.1 dB Q 2.000\r\n"
        "Filter 5: ON PK Fc 4700 Hz Gain -3.1 dB Q 0.700\r\n"
        "Filter 6: ON PK Fc 5900 Hz Gain -5.1 dB Q 1.700\r\n"
        "Filter 7: ON PK Fc 9600 Hz Gain 8.6 dB Q 2.000\r\n"
        "Filter 8: OFF PK Fc 0 Hz Gain 0.0 dB Q 0.000\r\n"
        "Filter 9: OFF PK Fc 0 Hz Gain 0.0 dB Q 0.000\r\n"
        "Filter 10: OFF PK Fc 0 Hz Gain 0.0 dB Q 0.000\r\n";
    assert(autoeq_parse(user_squig, 0, &p) == 0);
    assert(fabs(p.preamp_db - (-6.8)) < 1e-6);
    assert(p.count == 7 && p.shelf_count == 0);
    assert(p.bands[0].freq_hz == 95 && fabs(p.bands[0].gain_db - 2.6) < 1e-6 && fabs(p.bands[0].q - 0.5) < 1e-6);
    assert(p.bands[6].freq_hz == 9600 && fabs(p.bands[6].gain_db - 8.6) < 1e-6 && fabs(p.bands[6].q - 2.0) < 1e-6);

    char frame[200];
    for(int i = 0; i < p.count; i++){
        assert(autoeq_format_band_frame(i, &p.bands[i], frame, sizeof frame) == 0);
        assert(strncmp(frame, "0678", 4) == 0);
        unsigned len = 0;
        assert(sscanf(frame + 4, "%4x", &len) == 1);
        assert(len == strlen(frame));
    }
    char mframe[20];
    assert(autoeq_format_master_frame(p.preamp_db, mframe, sizeof mframe) == 0);
    assert(strcmp(mframe, "0630000CFFBC") == 0);
}

int main(void){
    test_parse_peaking_and_shelves();
    test_clamping_and_cap();
    test_formatters();
    test_map_and_names();
    test_squiglink_and_graphiceq();
    puts("autoeq_test: all assertions passed");
    return 0;
}
