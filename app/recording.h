/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The pictures of a recording: a place in it, and how far it is */
#pragma once

/* ---- a place in a recording */

#define LENS_R 115.0f

static float half_chord(int32_t y)
{
    float up = (float)y - 120.0f;
    return fm_sqrtf(fm_maxf(LENS_R * LENS_R - up * up, 0.0f));
}

static uint16_t lens_color(float x)
{
    uint32_t side = ui.shown.cc[CC_SIDE];
    return side == SIDE_BOTH || (side == SIDE_AFTER ? x >= 120.0f : x <= 120.0f) ? color() : dim(0.3f);
}

/* The wave as one line, its left half and its right half a curve each */
static void lens_line(void)
{
    float y[2u * POINTS], wide = 2.0f * LENS_R / (float)(2u * POINTS - 1u);
    uint32_t i;
    for (i = 0; i < 2u * POINTS; i++)
        y[i] = 120.0f - ((float)ui.shown.curve[i / POINTS][i % POINTS] - 64.0f) * 68.0f / 63.0f;
    for (i = 0; i + 1u < 2u * POINTS; i++) {
        float x = 120.0f - LENS_R + (float)i * wide;
        line(x, y[i], x + wide, y[i + 1u], 1.8f, lens_color(x + wide * 0.5f));
        if (i % 32u == 0)
            input();
    }
}

/* Notes: solid from the highest to the lowest */
static void lens_blocks(void)
{
    int32_t x;
    for (x = 5; x <= 235; x++) {
        uint32_t i = (uint32_t)(x - 5) * POINTS / 231u;
        int32_t top = 120 - ((int32_t)ui.shown.curve[C_NOW][i] - 64) * 68 / 63, foot = 120 - ((int32_t)ui.shown.curve[C_BEFORE][i] - 64) * 68 / 63;
        cv_rect(x, top, 1, foot - top + 1, lens_color((float)x));
    }
}

/* A round glass on the place that is set, which stays in its middle while the recording moves under it. What is cut away is faint */
static void draw_lens(void)
{
    uint32_t knob = turned_knob();
    int32_t x, y;
    const char *title = name_text(ui.shown.text[T_TITLE]);
    line(120.0f - LENS_R, 120.0f, 120.0f + LENS_R, 120.0f, 1.0f, dim(0.24f));
    if (ui.shown.has_curve[C_NOW] && ui.shown.has_curve[C_BEFORE]) {
        if (ui.shown.cc[CC_ZOOM])
            lens_line();
        else
            lens_blocks();
    }
    if (ui.shown.cc[CC_GRID]) {
        float at = 120.0f + ((float)ui.shown.cc[CC_GRID] - 64.0f) * LENS_R / 63.0f;
        for (y = 50; y < 192; y += 8)
            line(at, (float)y, at, (float)(y + 3), 1.4f, C_WHITE);
    }
    line(120.0f, 46.0f, 120.0f, 188.0f, 2.0f, C_WHITE);
    for (y = 0; y < SCREEN; y++) {           /* nothing outside of the glass */
        int32_t half = (int32_t)half_chord(y);
        cv_rect(0, y, 120 - half, 1, C_BLACK);
        cv_rect(120 + half, y, 120 - half, 1, C_BLACK);
    }
    for (y = 0; y < SCREEN; y++) {
        float far = (float)y - 120.0f;
        for (x = 0; x < SCREEN; x++) {
            float across_ = (float)x - 120.0f, d2 = across_ * across_ + far * far;
            if (d2 > (LENS_R - 4.0f) * (LENS_R - 4.0f) && d2 < (LENS_R + 4.0f) * (LENS_R + 4.0f))
                blend(x, y, color(), cover(4.0f, fm_fabsf(fm_sqrtf(d2) - LENS_R)));
        }
    }
    centred(120, 44, fitting(&FONT_B, title, 130), title, color());
    if (knob < NKNOBS) {
        const char *value = name_text(ui.shown.text[T_VALUE + knob]), *unit = ui.shown.text[T_UNIT + knob];
        int32_t w = *unit ? text_w(&FONT_XS, unit) + 4 : 0;
        const felucca_font_t *f = fitting(&FONT_L, value, 144 - w);
        x = cv_text(120 - (text_w(f, value) + w) / 2, 220 - f->h, f, value, C_WHITE);
        if (w)
            cv_text(x + 4, 218 - FONT_XS.h, &FONT_XS, unit, color());
    }
}

/* ---- a recording */

