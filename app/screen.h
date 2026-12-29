/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What the screen shows once the phone is there, drawn anew for every frame in which something moves: one picture, the one worth most
 * beside what the phone has. In the phone's look: smooth lines on black that each measure something, the strong one what is now. */
#pragma once

#define EDGE 6
#define WIDE 228
#define ROW_MS 90u                           /* between two of them */
#define STEP_MS 62.5f                        /* a point of the loudness */
#define NOTE_MS 1500u                        /* a note can still be read so long after it */

static uint32_t view(void) { return ui.shown.cc[CC_VIEW]; }
static uint16_t color(void) { return COLORS[ui.shown.cc[CC_COLOR] > 8u ? 8u : ui.shown.cc[CC_COLOR]]; }
static uint16_t dim(float a) { return mixed(C_BLACK, color(), a); }
static uint8_t rest_point(void) { return view() == VIEW_SPECTRUM || view() == VIEW_LOUDNESS ? 0u : 64u; }

/* another picture: it rises out of a flat one */
static void motion_clear(void)
{
    uint32_t i;
    memset(motion.row, rest_point(), sizeof motion.row);
    for (i = 0; i < POINTS; i++)
        motion.curve[i] = (float)rest_point();
}

/* towards `to`, most of the way in `ms`; 1 while it is not there */
static int ease(float *x, float to, float passed, float ms, float least)
{
    float left = to - *x;
    if (fm_fabsf(left) < least) {
        *x = to;
        return 0;
    }
    *x += left * fm_minf(passed / ms, 1.0f);
    return 1;
}

static void move(void)
{
    uint32_t now = plat_ms(), i, k;
    float passed = (float)(now - motion.at), level = (float)ui.shown.cc[CC_LEVEL];
    int moves = 0;
    motion.at = now;
    for (i = 0; i < POINTS; i++) {
        float to = (float)(ui.shown.has_curve[C_NOW] ? ui.shown.curve[C_NOW][i] : rest_point());
        if (view() == VIEW_LOUDNESS || view() == VIEW_LENS)
            motion.curve[i] = to;            /* it moves on by itself, or with the hand */
        else
            moves |= ease(&motion.curve[i], to, passed, 60.0f, 0.4f);
    }
    if (view() == VIEW_LOUDNESS) {
        moves |= ui.shown.has_curve[C_NOW];
    } else if (view() <= VIEW_SPECTRUM || view() == VIEW_TUNER) {
        while (now - motion.row_at >= ROW_MS) {
            motion.row_at = now - motion.row_at > 4u * ROW_MS ? now : motion.row_at + ROW_MS;
            for (k = ROWS; k > 0; k--)
                memcpy(motion.row[k], motion.row[k - 1u], POINTS);
            for (i = 0; i < POINTS; i++)
                motion.row[0][i] = (uint8_t)(motion.curve[i] + 0.5f);
        }
        for (k = 0; k <= ROWS && !moves; k++)
            for (i = 0; i < POINTS; i++)
                moves |= motion.row[k][i] != rest_point();
    }
    for (i = 0; i < NKNOBS; i++) {
        float to = (float)ui.shown.cc[CC_DIAL + i] / 127.0f;
        if (motion.dial_kind[i] != ui.shown.cc[CC_KIND + i]) {
            if (!motion.dial_kind[i])
                motion.dial[i] = view() ? to : 0.0f;
            motion.dial_kind[i] = ui.shown.cc[CC_KIND + i];
        }
        moves |= ease(&motion.dial[i], to, passed, 45.0f, 0.002f);
    }
    moves |= ease(&motion.level, level, passed, level > motion.level ? 25.0f : 160.0f, 0.3f);
    if (motion.level >= motion.hold) {
        motion.hold = motion.level;
        motion.hold_at = now;
    } else if (now - motion.hold_at > 900u) {
        moves |= ease(&motion.hold, motion.level, passed, 300.0f, 0.3f);
    }
    moves |= ease(&motion.cents, (float)ui.shown.cc[CC_CENTS] - 64.0f, passed, 90.0f, 0.2f);
    moves |= ease(&motion.place, (float)ui.shown.cc[CC_PLACE] / 127.0f, passed, 80.0f, 0.001f);
    if (ui.shown.text[T_NOTE][0]) {
        memcpy(motion.note, ui.shown.text[T_NOTE], sizeof motion.note);
        motion.note_at = now;
    } else if (motion.note[0]) {
        moves = 1;
        if (now - motion.note_at > NOTE_MS)
            motion.note[0] = 0;
    }
    motion.moves |= (uint8_t)(moves || ui.shown.cc[CC_WARN] != 0u);
}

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
        across(y[0], POINTS, land->left, land->left + wide, 1.3f, mixed(C_BLACK, C_WHITE, 0.6f), 0);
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

