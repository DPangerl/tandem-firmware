/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What several pictures share: the texts and the battery */
#pragma once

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

/* a number, its unit under it */
static void draw_value(uint32_t i, int32_t x, int32_t y, int32_t w, const felucca_font_t *f, uint16_t c)
{
    const char *unit = ui.shown.text[T_UNIT + i], *value = name_text(ui.shown.text[T_VALUE + i]);
    f = fitting(f, value, w);
    centred(x, y + f->h / 2 - (*unit ? 5 : 0), f, value, c);
    if (*unit)
        centred(x, y + f->h / 2 + 8, &FONT_XS, unit, color());
}

/* the line of what is so now, and the battery once it is low */
static void draw_stats(void)
{
    const char *stats = ui.shown.text[T_STATS];
    cv_text(2, 238 - FONT_B.h, fitting(&FONT_B, stats, 200), stats, ui.shown.cc[CC_WARN] ? C_REC : C_WHITE);
    if (ui.battery == 0 || ui.battery == 1)
        draw_battery(220, 224);
}
