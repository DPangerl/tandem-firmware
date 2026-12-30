/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The four knobs, while the phone has the grid: rings with their values inside, as the phone draws them */
#pragma once

#define RING 38.0f

static void draw_ring(uint32_t i, float x, float y)
{
    uint32_t dial = ui.shown.cc[CC_DIAL + i], k;
    float at = motion.turned[i], width = 8.0f + 4.0f * motion.grip[i];
    if (dial > 2u) {
        uint32_t options = dial - 1u, chosen = (uint32_t)(at * (float)(options - 1u) + 0.5f);
        for (k = 0; k < options; k++)
            arc(x, y, RING, ((float)k + 0.05f) / (float)options, ((float)k + 0.95f) / (float)options, width, dim(k <= chosen ? 1.0f : 0.25f));
        return;
    }
    arc(x, y, RING, 0.0f, 1.0f, width, dim(0.25f));
    if (dial == 2u) {
        if (fm_fabsf(at - 0.5f) > 0.005f)
            arc(x, y, RING, fm_minf(at, 0.5f), fm_maxf(at, 0.5f), width, color());
        spoke(x, y, RING - width * 0.5f - 1.0f, RING + width * 0.5f + 1.0f, 0.5f, 3.0f, fm_fabsf(at - 0.5f) > 0.005f ? C_BLACK : color());
    } else {
        arc(x, y, RING, 0.0f, fm_maxf(at, 0.012f), width, color());
    }
}

static void draw_knobs(void)
{
    uint32_t i;
    for (i = 0; i < NKNOBS; i++) {
        int32_t x = i & 1u ? 180 : 60, y = i & 2u ? 154 : 47;
        const char *name = name_text(ui.shown.text[T_NAME + i]);
        if (!ui.shown.cc[CC_DIAL + i])
            continue;
        draw_ring(i, (float)x, (float)y);
        centred(x, y + 54, fitting(&FONT_B, name, 116), name, color());
        draw_value(i, x, y, 60, &FONT_M, mixed(color(), C_WHITE, 0.8f * motion.grip[i]));
    }
    draw_stats();
}
