/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What several pictures share: the texts, the battery, and the sound as a landscape or as its loudness */
#pragma once

/* ---- text */

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

/* a name, in capitals as on the phone */
static const char *name_text(const char *s)
{
    static char t[TEXT_MAX + 1u];
    uint32_t i;
    for (i = 0; i < TEXT_MAX && s[i]; i++)
        t[i] = upper(s[i]);
    t[i] = 0;
    return t;
}

/* the first of the large, the middle and the small letters that has room for it */
static const felucca_font_t *fitting(const felucca_font_t *f, const char *s, int32_t w)
{
    static const felucca_font_t *const SMALLER[] = {&FONT_M, &FONT_B, &FONT_XS};
    uint32_t i;
    for (i = 0; i < 3u && text_w(f, s) > w; i++)
        if (SMALLER[i]->h < f->h)
            f = SMALLER[i];
    return f;
}

/* the knob a hand is on that has a value, or NKNOBS */
static uint32_t turned_knob(void)
{
    uint32_t knob = ui.shown.cc[CC_KNOB];
    return knob < NKNOBS && ui.shown.text[T_VALUE + knob][0] ? knob : NKNOBS;
}

/* in the middle of x, its letters standing on `foot` */
static void centred(int32_t x, int32_t foot, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x - text_w(f, s) / 2, foot - f->h, f, s, c);
}

/* three blocks in a frame, red when the last one is gone */
static void draw_battery(int32_t x, int32_t y)
{
    uint16_t c = ui.battery ? C_LABEL : C_REC;
    cv_rect(x, y, 15, 9, c);
    cv_rect(x + 1, y + 1, 13, 7, C_BLACK);
    cv_rect(x + 15, y + 3, 2, 3, c);
    if (ui.battery)
        cv_rect(x + 2, y + 2, 3, 5, c);
}

/* the patch and the tempo, and the battery once it is low */
static void draw_top(void)
{
    const char *title = name_text(ui.shown.text[T_TITLE]), *tempo = ui.shown.text[T_TEMPO];
    int32_t right = EDGE + WIDE;
    if (*tempo) {
        right -= text_w(&FONT_B, tempo);
        cv_text(right, 6, &FONT_B, tempo, C_LABEL);
        right -= 8;
    }
    if (ui.battery == 0 || ui.battery == 1) {
        right -= 17;
        draw_battery(right, 10);
        right -= 8;
    }
    cv_text(EDGE, 6, fitting(&FONT_B, title, right - EDGE), title, color());
}

/* ---- the sound */

#define GHOST mixed(C_BLACK, C_WHITE, 0.6f)

/* How it was lies behind how it is, as a wavetable does on the phone, and moves away. The front line stands on `base` for a
 * spectrum and swings around it for a wave, `tall` high; `rows` of them, each `skew` further right and `rise` further up */
typedef struct {
    float left, right, base, tall, skew, rise;
    uint32_t rows;
} land_t;

static float land_y(const land_t *land, float point, float depth)
{
    float small = 1.0f - 0.35f * depth / (float)land->rows, up = rest_point() ? (point - 64.0f) / 63.0f : point / 127.0f;
    return land->base - depth * land->rise - up * land->tall * small;
}