/* the last 4 seconds, as loud above the middle as below it, moving to the left */
static void draw_loudness(void)
{
    const float left = EDGE, right = 226, middle = (PICTURE_Y + PICTURE_FOOT) / 2, step = (right - left) / (float)(POINTS - 1u);
    float on = fm_minf((float)(motion.at - motion.curve_at) / STEP_MS, 1.0f), last = motion.curve[POINTS - 1u] / 127.0f, pulse = wave_of(motion.at, 700);
    int32_t x;
    line(left, PICTURE_FOOT, right, PICTURE_FOOT, 1.0f, dim(0.45f));
    mark(left + (right - left) * 0.25f, "3 s");
    mark(left + (right - left) * 0.5f, "2");
    mark(left + (right - left) * 0.75f, "1");
    for (x = (int32_t)left; x < (int32_t)right; x += 2) {
        float at = fm_clampf(((float)x - left) / step + on - 1.0f, 0.0f, (float)(POINTS - 1u)), high, age = ((float)x - left) / (right - left);
        uint32_t i = (uint32_t)at < POINTS - 2u ? (uint32_t)at : POINTS - 2u;
        high = (motion.curve[i] + (motion.curve[i + 1u] - motion.curve[i]) * (at - (float)i)) * TALL / 127.0f + 0.6f;
        line((float)x, middle - high, (float)x, middle + high, 1.0f, dim(0.25f + 0.75f * age * age));
    }
    line(right, PICTURE_Y + 6, right, PICTURE_FOOT - 6, 1.0f, dim(0.6f));
    for (x = -1; x <= 1; x += 2) {
        float y = middle + (float)x * (last * TALL + 0.6f);
        line(right, y, right, y, 5.0f + 2.0f * pulse * last, C_WHITE);
    }
}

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

/* ---- what comes in */

#define ROLL_X 28
#define ROLL_Y 10
#define ROLL_FOOT 152
#define ROLL_MS 4000.0f                      /* across the picture */
#define FLASH_MS 350.0f

static const char *note_name(uint32_t note)
{
    static const char *const NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static char t[5];
    const char *name = NAME[note % 12u];
    uint32_t n = 0;
    while (*name)
        t[n++] = *name++;
    if (note < 12u)
        t[n++] = '-';
    t[n++] = (char)('0' + (note < 12u ? 1u : note / 12u - 1u));
    t[n] = 0;
    return t;
}

/* 1 while the note is in the picture */
static int in_view(const struck_t *s) { return s->loud && (!s->end || (float)(motion.at - s->end) < ROLL_MS); }

/* two octaves at least, and what was struck of late well inside of them */
static void follow_notes(float passed)
{
    float low = 128.0f, high = -1.0f, room;
    uint32_t i;
    for (i = 0; i < NSTRUCK; i++)
        if (in_view(&ui.shown.struck[i])) {
            low = fm_minf(low, (float)ui.shown.struck[i].note);
            high = fm_maxf(high, (float)ui.shown.struck[i].note);
            motion.moves = 1;
        }
    if (high < 0.0f)
        low = high = motion.high > motion.low ? (motion.low + motion.high) * 0.5f : 60.0f;
    room = fm_maxf(24.0f - (high - low), 4.0f) * 0.5f;
    if (motion.high <= motion.low) {
        motion.low = low - room;
        motion.high = high + room;
    }
    /* not after every note: only for one near an edge, or far too much room */
    if (low < motion.low + 1.0f || high > motion.high - 1.0f || motion.high - motion.low > high - low + 30.0f) {
        motion.moves |= ease(&motion.low, low - room, passed, 120.0f, 0.05f);
        motion.moves |= ease(&motion.high, high + room, passed, 120.0f, 0.05f);
    }
}

