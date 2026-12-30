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
    (void)draw_turned(130);
}

/* ---- the level */

/* from -60 dB to full scale, the top 6 dB red, a white mark on the loudest of late */
static void draw_meter(void)
{
    const char *peak = ui.shown.text[T_PEAK];
    float at = fm_clampf((motion.level - 7.0f) / 120.0f, 0.0f, 1.0f), hold = fm_clampf((motion.hold - 7.0f) / 120.0f, 0.0f, 1.0f);
    uint32_t i;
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
    if (ui.shown.cc[CC_KNOB] < NKNOBS && ui.shown.text[T_VALUE + ui.shown.cc[CC_KNOB]][0]) {
        draw_value(ui.shown.cc[CC_KNOB], 120, 116, 120, &FONT_L, C_WHITE);
    } else if (*peak) {
        centred(120, 110 + FONT_L.h / 2, &FONT_L, peak, C_WHITE);
        centred(120, 144, &FONT_XS, "dB", color());
    }
    (void)draw_warnings(EDGE + WIDE);
}
