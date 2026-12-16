/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* AutoEQ ParametricEQ/FixedBandEQ text parser, mq_player PEQ formatters,
 * and per-device Bluetooth/wired EQ preset store.
 * AutoEQ parsing conventions adapted from olegantonyan/discfw (GPL-3.0-or-later). */
#ifndef DISKOS_AUTOEQ_H
#define DISKOS_AUTOEQ_H

#include <stddef.h>

#define AUTOEQ_MAX_BANDS 10
#define AUTOEQ_NAME_MAX  48

typedef struct {
    int freq_hz;     /* 20..20000 */
    double gain_db;  /* -12.0..12.0 */
    double q;        /* 0.1..20.0 */
    int is_shelf;    /* 1 if parsed from LSC/HSC (approximated as PK when user opts in) */
} autoeq_band_t;

typedef struct {
    double preamp_db;            /* -12.0..12.0 */
    int count;                   /* active bands kept (0..AUTOEQ_MAX_BANDS) */
    int shelf_count;             /* shelf filters (LSC/HSC) encountered in file */
    int truncated_count;         /* active bands dropped beyond AUTOEQ_MAX_BANDS */
    autoeq_band_t bands[AUTOEQ_MAX_BANDS];
} autoeq_preset_t;

int  autoeq_parse(const char *text, int include_shelves, autoeq_preset_t *out);
int  autoeq_format_peq_json(const autoeq_preset_t *p, char *buf, size_t cap);
int  autoeq_format_band_frame(int pos, const autoeq_band_t *b, char *buf, size_t cap);
int  autoeq_format_master_frame(double preamp_db, char *buf, size_t cap);

int  autoeq_norm_mac(const char *mac, char out[13]);
int  autoeq_map_get(const char *key);
int  autoeq_map_set(const char *key, int preset);
int  autoeq_slot_name_get(int slot_11_20, char *out, size_t cap);
int  autoeq_slot_name_set(int slot_11_20, const char *name);
void autoeq_display_name_from_filename(const char *filename, char *out, size_t cap);

#endif
