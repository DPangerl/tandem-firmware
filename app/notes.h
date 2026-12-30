/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The pictures of the notes that are played */
#pragma once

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
