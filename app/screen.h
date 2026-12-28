/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What the screen shows once the phone is there, drawn anew for every frame in which something moves: the selected track
 * with its 4 knobs, or, while the phone is inside the track, what comes out of it. In the phone's look: thin smooth lines on
 * black that each measure something, the strong one what is now. */
#pragma once

#define EDGE 6
#define WIDE 228
#define COLUMN 57                            /* a knob's */
#define ROW_MS 90u                           /* between two of them */
#define STEP_MS 62.5f                        /* a point of the loudness */

static uint32_t view(void) { return ui.shown.cc[CC_VIEW]; }
static uint16_t color_of(uint32_t cc) { return COLORS[ui.shown.cc[cc] > NTRACKS ? NTRACKS : ui.shown.cc[cc]]; }
static uint16_t color(void) { return color_of(CC_COLOR); }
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
        if (view() == VIEW_LOUDNESS)
            motion.curve[i] = to;            /* it moves on by itself */
        else
            moves |= ease(&motion.curve[i], to, passed, 60.0f, 0.4f);
    }
    if (view() == VIEW_LOUDNESS) {
        moves |= ui.shown.has_curve[C_NOW];
    } else {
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

/* ---- on top */

#define TOP_Y 5
#define TOP_H 23
#define BOX_STEP 28.6f                       /* from a track to the next */
#define BOX_W 28
#define BATTERY_W 17
#define REC_W 58

/* the selected one filled, those that play bright, a muted one struck out. The bar's beats run under what plays */
static void draw_tracks(void)
{
    uint32_t i, beat = ui.shown.cc[CC_BEAT];
    for (i = 0; i < NTRACKS; i++) {
        uint32_t state = ui.shown.cc[CC_BOX + i], on = i == ui.shown.cc[CC_TRACK];
        int32_t x = EDGE + (int32_t)((float)i * BOX_STEP);
        uint16_t tint = color_of(CC_TINT + i), ink = on ? C_BLACK : mixed(C_BLACK, tint, state == BOX_PLAYING ? 1.0f : 0.5f);
        char t[2] = {(char)('1' + i), 0};
        if (state == BOX_NONE)
            continue;
        if (on)
            cv_rect(x, TOP_Y, BOX_W, TOP_H, tint);
        cv_text(x + (BOX_W - text_w(&FONT_B, t)) / 2, TOP_Y + (TOP_H - 3 - FONT_B.h) / 2, &FONT_B, t, ink);
        if (state == BOX_PLAYING && beat)
            cv_rect(x + 2 + ((int32_t)beat - 1) * 6, TOP_Y + TOP_H - 4, 6, 2, ink);
        else if (state == BOX_MUTED)
            line((float)(x + 4), (float)(TOP_Y + TOP_H - 6), (float)(x + BOX_W - 5), (float)(TOP_Y + 3), 1.4f, ink);
    }
}

/* three blocks in a frame, red when the last one is gone; all of them on the cable */
static void draw_battery(int32_t x, int32_t y)
{
    uint16_t c = ui.battery ? C_LABEL : C_REC;
    int32_t i;
    if (ui.battery < 0)
        return;
    cv_rect(x, y, 15, 9, c);
    cv_rect(x + 1, y + 1, 13, 7, C_BLACK);
    cv_rect(x + 15, y + 3, 2, 3, c);
    for (i = 0; i < 3 && i < ui.battery; i++)
        cv_rect(x + 2 + i * 4, y + 2, 3, 5, c);
}

static void draw_top(void)
{
    const char *tempo = ui.shown.text[T_TEMPO];
    if (ui.shown.cc[CC_TRACK] < NTRACKS) {
        draw_tracks();
        return;
    }
    if (*tempo)
        cv_text(cv_text(EDGE, TOP_Y + (TOP_H - FONT_B.h) / 2, &FONT_B, tempo, C_WHITE) + 5, TOP_Y + (TOP_H - FONT_XS.h) / 2, &FONT_XS, "bpm", C_LABEL);
    draw_battery(EDGE + WIDE - BATTERY_W, TOP_Y + 7);
}

/* the patch, and a recording with the length it gets: a frame while armed, filled and breathing while it runs */
static void draw_title(int32_t y)
{
    const char *title = name_text(ui.shown.text[T_TITLE]), *length = ui.shown.text[T_LENGTH];
    uint32_t rec = ui.shown.cc[CC_REC];
    const felucca_font_t *f = fitting(&FONT_L, title, rec ? WIDE - REC_W - 6 : WIDE);
    cv_text(EDGE, y + (32 - f->h) / 2, f, title, C_WHITE);
    if (rec) {
        int32_t has_length = *length >= '0' && *length <= '9', x = EDGE + WIDE - REC_W,
                w = text_w(&FONT_B, "REC") + (has_length ? 5 + text_w(&FONT_B, length) : 0);
        uint16_t ink = rec > 1u ? C_BLACK : C_REC;
        if (rec > 1u)
            cv_rect(x, y + 5, REC_W, 22, mixed(C_BLACK, C_REC, 0.75f + 0.25f * wave_of(plat_ms(), 1000)));
        else
            surface(x, y + 5, REC_W, 22, mixed(C_BLACK, C_REC, 0.3f), C_REC);
        motion.moves |= rec > 1u;
        x = cv_text(x + (REC_W - w) / 2, y + 5 + (22 - FONT_B.h) / 2, &FONT_B, "REC", ink);
        if (has_length)
            cv_text(x + 5, y + 5 + (22 - FONT_B.h) / 2, &FONT_B, length, ink);
    }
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

#define PICTURE_Y 38
#define PICTURE_FOOT 166

static void mark(float x, const char *s)
{
    line(x, PICTURE_FOOT - 6, x, PICTURE_FOOT, 1.0f, dim(0.6f));
    centred((int32_t)x, PICTURE_FOOT + 15, &FONT_XS, s, dim(0.6f));
}

/* the last 4 seconds, as loud above the middle as below it, moving to the left */
static void draw_loudness(void)
{
    const float left = EDGE, right = 206, middle = (PICTURE_Y + PICTURE_FOOT) / 2, step = (right - left) / (float)(POINTS - 1u);
    float on = fm_minf((float)(motion.at - motion.curve_at) / STEP_MS, 1.0f), last = motion.curve[POINTS - 1u] / 127.0f, pulse = wave_of(motion.at, 700);
    int32_t x;
    line(left, PICTURE_FOOT, right, PICTURE_FOOT, 1.0f, dim(0.45f));
    mark(left + (right - left) * 0.25f, "3 s");
    mark(left + (right - left) * 0.5f, "2");
    mark(left + (right - left) * 0.75f, "1");
    for (x = (int32_t)left; x < (int32_t)right; x += 2) {
        float at = fm_clampf(((float)x - left) / step + on - 1.0f, 0.0f, (float)(POINTS - 1u)), high, age = ((float)x - left) / (right - left);
        uint32_t i = (uint32_t)at < POINTS - 2u ? (uint32_t)at : POINTS - 2u;
        high = (motion.curve[i] + (motion.curve[i + 1u] - motion.curve[i]) * (at - (float)i)) * 56.0f / 127.0f + 0.6f;
        line((float)x, middle - high, (float)x, middle + high, 1.0f, dim(0.25f + 0.75f * age * age));
    }
    line(right, PICTURE_Y + 6, right, PICTURE_FOOT - 6, 1.0f, dim(0.6f));
    for (x = -1; x <= 1; x += 2) {
        float y = middle + (float)x * (last * 56.0f + 0.6f);
        line(right, y, right, y, 5.0f + 2.0f * pulse * last, C_WHITE);
    }
}

/* ---- a knob */

/* as the phone draws it: a scale with a needle; with options only as many marks as there are */
static void draw_dial(uint32_t i, float cx, float cy, float r)
{
    uint32_t kind = ui.shown.cc[CC_KIND + i], k, held = ui.shown.cc[CC_KNOB] == i;
    float at = motion.dial[i];
    if (kind > KIND_BIPOLAR) {
        for (k = 0; k < kind - 1u; k++) {
            float place = (float)k / (float)(kind - 2u);
            spoke(cx, cy, r * 0.72f, r, place, 1.6f, fm_fabsf(place - at) < 0.02f ? color() : dim(0.55f));
        }
    } else {
        float zero = kind == KIND_BIPOLAR ? 0.5f : 0.0f;
        for (k = 0; k <= 20u; k++)
            spoke(cx, cy, k % 10u == 0 ? r * 0.72f : r * 0.84f, r, (float)k / 20.0f, 1.0f, dim(k % 5u == 0 ? 0.75f : 0.4f));
        arc(cx, cy, r, 0.0f, 1.0f, 1.0f, dim(0.4f));
        if (fm_fabsf(at - zero) > 0.004f)
            arc(cx, cy, r * 0.62f, fm_minf(at, zero), fm_maxf(at, zero), held ? 3.0f : 1.8f, held ? color() : dim(0.8f));
        if (kind == KIND_BIPOLAR)
            spoke(cx, cy, r, r + 3.0f, 0.5f, 1.4f, color());
    }
    spoke(cx, cy, r * 0.28f, r, at, 2.8f, held ? C_WHITE : color());
}

/* a number with its unit, small, in the middle of a column */
static void draw_value(uint32_t i, int32_t x, int32_t foot, const felucca_font_t *f)
{
    const char *unit = ui.shown.text[T_UNIT + i], *value = name_text(ui.shown.text[T_VALUE + i]);
    int32_t w = *unit ? text_w(&FONT_XS, unit) + 2 : 0, end;
    if (text_w(&FONT_XS, value) + w > COLUMN - 2)
        w = 0;                               /* no room for it */
    f = fitting(f, value, COLUMN - 2 - w);
    end = cv_text(x - (text_w(f, value) + w) / 2, foot - f->h, f, value, C_WHITE);
    if (w)
        cv_text(end + 2, foot - FONT_XS.h - (f->h > FONT_B.h ? 1 : 0), &FONT_XS, unit, color());
}

static void draw_knobs(void)
{
    static const land_t LAND = {EDGE, EDGE + WIDE, 128, 24, 4.5f, 4.2f, 12};
    uint32_t i;
    draw_top();
    draw_title(28);
    draw_land(&LAND);
    for (i = 0; i < NKNOBS; i++) {
        int32_t x = EDGE + COLUMN / 2 + (int32_t)i * COLUMN, has_dial = ui.shown.cc[CC_KIND + i] != 0;
        const char *name = name_text(ui.shown.text[T_NAME + i]);
        if (!ui.shown.text[T_VALUE + i][0])
            continue;
        if (has_dial)
            draw_dial(i, (float)x, 178.0f, 23.0f);
        centred(x, 238, text_w(&FONT_XS, name) <= COLUMN - 1 ? &FONT_XS : &FONT_T, name, color());
        draw_value(i, x, has_dial ? 222 : 206, ui.shown.cc[CC_KNOB] == i || !has_dial ? &FONT_M : &FONT_B);
        input();
    }
}

/* ---- the output */

#define LEVEL_X 218
#define WARN_W 60

/* from -60 dB to full scale, a mark each 12 dB; the top 6 dB are red. The white line is the loudest of late */
static void draw_level(void)
{
    const int32_t high = PICTURE_FOOT - PICTURE_Y;
    int32_t lit = (int32_t)((motion.level - 7.0f) * (float)high / 120.0f), i;
    float hold = (motion.hold - 7.0f) * (float)high / 120.0f;
    for (i = 0; i <= 5; i++)
        cv_rect(LEVEL_X - 4, PICTURE_Y + i * high / 5, 3, 1, dim(0.6f));
    for (i = 0; i < high; i += 3) {
        uint16_t c = i >= high * 9 / 10 ? C_REC : color();
        cv_rect(LEVEL_X + 2, PICTURE_FOOT - 1 - i, 14, 2, i < lit ? c : mixed(C_BLACK, c, 0.16f));
    }
    if (hold > 1.0f)
        cv_rect(LEVEL_X + 2, PICTURE_FOOT - 1 - (int32_t)hold, 14, 2, C_WHITE);
}

/* the note, and on a scale from 50 cents below it to 50 above how far off it is */
static void draw_note(void)
{
    const char *note = ui.shown.text[T_NOTE], *peak = ui.shown.text[T_PEAK];
    int32_t i, foot = 214;
    if (*note) {
        const float left = EDGE + 1, wide = 84;
        cv_text(EDGE, foot - FONT_L.h, &FONT_L, note, C_WHITE);
        for (i = 0; i <= 10; i++) {
            float x = left + wide * (float)i / 10.0f;
            line(x, i % 5 ? 224.0f : 219.0f, x, 230.0f, 1.0f, dim(i % 5 ? 0.45f : 0.8f));
        }
        line(left + wide * (motion.cents + 50.0f) / 100.0f, 217.0f, left + wide * (motion.cents + 50.0f) / 100.0f, 233.0f, 2.8f,
             fm_fabsf(motion.cents) < 3.0f ? C_WHITE : color());
    }
    if (*peak) {
        int32_t right = EDGE + WIDE - WARN_W - 12;
        cv_text(right - text_w(&FONT_B, peak), foot - 2 - FONT_B.h, &FONT_B, peak, C_WHITE);
        cv_text(right - text_w(&FONT_XS, "dB"), foot + 2, &FONT_XS, "dB", color());
    }
}

static void draw_warnings(void)
{
    static const char *const WARNING[NWARN] = {"OVER", "PHASE", "SUB"};
    float pulse = 0.55f + 0.45f * wave_of(motion.at, 500);
    int32_t i, x = EDGE + WIDE - WARN_W;
    for (i = 0; i < NWARN; i++) {
        int32_t lit = ui.shown.cc[CC_WARN] >> i & 1, y = 185 + i * 18;
        uint16_t c = lit ? C_REC : C_LABEL;
        surface(x, y, WARN_W, 16, mixed(C_BLACK, c, lit ? 0.75f * pulse : 0.12f), mixed(C_BLACK, c, lit ? 1.0f : 0.4f));
        centred(x + WARN_W / 2, y + 1 + FONT_XS.h, &FONT_XS, WARNING[i], lit ? C_WHITE : mixed(C_BLACK, C_LABEL, 0.7f));
    }
}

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
    draw_dial(knob, 32, 212, 24);
    cv_text(66, 215 - f->h, f, value, C_WHITE);
    cv_text(66, 216, &FONT_B, ui.shown.text[T_UNIT + knob], color());
    return 1;
}

static void draw_output(void)
{
    static const land_t WAVE = {EDGE, 208, 130, 43, 3.4f, 3.9f, ROWS}, SPECTRUM = {EDGE, 208, PICTURE_FOOT - 3, 76, 3.4f, 3.7f, ROWS};
    draw_title(2);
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
    draw_level();
    if (!draw_turned(WIDE - WARN_W - 64))
        draw_note();
    draw_warnings();
}

/* ---- what comes in */

#define ROLL_X 28
#define ROLL_Y 40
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
    draw_title(2);
    follow_notes(passed);
    draw_roll();
    draw_channels();
    if (!draw_turned(WIDE - 64))
        draw_struck();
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
    if (view() == VIEW_INPUT)
        draw_input(passed);
    else if (view())
        draw_output();
    else
        draw_knobs();
    screen_end();
}