static void draw_land(const land_t *land)
{
    static float y[2][POINTS];
    float wide = land->right - land->left - land->skew * (float)land->rows, part = fm_minf((float)(motion.at - motion.row_at) / (float)ROW_MS, 1.0f);
    uint32_t i, k, on = 0;
    nearest_clear();
    for (i = 0; i < POINTS; i++)
        y[0][i] = land_y(land, motion.curve[i], 0.0f);
    across(y[0], POINTS, land->left, land->left + wide, 2.6f, color(), 1);
    for (k = 0; k < land->rows; k++) {
        float near = k ? (float)(k - 1u) + part : 0.0f, depth = (float)k + part, far = depth / (float)land->rows, x0 = land->left + depth * land->skew;
        uint16_t c = dim(0.62f * (1.0f - far) + 0.05f);
        on ^= 1u;
        for (i = 0; i < POINTS; i++)
            y[on][i] = land_y(land, (float)motion.row[k][i], depth);
        for (i = 0; i < POINTS; i += 7u) {
            float along = wide * (float)i / (float)(POINTS - 1u);
            behind(land->left + near * land->skew + along, y[on ^ 1u][i], x0 + along, y[on][i], mixed(C_BLACK, c, 0.55f));
        }
        across(y[on], POINTS, x0, x0 + wide, 1.2f, c, 1);
        if (k % 5u == 4u)
            input();
    }
    if (ui.shown.has_curve[C_BEFORE]) {
        for (i = 0; i < POINTS; i++)
            y[0][i] = land_y(land, (float)ui.shown.curve[C_BEFORE][i], 0.0f);
        nearest_clear();
        across(y[0], POINTS, land->left, land->left + wide, 1.3f, GHOST, 0);
        for (i = 0; i < POINTS; i++)
            y[0][i] = land_y(land, motion.curve[i], 0.0f);
        across(y[0], POINTS, land->left, land->left + wide, 2.6f, color(), 0);
    }
}

#define PICTURE_Y 12
#define PICTURE_FOOT 176

static void mark(float x, const char *s)
{
    line(x, PICTURE_FOOT - 6, x, PICTURE_FOOT, 1.0f, dim(0.6f));
    centred((int32_t)x, PICTURE_FOOT + 15, &FONT_XS, s, dim(0.6f));
}

#define TALL 74.0f

/* the last 4 seconds, as loud above the middle as below it, moving to the left. Before the effect: the thin line */
static void draw_loudness(void)
{
    const float left = EDGE, right = 226, middle = (PICTURE_Y + PICTURE_FOOT) / 2, step = (right - left) / (float)(POINTS - 1u);
    float on = fm_minf((float)(motion.at - motion.pair_at) / STEP_MS, 1.0f), last = (float)motion.pair[C_NOW][POINTS - 1u] / 127.0f, pulse = wave_of(motion.at, 700);
    const uint8_t *now = motion.pair[C_NOW];
    int32_t x;
    line(left, PICTURE_FOOT, right, PICTURE_FOOT, 1.0f, dim(0.45f));
    mark(left + (right - left) * 0.25f, "3 s");
    mark(left + (right - left) * 0.5f, "2");
    mark(left + (right - left) * 0.75f, "1");
    for (x = (int32_t)left; x < (int32_t)right; x += 2) {
        float at = fm_clampf(((float)x - left) / step + on - 1.0f, 0.0f, (float)(POINTS - 1u)), high, age = ((float)x - left) / (right - left);
        uint32_t i = (uint32_t)at < POINTS - 2u ? (uint32_t)at : POINTS - 2u;
        high = ((float)now[i] + (float)(now[i + 1u] - now[i]) * (at - (float)i)) * TALL / 127.0f + 0.6f;
        line((float)x, middle - high, (float)x, middle + high, 1.0f, dim(0.25f + 0.75f * age * age));
    }
    if (ui.shown.has_curve[C_BEFORE])
        for (x = -1; x <= 1; x += 2) {
            static float y[POINTS];
            uint32_t i;
            for (i = 0; i < POINTS; i++)
                y[i] = middle + (float)x * ((float)motion.pair[C_BEFORE][i] * TALL / 127.0f + 0.6f);
            nearest_clear();
            across(y, POINTS, left + (1.0f - on) * step, right + (1.0f - on) * step, 1.3f, GHOST, 0);
        }
    line(right, PICTURE_Y + 6, right, PICTURE_FOOT - 6, 1.0f, dim(0.6f));
    for (x = -1; x <= 1; x += 2) {
        float y = middle + (float)x * (last * TALL + 0.6f);
        line(right, y, right, y, 5.0f + 2.0f * pulse * last, C_WHITE);
    }
}
