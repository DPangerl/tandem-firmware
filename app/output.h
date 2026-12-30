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
        const char *name;
        if (!ui.shown.text[T_VALUE + i][0])
            continue;
        if (ui.shown.cc[CC_KIND + i]) {
            draw_ring(i, (float)x, (float)y, 37.0f, 9.0f);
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

/* the largest letters there are, where they have all of it: digits, signs and A to G */
static const felucca_font_t *largest(const char *s, int32_t w)
{
    const char *c;
    for (c = s; *c; c++)
        if (*c < '#' || *c > 'G')
            return fitting(&FONT_L, s, w);
    return text_w(&FONT_XL, s) <= w ? &FONT_XL : fitting(&FONT_L, s, w);
}

/* The knob a hand is on has all of the screen: how far it is turned, and its value as large as can be */
static void draw_dial(uint32_t knob)
{
    const char *unit = ui.shown.text[T_UNIT + knob], *value = name_text(ui.shown.text[T_VALUE + knob]);
    const felucca_font_t *f = largest(value, 174);
    if (ui.shown.cc[CC_KIND + knob])
        draw_ring(knob, 120.0f, 120.0f, 102.0f, 18.0f);
    centred(120, 118 + f->h / 2, f, value, C_WHITE);
    centred(120, 172, &FONT_M, unit, color());
    value = name_text(ui.shown.text[T_NAME + knob]);
    centred(120, 232, fitting(&FONT_B, value, 130), value, color());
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
    title = name_text(ui.shown.text[T_TITLE]);
    cv_text(EDGE, 212, fitting(&FONT_B, title, right - EDGE), title, color());
}

/* the last hit, half a second of it, as large and as bright as it is loud */
static void draw_hit(void)
{
    const float middle = (PICTURE_Y + PICTURE_FOOT) / 2 + 6;
    static float high[POINTS], low[POINTS];
    float loudest = 0.0f, bright;
    uint32_t i;
    int32_t x;
    line(EDGE, middle, EDGE + WIDE, middle, 1.0f, dim(0.3f));
    for (i = 0; i < POINTS && ui.shown.has_curve[C_NOW] && ui.shown.has_curve[C_BEFORE]; i++) {
        float up = motion.curve[i] - 64.0f, down = 64.0f - (float)ui.shown.curve[C_BEFORE][i];
        loudest = fm_maxf(loudest, fm_maxf(up, down) / 63.0f);
        high[i] = middle - up * 92.0f / 63.0f;
        low[i] = middle + down * 92.0f / 63.0f;
    }
    if (loudest < 0.02f)
        return;
    bright = fm_clampf(0.2f + 0.8f * loudest * loudest, 0.0f, 1.0f);
    for (x = 0; x < WIDE; x += 2) {
        float at = (float)x * (float)(POINTS - 1u) / (float)WIDE, rest, top, foot;
        i = (uint32_t)at;
        rest = at - (float)i;
        top = high[i] + (high[i + 1u] - high[i]) * rest;
        foot = low[i] + (low[i + 1u] - low[i]) * rest;
        line((float)(EDGE + x), top, (float)(EDGE + x), foot, 1.0f, dim(0.7f * bright));
    }
    input();
    nearest_clear();
    across(high, POINTS, EDGE, EDGE + WIDE, 2.4f, dim(bright), 0);
    across(low, POINTS, EDGE, EDGE + WIDE, 2.4f, dim(bright), 0);
}

#define CURVE_TALL 150.0f

static float curve_y(uint8_t point) { return (float)(PICTURE_FOOT - 2) - (float)point * CURVE_TALL / 127.0f; }

/* how loud the note became over its first 2 seconds, and the one before it: the thin line */
static void draw_envelope(void)
{
    static float now[POINTS], before[POINTS];
    float place = motion.place, step = (float)WIDE / (float)(POINTS - 1u), x;
    uint32_t i, last = (uint32_t)(place * (float)(POINTS - 1u));
    line(EDGE, PICTURE_FOOT, EDGE + WIDE, PICTURE_FOOT, 1.0f, dim(0.45f));
    mark(EDGE + WIDE * 0.25f, ".5");
    mark(EDGE + WIDE * 0.5f, "1");
    mark(EDGE + WIDE * 0.75f, "1.5 s");
    for (i = 0; i < POINTS; i++) {
        now[i] = curve_y(ui.shown.has_curve[C_NOW] ? ui.shown.curve[C_NOW][i] : 0u);
        before[i] = curve_y(ui.shown.curve[C_BEFORE][i]);
    }
    nearest_clear();
    if (ui.shown.has_curve[C_NOW] && last > 0u) {
        for (i = 0; i <= last; i++) {
            x = EDGE + (float)i * step;
            line(x, now[i], x, PICTURE_FOOT - 2, 1.0f, dim(0.38f));
        }
        across(now, last + 1u, EDGE, EDGE + (float)last * step, 2.6f, color(), 0);
    }
    if (ui.shown.has_curve[C_BEFORE])
        across(before, POINTS, EDGE, EDGE + WIDE, 1.3f, GHOST, 0);
    if (last > 0u && last < POINTS - 1u) {
        x = EDGE + (float)last * step;
        line(x, now[last], x, now[last], 7.0f, C_WHITE);
    }
}

/* one hit: the thin line came in, the strong one is left of it, and red is what the compressor took */
static void draw_bite(void)
{
    static float after[POINTS], before[POINTS];
    uint32_t i;
    int32_t x;
    line(EDGE, PICTURE_FOOT, EDGE + WIDE, PICTURE_FOOT, 1.0f, dim(0.45f));
    mark(EDGE + WIDE * 0.25f, ".1");
    mark(EDGE + WIDE * 0.5f, ".2");
    mark(EDGE + WIDE * 0.75f, ".3 s");
    if (!ui.shown.has_curve[C_NOW] || !ui.shown.has_curve[C_BEFORE])
        return;
    for (i = 0; i < POINTS; i++) {
        after[i] = curve_y(motion.pair[C_NOW][i]);
        before[i] = curve_y(motion.pair[C_BEFORE][i]);
    }
    for (x = 0; x < WIDE; x += 2) {
        float at = (float)x * (float)(POINTS - 1u) / (float)WIDE, rest, top, mid;
        i = (uint32_t)at;
        rest = at - (float)i;
        top = before[i] + (before[i + 1u] - before[i]) * rest;
        mid = after[i] + (after[i + 1u] - after[i]) * rest;
        if (mid - top > 1.0f)
            line((float)(EDGE + x), top, (float)(EDGE + x), mid, 1.0f, C_REC);
        if (x % 4 == 0 && mid < PICTURE_FOOT - 3)
            line((float)(EDGE + x), fm_maxf(mid, top), (float)(EDGE + x), PICTURE_FOOT - 2, 1.0f, dim(0.3f));
    }
    input();
    nearest_clear();
    across(before, POINTS, EDGE, EDGE + WIDE, 1.3f, GHOST, 0);
    across(after, POINTS, EDGE, EDGE + WIDE, 2.6f, color(), 0);
}

#define GROWL 32                             /* of the 63 points to a side: over it the filter gives way */

/* two cycles of the mix as hard as it goes into the filter: what is over the lines growls */
static void draw_growl(void)
{
    const float middle = (PICTURE_Y + PICTURE_FOOT) / 2 + 4, tall = 80.0f / 63.0f;
    static float y[POINTS];
    int32_t x, side;
    line(EDGE, middle, EDGE + WIDE, middle, 1.0f, dim(0.3f));
    for (side = -1; side <= 1; side += 2)
        for (x = EDGE; x < EDGE + WIDE; x += 8)
            line((float)x, middle + (float)(side * GROWL) * tall, (float)(x + 3), middle + (float)(side * GROWL) * tall, 1.2f, dim(0.75f));
    if (ui.shown.has_curve[C_BEFORE]) {
        for (x = 0; x < (int32_t)POINTS; x++)
            y[x] = middle - ((float)ui.shown.curve[C_BEFORE][x] - 64.0f) * tall;
        nearest_clear();
        across(y, POINTS, EDGE, EDGE + WIDE, 1.3f, GHOST, 0);
    }
    input();
    for (x = 0; x < WIDE; x++) {
        float at = (float)x * (float)(POINTS - 1u) / (float)WIDE, next = at + (float)(POINTS - 1u) / (float)WIDE, a, b;
        uint32_t i = (uint32_t)at, k = (uint32_t)next < POINTS - 2u ? (uint32_t)next : POINTS - 2u;
        int over;
        a = motion.curve[i] + (motion.curve[i + 1u] - motion.curve[i]) * (at - (float)i) - 64.0f;
        b = motion.curve[k] + (motion.curve[k + 1u] - motion.curve[k]) * (next - (float)k) - 64.0f;
        over = fm_fabsf(a) > (float)GROWL;
        if (over && x % 2 == 0)
            line((float)(EDGE + x), middle - (a > 0.0f ? (float)GROWL : -(float)GROWL) * tall, (float)(EDGE + x), middle - a * tall, 1.0f, mixed(C_BLACK, C_REC, 0.7f));
        line((float)(EDGE + x), middle - a * tall, (float)(EDGE + x + 1), middle - b * tall, 2.6f, over ? C_REC : color());
    }
}

#define NVOICES 21u                          /* three oscillators for each of 7 notes, two points of the curve for each */
#define VOICES_FOOT 160.0f

static float voice_x(float point) { return 120.0f + (point - 64.0f) * 110.0f / 63.0f; }

/* The notes that sound, each a dot beside its true pitch, the louder the larger. Behind them goes the way they came: a slide is a line
 * into the middle, drift a thread that wavers */
static void draw_voices(void)
{
    static const struct { int32_t at; const char *words; } MARKS[] = {{-57, "-oct"}, {-30, "-50"}, {30, "+50"}, {57, "+oct"}};
    const float rise = (VOICES_FOOT - 10.0f - (float)PICTURE_Y) / (float)ROWS, part = fm_minf((float)(motion.at - motion.row_at) / (float)ROW_MS, 1.0f);
    uint32_t i, k;
    for (i = 0; i < sizeof MARKS / sizeof *MARKS; i++) {
        float x = voice_x(64.0f + (float)MARKS[i].at);
        line(x, PICTURE_Y + 6, x, PICTURE_FOOT, 1.0f, dim(0.2f));
        centred((int32_t)x, PICTURE_FOOT + 15, &FONT_XS, MARKS[i].words, dim(0.6f));
    }
    line(EDGE, PICTURE_FOOT, EDGE + WIDE, PICTURE_FOOT, 1.0f, dim(0.45f));
    line(120.0f, PICTURE_Y, 120.0f, PICTURE_FOOT, 1.6f, dim(0.6f));
    for (i = 0; i < NVOICES; i++) {
        float x0 = voice_x(motion.curve[2u * i]), y0 = VOICES_FOOT, loud = motion.curve[2u * i + 1u] / 127.0f;
        int is_on = loud > 0.0f;
        for (k = 0; k < ROWS; k++) {
            const uint8_t *was = &motion.row[k][2u * i];
            float x = voice_x((float)was[0]), y = VOICES_FOOT - ((float)k + part) * rise;
            if (is_on && was[1])
                line(x0, y0, x, y, 1.8f, dim(0.8f * (1.0f - (float)k / (float)ROWS)));
            is_on = was[1] != 0u;
            x0 = x;
            y0 = y;
        }
        if (i % 4u == 3u)
            input();
    }
    for (i = 0; i < NVOICES; i++) {
        float x = voice_x(motion.curve[2u * i]), loud = motion.curve[2u * i + 1u] / 127.0f;
        if (loud > 0.0f)
            line(x, VOICES_FOOT, x, VOICES_FOOT, 5.0f + 8.0f * loud, color());
    }
}

#define NGRAINS 21u                          /* three points of the curve for each */

/* Every grain a dot: left and right as it is heard, high as it sounds, the louder the larger. Where the ones before it were
 * goes on glowing for a while. The lines are octaves off how it was recorded */
static void draw_cloud(void)
{
    static const char *const OCTAVES[] = {"-2", "-1", "0", "+1", "+2"};
    const float middle = (PICTURE_Y + PICTURE_FOOT) / 2 + 6, tall = 88.0f / 63.0f, wide = 104.0f / 63.0f;
    uint32_t i, k;
    for (i = 0; i < 5u; i++) {
        float y = middle - ((float)i - 2.0f) * 21.0f * tall;
        line(EDGE + 22, y, EDGE + WIDE, y, 1.0f, dim(i == 2u ? 0.45f : 0.2f));
        cv_text(EDGE, (int32_t)y + 4, &FONT_XS, OCTAVES[i], dim(0.6f));
    }
    for (k = ROWS; k > 0; k--) {
        const uint8_t *was = motion.row[k - 1u];
        float left = 1.0f - (float)k / (float)(ROWS + 1u);
        for (i = 0; i < NGRAINS; i++) {
            float x = 130.0f + ((float)was[3u * i] - 64.0f) * wide, y = middle - ((float)was[3u * i + 1u] - 64.0f) * tall;
            if (was[3u * i + 2u])
                line(x, y, x, y, 2.0f + 5.0f * (float)was[3u * i + 2u] / 127.0f, dim(0.35f * left * left));
        }
        input();
    }
    for (i = 0; i < NGRAINS; i++) {
        float x = 130.0f + (motion.curve[3u * i] - 64.0f) * wide, y = middle - (motion.curve[3u * i + 1u] - 64.0f) * tall, loud = motion.curve[3u * i + 2u] / 127.0f;
        if (loud > 0.0f)
            line(x, y, x, y, 3.0f + 9.0f * loud, dim(0.45f + 0.55f * loud));
    }
}

static void draw_output(void)
{
    static const land_t WAVE = {EDGE, EDGE + WIDE, 134, 62, 4.2f, 5.0f, ROWS}, SPECTRUM = {EDGE, EDGE + WIDE, PICTURE_FOOT - 3, 104, 4.0f, 4.3f, ROWS};
    if (view() == VIEW_LOUDNESS) {
        draw_loudness();
    } else if (view() == VIEW_HIT) {
        draw_hit();
    } else if (view() == VIEW_ENVELOPE) {
        draw_envelope();
    } else if (view() == VIEW_BITE) {
        draw_bite();
    } else if (view() == VIEW_GROWL) {
        draw_growl();
    } else if (view() == VIEW_VOICES) {
        draw_voices();
    } else if (view() == VIEW_CLOUD) {
        draw_cloud();
    } else {
        draw_land(view() == VIEW_SPECTRUM ? &SPECTRUM : &WAVE);
        if (view() == VIEW_SPECTRUM && ui.shown.cc[CC_ZOOM]) {
            const float wide = SPECTRUM.right - SPECTRUM.left - SPECTRUM.skew * (float)ROWS, middle = EDGE + wide * 0.5f;
            line(middle, PICTURE_Y + 34, middle, PICTURE_FOOT, 1.6f, C_WHITE);
            mark(middle - wide / 3.0f, "-1");
            mark(middle + wide / 3.0f, "+1 oct");
        } else if (view() == VIEW_SPECTRUM) { /* 30 Hz .. 16 kHz, each octave as wide */
            const float wide = SPECTRUM.right - SPECTRUM.left - SPECTRUM.skew * (float)ROWS;
            mark(EDGE + wide * 0.192f, "100");
            mark(EDGE + wide * 0.558f, "1k");
            mark(EDGE + wide * 0.925f, "10k");
        }
    }
    input();
    draw_foot();
}
