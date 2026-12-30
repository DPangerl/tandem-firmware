/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The tuner and the level */
#pragma once

/* ---- tuning */

/* the note, and over it how far off it is, 50 cents to either side */
static void draw_tuner(void)
{
    static const land_t WAVE = {EDGE, EDGE + WIDE, 134, 62, 4.2f, 5.0f, ROWS};
    float at = fm_clampf(0.5f + motion.cents / 100.0f, 0.0f, 1.0f);
    int32_t is_on = fm_fabsf(motion.cents) < 3.0f, i;
    uint32_t knob = turned_knob();
    if (!motion.note[0]) {
        draw_land(&WAVE);
        draw_foot();
        return;
    }
    for (i = 0; i <= 20; i++)
        spoke(120.0f, 116.0f, i % 10 ? i % 5 ? 98.0f : 93.0f : 86.0f, 104.0f, (float)i / 20.0f, i % 5 ? 1.2f : 2.0f, dim(i % 5 ? 0.4f : 0.8f));
    if (!is_on)
        arc(120.0f, 116.0f, 80.0f, fm_minf(at, 0.5f), fm_maxf(at, 0.5f), 7.0f, color());
    spoke(120.0f, 116.0f, 72.0f, 106.0f, at, 4.0f, is_on ? C_WHITE : color());
    centred(120, 112 + FONT_XL.h / 2, &FONT_XL, motion.note, is_on ? C_WHITE : color());
    if (knob < NKNOBS) {
        const char *value = name_text(ui.shown.text[T_VALUE + knob]);
        centred(120, 226, fitting(&FONT_L, value, 150), value, C_WHITE);
        centred(120, 238, &FONT_XS, ui.shown.text[T_UNIT + knob], color());
    }
}

/* ---- the level */

#define SIDES_R 44.0f

/* the sides against each other: upright both the same, lying they cancel out, leaning to the louder one */
static void draw_sides(void)
{
    uint32_t i;
    float x0 = 0.0f, y0 = 0.0f;
    line(120.0f - SIDES_R, 116.0f - SIDES_R, 120.0f + SIDES_R, 116.0f + SIDES_R, 1.0f, dim(0.28f));
    line(120.0f - SIDES_R, 116.0f + SIDES_R, 120.0f + SIDES_R, 116.0f - SIDES_R, 1.0f, dim(0.28f));
    cv_text(120 - (int32_t)SIDES_R - 10, 116 - (int32_t)SIDES_R - 14, &FONT_XS, "L", dim(0.75f));
    cv_text(120 + (int32_t)SIDES_R + 3, 116 - (int32_t)SIDES_R - 14, &FONT_XS, "R", dim(0.75f));
    for (i = 0; i < POINTS; i++) {
        float x = 120.0f + ((float)motion.pair[C_NOW][i] - 64.0f) * SIDES_R / 63.0f, y = 116.0f - ((float)motion.pair[C_BEFORE][i] - 64.0f) * SIDES_R / 63.0f;
        if (i)
            line(x0, y0, x, y, 1.6f, color());
        x0 = x;
        y0 = y;
    }
}

/* from -60 dB to full scale, the top 6 dB red, a white mark on the loudest of late */
static void draw_meter(void)
{
    const char *peak = ui.shown.text[T_PEAK];
    float at = fm_clampf((motion.level - 7.0f) / 120.0f, 0.0f, 1.0f), hold = fm_clampf((motion.hold - 7.0f) / 120.0f, 0.0f, 1.0f);
    uint32_t i, knob = turned_knob();
    arc(120.0f, 116.0f, 96.0f, 0.0f, 0.895f, 16.0f, dim(0.22f));
    arc(120.0f, 116.0f, 96.0f, 0.905f, 1.0f, 16.0f, mixed(C_BLACK, C_REC, 0.35f));
    if (at > 0.004f)
        arc(120.0f, 116.0f, 96.0f, 0.0f, fm_minf(at, 0.895f), 16.0f, color());
    if (at > 0.905f)
        arc(120.0f, 116.0f, 96.0f, 0.905f, at, 16.0f, C_REC);
    input();
    for (i = 0; i <= 5u; i++)
        spoke(120.0f, 116.0f, 78.0f, 84.0f, (float)i / 5.0f, 1.4f, dim(0.7f));
    if (hold > 0.004f)
        spoke(120.0f, 116.0f, 87.0f, 105.0f, hold, 3.0f, C_WHITE);
    if (ui.shown.has_curve[C_NOW] && ui.shown.has_curve[C_BEFORE]) {
        draw_sides();
        if (knob < NKNOBS)
            draw_value(knob, 120, 206, 110, &FONT_L, C_WHITE);
        else if (*peak)
            centred(120, 206 + FONT_M.h / 2, &FONT_M, peak, C_WHITE);
    } else if (knob < NKNOBS) {
        const char *value = name_text(ui.shown.text[T_VALUE + knob]);
        const felucca_font_t *f = largest(value, 160);
        centred(120, 114 + f->h / 2, f, value, C_WHITE);
        centred(120, 164, &FONT_M, ui.shown.text[T_UNIT + knob], color());
    } else if (*peak) {
        centred(120, 110 + FONT_L.h / 2, &FONT_L, peak, C_WHITE);
        centred(120, 144, &FONT_XS, "dB", color());
    }
    (void)draw_warnings(EDGE + WIDE);
}
