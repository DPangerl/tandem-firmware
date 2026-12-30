/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The tuner */
#pragma once

/* the note, and over it how far off it is, 50 cents to either side */
static void draw_tuner(void)
{
    float at = fm_clampf(0.5f + motion.cents / 100.0f, 0.0f, 1.0f);
    int32_t is_on = fm_fabsf(motion.cents) < 3.0f, i;
    uint32_t knob = turned_knob();
    for (i = 0; i <= 20; i++)
        spoke(120.0f, 116.0f, i % 10 ? i % 5 ? 98.0f : 93.0f : 86.0f, 104.0f, (float)i / 20.0f, i % 5 ? 1.2f : 2.0f, dim(i % 5 ? 0.4f : 0.8f));
    if (!motion.note[0]) {                   /* nothing to hear, or no single note */
        centred(120, 112 + FONT_L.h / 2, &FONT_L, "-", dim(0.6f));
    } else {
        if (!is_on)
            arc(120.0f, 116.0f, 80.0f, fm_minf(at, 0.5f), fm_maxf(at, 0.5f), 7.0f, color());
        spoke(120.0f, 116.0f, 72.0f, 106.0f, at, 4.0f, is_on ? C_WHITE : color());
        centred(120, 112 + FONT_XL.h / 2, &FONT_XL, motion.note, is_on ? C_WHITE : color());
    }
    if (knob < NKNOBS) {
        const char *value = name_text(ui.shown.text[T_VALUE + knob]);
        centred(120, 226, fitting(&FONT_L, value, 150), value, C_WHITE);
        centred(120, 238, &FONT_XS, ui.shown.text[T_UNIT + knob], color());
    }
}
