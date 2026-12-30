/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The pictures of the knobs and of what is heard */
#pragma once

/* ---- the knobs */

/* as the phone draws it: a ring filled as far as it is turned, or a piece for each option and the one it is filled */
static void draw_ring(uint32_t i, float cx, float cy, float r, float width)
{
    uint32_t kind = ui.shown.cc[CC_KIND + i], k;
    uint16_t faint = dim(0.24f);
    float at = motion.dial[i];
    if (kind > KIND_BIPOLAR) {
        uint32_t options = kind - 1u, chosen = (uint32_t)(at * (float)(options - 1u) + 0.5f);
        float piece = 1.0f / (float)options;
        for (k = 0; k < options; k++)
            arc(cx, cy, r, (float)k * piece + 0.008f, (float)(k + 1u) * piece - 0.008f, width, k == chosen ? color() : faint);
        return;
    }
    arc(cx, cy, r, 0.0f, 1.0f, width, faint);
    if (kind == KIND_BIPOLAR) {
        if (fm_fabsf(at - 0.5f) > 0.004f)
            arc(cx, cy, r, fm_minf(at, 0.5f), fm_maxf(at, 0.5f), width, color());
        spoke(cx, cy, r - width * 0.5f - 1.0f, r + width * 0.5f + 1.0f, 0.5f, 2.0f, fm_fabsf(at - 0.5f) > 0.004f ? C_BLACK : color());
    } else if (at > 0.004f) {
        arc(cx, cy, r, 0.0f, at, width, color());
    }
}

/* a number, its unit under it */
static void draw_value(uint32_t i, int32_t x, int32_t y, int32_t w, const felucca_font_t *f, uint16_t c)
{
    const char *unit = ui.shown.text[T_UNIT + i], *value = name_text(ui.shown.text[T_VALUE + i]);
    f = fitting(f, value, w);
    centred(x, y + f->h / 2 - (*unit ? 5 : 0), f, value, c);
    if (*unit)
        centred(x, y + f->h / 2 + 8, &FONT_XS, unit, color());
}

/* Four large rings, two above two, each with what it is in its opening. The sound goes round them as loud as it is */
static void draw_knobs(void)
{
    static const land_t LAND = {EDGE, EDGE + WIDE, 150, 62, 4.6f, 5.0f, ROWS};
    float loud = fm_clampf((motion.level - 37.0f) / 90.0f, 0.0f, 1.0f);
    uint32_t i, any = 0;
    draw_top();
    for (i = 0; i < NKNOBS; i++)
        any |= ui.shown.text[T_VALUE + i][0];
    if (!any) {
        draw_land(&LAND);
        return;
    }
    for (i = 0; i < NKNOBS; i++) {
        int32_t x = i & 1u ? 178 : 62, y = i & 2u ? 184 : 76;
        uint32_t held = ui.shown.cc[CC_KNOB] == i;
        const char *name;
        if (!ui.shown.text[T_VALUE + i][0])
            continue;
        if (ui.shown.cc[CC_KIND + i]) {
            draw_ring(i, (float)x, (float)y, 37.0f, held ? 11.0f : 9.0f);
            if (loud > 0.02f)
                arc((float)x, (float)y, 46.0f, 0.5f - loud * 0.5f, 0.5f + loud * 0.5f, 1.6f, dim(0.3f + 0.7f * loud));
        }
        draw_value(i, x, y, 56, &FONT_M, C_WHITE);
        name = name_text(ui.shown.text[T_NAME + i]);
        centred(x, y + 50, fitting(&FONT_B, name, 100), name, color());
        input();
    }
}

/* ---- the output */

/* the knob a hand is on, at the foot, its value `w` wide at most; 0 if there is none */
static int draw_turned(int32_t w)
{
    uint32_t knob = ui.shown.cc[CC_KNOB];
    const char *value;
    const felucca_font_t *f;
    if (knob >= NKNOBS || !ui.shown.text[T_VALUE + knob][0])
        return 0;
    value = name_text(ui.shown.text[T_VALUE + knob]);
    f = fitting(&FONT_L, value, w);
    if (ui.shown.cc[CC_KIND + knob])
        draw_ring(knob, 26.0f, 218.0f, 16.0f, 6.0f);
    cv_text(cv_text(54, 232 - f->h, f, value, C_WHITE) + 6, 230 - FONT_B.h, &FONT_B, ui.shown.text[T_UNIT + knob], color());
    return 1;
}

/* only what is wrong */
static int32_t draw_warnings(int32_t right)
{
    static const char *const WARNING[NWARN] = {"OVER", "PHASE", "SUB"};
    float pulse = 0.55f + 0.45f * wave_of(motion.at, 500);
    int32_t i, w;
    for (i = 0; i < NWARN; i++)
        if (ui.shown.cc[CC_WARN] >> i & 1) {
            w = text_w(&FONT_B, WARNING[i]) + 12;
            right -= w;
            cv_rect(right, 210, w, 21, mixed(C_BLACK, C_REC, pulse));
            cv_text(right + 6, 212, &FONT_B, WARNING[i], C_WHITE);
            right -= 5;
        }
    return right;
}

static void draw_foot(void)
{
    const char *title;
    int32_t right = draw_warnings(EDGE + WIDE);
    if (draw_turned(right - 54 - 40))
        return;
    title = name_text(ui.shown.text[T_TITLE]);
    cv_text(EDGE, 212, fitting(&FONT_B, title, right - EDGE), title, color());
}

static void draw_output(void)
{
    static const land_t WAVE = {EDGE, EDGE + WIDE, 134, 62, 4.2f, 5.0f, ROWS}, SPECTRUM = {EDGE, EDGE + WIDE, PICTURE_FOOT - 3, 104, 4.0f, 4.3f, ROWS};
    if (view() == VIEW_LOUDNESS) {
        draw_loudness();
    } else {
        draw_land(view() == VIEW_SPECTRUM ? &SPECTRUM : &WAVE);
        if (view() == VIEW_SPECTRUM) {       /* 30 Hz .. 16 kHz, each octave as wide */
            const float wide = SPECTRUM.right - SPECTRUM.left - SPECTRUM.skew * (float)ROWS;
            mark(EDGE + wide * 0.192f, "100");
            mark(EDGE + wide * 0.558f, "1k");
            mark(EDGE + wide * 0.925f, "10k");
        }
    }
    input();
    draw_foot();
}
