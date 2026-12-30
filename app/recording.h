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

/* A round glass on the place that is set, which stays in its middle while the recording moves under it. What is cut away is faint */
static void draw_lens(void)
{
    static float high[POINTS], low[POINTS];
    uint32_t i, side = ui.shown.cc[CC_SIDE], knob = ui.shown.cc[CC_KNOB];
    int32_t x, y;
    const char *title = name_text(ui.shown.text[T_TITLE]);
    for (i = 0; i < POINTS; i++) {
        high[i] = 120.0f - (motion.curve[i] - 64.0f) * 68.0f / 63.0f;
        low[i] = ui.shown.has_curve[C_BEFORE] ? 120.0f - ((float)ui.shown.curve[C_BEFORE][i] - 64.0f) * 68.0f / 63.0f : high[i];
    }
    line(120.0f - LENS_R, 120.0f, 120.0f + LENS_R, 120.0f, 1.0f, dim(0.24f));
    if (ui.shown.cc[CC_GRID]) {
        float at = 120.0f + ((float)ui.shown.cc[CC_GRID] - 64.0f) * LENS_R / 63.0f;
        for (y = 50; y < 192; y += 8)
            line(at, (float)y, at, (float)(y + 3), 1.4f, dim(0.7f));
    }
    if (ui.shown.has_curve[C_NOW])
        for (x = 5; x <= 235; x++) {
            float at = ((float)x - 5.0f) * (float)(POINTS - 1u) / 230.0f, rest, top, foot;
            int kept = side == SIDE_BOTH || (side == SIDE_AFTER ? x >= 120 : x <= 120);
            uint16_t c = kept ? color() : dim(0.3f);
            i = (uint32_t)at < POINTS - 2u ? (uint32_t)at : POINTS - 2u;
            rest = at - (float)i;
            top = high[i] + (high[i + 1u] - high[i]) * rest;
            foot = low[i] + (low[i + 1u] - low[i]) * rest;
            if (foot - top > 3.0f && x % 3 == 0)
                line((float)x, top, (float)x, foot, 1.0f, kept ? dim(0.6f) : dim(0.18f));
            if (x < 235) {
                float next = at + (float)(POINTS - 1u) / 230.0f - (float)i, up = high[i] + (high[i + 1u] - high[i]) * next, down = low[i] + (low[i + 1u] - low[i]) * next;
                line((float)x, top, (float)(x + 1), up, 2.4f, c);
                if (foot - top > 1.0f)
                    line((float)x, foot, (float)(x + 1), down, 2.4f, c);
            }
            if (x % 60 == 0)
                input();
        }
    line(120.0f, 46.0f, 120.0f, 194.0f, 2.0f, C_WHITE);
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
    if (knob < NKNOBS && ui.shown.text[T_VALUE + knob][0]) {
        const char *value = name_text(ui.shown.text[T_VALUE + knob]), *unit = ui.shown.text[T_UNIT + knob];
        int32_t w = *unit ? text_w(&FONT_XS, unit) + 4 : 0;
        const felucca_font_t *f = fitting(&FONT_M, value, 130 - w);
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

/* The beats or bars left, and round them how much of it there is. Red, as the phone has it */
static void draw_recording(void)
{
    uint32_t runs = ui.shown.cc[CC_REC] > 1u;
    float loud = fm_clampf((motion.level - 37.0f) / 90.0f, 0.0f, 1.0f);
    const char *count = ui.shown.text[T_COUNT], *title = name_text(ui.shown.text[T_TITLE]);
    round_arc(104.0f, 1.0f, 14.0f, mixed(C_BLACK, C_REC, 0.24f));
    round_arc(104.0f, motion.place, 14.0f, C_REC);
    input();
    if (runs && loud > 0.02f)
        round_arc(66.0f + 24.0f * loud, 1.0f, 2.0f, mixed(C_BLACK, C_REC, 0.3f + 0.7f * loud));
    if (ui.shown.cc[CC_KNOB] < NKNOBS && ui.shown.text[T_VALUE + ui.shown.cc[CC_KNOB]][0]) {
        draw_value(ui.shown.cc[CC_KNOB], 120, 118, 120, &FONT_L, C_WHITE);
        return;
    }
    centred(120, 108 + FONT_XL.h / 2, &FONT_XL, count, runs ? C_WHITE : C_REC);
    centred(120, 164, &FONT_B, title, runs ? C_REC : C_LABEL);
}