static float roll_y(float note) { return ROLL_FOOT - (note - motion.low) / (motion.high - motion.low) * (float)(ROLL_FOOT - ROLL_Y); }

static float roll_x(uint32_t at) { return (float)(EDGE + WIDE - 8) - (float)(motion.at - at) * (float)(WIDE - ROLL_X - 2) / ROLL_MS; }

static void draw_roll(void)
{
    float tall = fm_clampf((float)(ROLL_FOOT - ROLL_Y) / (motion.high - motion.low) - 1.0f, 2.0f, 8.0f);
    int32_t right = EDGE + WIDE - 8, c;
    uint32_t i;
    for (c = 0; c <= 120; c += 12) {
        float y = roll_y((float)c);
        if (y < ROLL_Y + 6 || y > ROLL_FOOT)
            continue;
        cv_text(EDGE, (int32_t)y - 7, &FONT_XS, note_name((uint32_t)c), dim(0.6f));
        line(ROLL_X, y, (float)right, y, 1.0f, dim(0.28f));
    }
    for (i = 0; i <= 4u; i++)
        line((float)right - (float)((WIDE - ROLL_X - 2) * (int32_t)i) / 4.0f, ROLL_FOOT, (float)right - (float)((WIDE - ROLL_X - 2) * (int32_t)i) / 4.0f, ROLL_FOOT + 4, 1.0f, dim(0.6f));
    line(ROLL_X, ROLL_FOOT, (float)right, ROLL_FOOT, 1.0f, dim(0.45f));
    for (i = 0; i < NSTRUCK; i++) {
        const struck_t *s = &ui.shown.struck[i];
        float y = roll_y((float)s->note), x0, x1, y0;
        if (!in_view(s))
            continue;
        x0 = fm_maxf(roll_x(s->at), ROLL_X);
        x1 = s->end ? roll_x(s->end) : (float)right;
        for (y0 = y - tall * 0.5f; y0 <= y + tall * 0.5f; y0 += 2.0f)      /* the fuller the harder */
            line(x0, y0, x1, y0, 1.0f, dim(0.25f + 0.75f * (float)s->loud / 127.0f));
        line(x0, y - tall * 0.5f, x0, y + tall * 0.5f, 1.6f, color());
        if (!s->end) {
            float glow = fm_clampf(1.0f - (float)(motion.at - s->at) / FLASH_MS, 0.0f, 1.0f);
            line((float)right + 4.0f, y, (float)right + 4.0f, y, 5.0f + 4.0f * glow, C_WHITE);
        }
        if (i % 8u == 7u)
            input();
    }
    line((float)right, ROLL_Y, (float)right, ROLL_FOOT, 1.0f, dim(0.6f));
}

/* the 15 channels and the keys: each flashes when a note comes in on it, the track's own is framed */
static void draw_channels(void)
{
    uint32_t i, own = (uint32_t)((float)ui.shown.cc[CC_DIAL] * 15.0f / 127.0f + 0.5f);
    for (i = 1; i <= CHANNELS; i++) {
        int32_t keys = i == CHANNELS, x = EDGE + (int32_t)(i - 1u) * 11 + (i > 9u ? (int32_t)(i - 10u) * 5 : 0), w = keys ? EDGE + WIDE - x : i > 9u ? 15 : 10, ours = i == own || keys;
        float flash = ui.shown.hit[i] ? 1.0f - (float)(motion.at - ui.shown.hit_at[i]) / FLASH_MS : 0.0f;
        char t[5] = "KEYS";
        if (!keys) {
            t[0] = (char)(i < 10u ? '0' + i : '1');
            t[1] = i < 10u ? 0 : (char)('0' + i - 10u);
            t[2] = 0;
        }
        if (flash > 0.0f) {
            cv_rect(x, 162, w, 15, mixed(C_BLACK, ours ? color() : C_LABEL, flash));
            motion.moves = 1;
        }
        cv_rect(x, 177, w, ours ? 2 : 1, ours ? color() : dim(0.3f));
        centred(x + w / 2, 175, &FONT_T, t, flash > 0.5f ? C_BLACK : ours ? color() : mixed(C_BLACK, C_LABEL, 0.8f));
    }
}