/* the whole circle from the top, clockwise */
static void round_arc(float r, float to, float width, uint16_t c)
{
    int32_t x, y, m = (int32_t)(r + width) + 2;
    float edge = fm_clampf(to, 0.0f, 1.0f) * 2.0f * FM_PI, ex = fm_sinf(edge), ey = -fm_cosf(edge), in = r - width * 0.5f - 1.0f, out = r + width * 0.5f + 1.0f;
    if (to <= 0.0f)
        return;
    for (y = 120 - m; y <= 120 + m; y++)
        for (x = 120 - m; x <= 120 + m; x++) {
            float px = (float)x - 120.0f, py = (float)y - 120.0f, d2 = px * px + py * py;
            int before, right = px >= 0.0f;
            if (d2 < in * in || d2 > out * out)
                continue;
            before = ey * px - ex * py >= 0.0f;                      /* not yet past the end */
            if (to >= 1.0f || (to <= 0.5f ? right && before : right || before))
                blend(x, y, c, cover(width, fm_fabsf(fm_sqrtf(d2) - r)));
        }
}

#define HIT_BAR 9u                           /* the channels a new bar and another beat come in on */
#define HIT_BEAT 10u
#define BEAT_MS 260u                         /* how long a beat can be seen */

/* 1 on the beat, then down to 0; a bar's first one is `*is_bar` */
static float beat_pulse(int *is_bar)
{
    uint32_t bar = motion.at - ui.shown.hit_at[HIT_BAR], beat = motion.at - ui.shown.hit_at[HIT_BEAT], since;
    float left;
    *is_bar = ui.shown.hit[HIT_BAR] && (!ui.shown.hit[HIT_BEAT] || bar <= beat);
    since = *is_bar ? bar : beat;
    if (since >= BEAT_MS || !(ui.shown.hit[HIT_BAR] || ui.shown.hit[HIT_BEAT]))
        return 0.0f;
    left = 1.0f - (float)since / (float)BEAT_MS;
    return left * left;
}

/* a line across the recording's ring, or a dot on it if it is not `tall`; at: 0 .. 1 clockwise from the top */
static void on_ring(float at, float tall, float width, uint16_t c)
{
    float x = fm_sinf(at * 2.0f * FM_PI), y = -fm_cosf(at * 2.0f * FM_PI), in = 104.0f - tall * 0.5f, out = 104.0f + tall * 0.5f;
    line(120.0f + x * in, 120.0f + y * in, 120.0f + x * out, 120.0f + y * out, width, c);
}

#define MOST_BEATS 32u                       /* CC_GRID over this: so many bars more than it */

/* The beats or bars left, and round them how much of it there is. Red, as the phone has it */
static void draw_recording(void)
{
    uint32_t runs = ui.shown.cc[CC_REC] > 1u;
    float loud = fm_clampf((motion.level - 37.0f) / 90.0f, 0.0f, 1.0f);
    const char *count = ui.shown.text[T_COUNT], *title = name_text(ui.shown.text[T_TITLE]);
    uint32_t grid = ui.shown.cc[CC_GRID], parts = grid > MOST_BEATS ? grid - MOST_BEATS : grid, i;
    int is_bar;
    float pulse = beat_pulse(&is_bar);
    int32_t y;
    if (pulse > 0.0f) {                      /* the beat: all inside the ring lights up, a bar's first one twice as bright */
        uint16_t lit = mixed(C_BLACK, C_REC, pulse * (is_bar ? 0.9f : 0.45f));
        for (y = -89; y <= 89; y++) {
            int32_t half = (int32_t)fm_sqrtf((float)(90 * 90 - y * y));
            cv_rect(120 - half, 120 + y, 2 * half, 1, lit);
        }
        round_arc(90.0f, 1.0f, 2.0f, lit);
        motion.moves = 1;                    /* until it is dark again */
    }
    round_arc(104.0f, 1.0f, 14.0f, mixed(C_BLACK, C_REC, 0.24f));
    round_arc(104.0f, motion.place, 14.0f, mixed(C_REC, C_WHITE, 0.4f * pulse));
    for (i = 0; i < parts; i++)              /* cut at each beat, wider where a bar begins */
        on_ring((float)i / (float)parts, 14.0f, grid > MOST_BEATS || i % 4u == 0u ? 4.0f : 1.6f, C_BLACK);
    if (parts)
        on_ring(motion.place, 0.0f, 9.0f + (is_bar ? 13.0f : 8.0f) * pulse, C_WHITE);
    input();
    if (runs && loud > 0.02f)
        round_arc(66.0f + 24.0f * loud, 1.0f, 2.0f, mixed(mixed(C_BLACK, C_REC, 0.3f + 0.7f * loud), C_WHITE, pulse));
    if (turned_knob() < NKNOBS) {
        draw_value(turned_knob(), 120, 118, 120, &FONT_L, C_WHITE);
        return;
    }
    centred(120, 108 + FONT_XL.h / 2, &FONT_XL, count, runs ? C_WHITE : mixed(C_REC, C_WHITE, 2.0f * pulse));
    centred(120, 164, &FONT_B, title, mixed(runs ? C_REC : C_LABEL, C_WHITE, 2.0f * pulse));
}