/* the newest note, and how hard the track got it */
static void draw_struck(void)
{
    const struck_t *s = &ui.shown.struck[ui.shown.last];
    char t[4] = {0};
    int32_t i, n = 0;
    if (!s->loud) {
        cv_text(EDGE, 206, &FONT_B, "play a note", dim(0.7f));
        return;
    }
    cv_text(EDGE, 214 - FONT_L.h + 6, &FONT_L, note_name(s->note), s->end ? dim(0.8f) : C_WHITE);
    for (i = 0; i < 127; i += 3)
        cv_rect(90 + i, 202, 2, 16, i < s->loud ? color() : dim(0.16f));
    if (s->loud > 99)
        t[n++] = '1';
    if (s->loud > 9)
        t[n++] = (char)('0' + s->loud / 10 % 10);
    t[n] = (char)('0' + s->loud % 10);
    cv_text(EDGE + WIDE - text_w(&FONT_B, t), 221, &FONT_B, t, C_WHITE);
    cv_text(90, 223, &FONT_XS, "velocity", dim(0.7f));
}

static void draw_input(float passed)
{
    follow_notes(passed);
    draw_roll();
    draw_channels();
    if (!draw_turned(WIDE - 64))
        draw_struck();
}

/* ---- what ARP plays */

#define TRAIL 12u
#define TRAIL_MS 2400.0f

/* The twelve notes in a circle, C on top, an octave higher further out, and the way from each one played to the next */
static void draw_circle(void)
{
    static const char *const NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    float x1 = 0.0f, y1 = 0.0f;
    uint32_t i, has_next = 0;
    for (i = 0; i < 12u; i++) {
        float angle = (float)i * FM_PI / 6.0f, x = fm_sinf(angle), y = -fm_cosf(angle);
        line(120.0f + x * 34.0f, 120.0f + y * 34.0f, 120.0f + x * 94.0f, 120.0f + y * 94.0f, 1.0f, dim(0.2f));
        centred(120 + (int32_t)(x * 108.0f), 127 + (int32_t)(y * 108.0f), &FONT_XS, NAME[i], dim(0.75f));
    }
    for (i = 0; i < TRAIL; i++) {
        const struck_t *s = &ui.shown.struck[(ui.shown.last + NSTRUCK - i) % NSTRUCK];
        float fresh = 1.0f - (float)(motion.at - s->at) / TRAIL_MS, angle = (float)(s->note % 12u) * FM_PI / 6.0f, r, x, y;
        if (!s->loud || (fresh <= 0.0f && s->end))
            break;
        fresh = fm_maxf(fresh, 0.15f);
        r = fm_clampf(40.0f + ((float)(s->note / 12u) - 2.0f) * 10.0f, 36.0f, 92.0f);
        x = 120.0f + fm_sinf(angle) * r;
        y = 120.0f - fm_cosf(angle) * r;
        if (has_next)
            line(x, y, x1, y1, 2.4f, dim(fresh));
        line(x, y, x, y, i ? 7.0f : 13.0f + 5.0f * fm_clampf(1.0f - (float)(motion.at - s->at) / FLASH_MS, 0.0f, 1.0f), i ? dim(fresh) : C_WHITE);
        x1 = x;
        y1 = y;
        has_next = 1;
        motion.moves = 1;
    }
    if (ui.shown.cc[CC_KNOB] < NKNOBS && ui.shown.text[T_VALUE + ui.shown.cc[CC_KNOB]][0]) {
        cv_rect(76, 94, 88, 52, C_BLACK);
        draw_value(ui.shown.cc[CC_KNOB], 120, 120, 84, &FONT_L, C_WHITE);
    }
}

/* a frame, if something is not as the last one shows it */
static void draw_screen(void)
{
    float passed;
    passed = (float)(plat_ms() - motion.at);
    move();
    if (!motion.moves)
        return;
    motion.moves = 0;
    screen_begin();
    switch (view()) {
    case VIEW_KNOBS: draw_knobs(); break;
    case VIEW_INPUT: draw_input(passed); break;
    case VIEW_LENS: draw_lens(); break;
    case VIEW_RECORDING: draw_recording(); break;
    case VIEW_TUNER: draw_tuner(); break;
    case VIEW_METER: draw_meter(); break;
    case VIEW_CIRCLE: draw_circle(); break;
    default: draw_output();
    }
    screen_end();
}
