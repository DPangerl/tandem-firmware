/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What is on the screen on its way to what the phone said */
#pragma once

#define EDGE 6
#define WIDE 228
#define ROW_MS 90u                           /* between two of them */
#define STEP_MS 62.5f                        /* a point of the loudness */
#define PAIR_MS 150u                         /* the second of two curves is not coming: it is as it was */
#define NOTE_MS 1500u                        /* a note can still be read so long after it */

static uint32_t view(void) { return ui.shown.cc[CC_VIEW]; }
static uint16_t color(void) { return COLORS[ui.shown.cc[CC_COLOR] > 8u ? 8u : ui.shown.cc[CC_COLOR]]; }
static uint16_t dim(float a) { return mixed(C_BLACK, color(), a); }
static uint8_t rest_point(void) { return view() == VIEW_SPECTRUM || view() == VIEW_LOUDNESS || (view() >= VIEW_ENVELOPE && view() != VIEW_GROWL) ? 0u : 64u; }

/* another picture: it rises out of a flat one */
static void motion_clear(void)
{
    uint32_t i;
    memset(motion.row, rest_point(), sizeof motion.row);
    for (i = 0; i < POINTS; i++)
        motion.curve[i] = (float)rest_point();
    memset(motion.pair, rest_point(), sizeof motion.pair);
}

/* both curves of a pair, once both are in; 1 while one is awaited */
static int take_pair(uint32_t now)
{
    uint32_t k;
    uint8_t is_new[NCURVES];
    for (k = 0; k < NCURVES; k++)
        is_new[k] = ui.shown.has_curve[k] && memcmp(motion.pair[k], ui.shown.curve[k], POINTS) != 0;
    if (!is_new[C_NOW] && !is_new[C_BEFORE])
        return 0;
    if (!is_new[C_BEFORE] && ui.shown.has_curve[C_BEFORE] && now - motion.pair_at < PAIR_MS)
        return 1;
    memcpy(motion.pair, ui.shown.curve, sizeof motion.pair);
    motion.pair_at = now;
    return 1;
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
        if (view() == VIEW_LENS || view() == VIEW_HIT || view() == VIEW_ENVELOPE || view() == VIEW_VOICES || view() == VIEW_CLOUD)
            motion.curve[i] = to;            /* it moves on by itself, or with the hand */
        else
            moves |= ease(&motion.curve[i], to, passed, 60.0f, 0.4f);
    }
    if (view() == VIEW_LOUDNESS || view() == VIEW_METER || view() == VIEW_BITE) {
        moves |= take_pair(now) || (view() == VIEW_LOUDNESS && ui.shown.has_curve[C_NOW]);
    } else if (view() <= VIEW_SPECTRUM || view() == VIEW_TUNER || view() == VIEW_VOICES || view() == VIEW_CLOUD) {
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
    if (view() == VIEW_ENVELOPE && (float)ui.shown.cc[CC_PLACE] / 127.0f < motion.place)
        motion.place = 0.0f;                 /* another note */
    moves |= ease(&motion.place, (float)ui.shown.cc[CC_PLACE] / 127.0f, passed, 80.0f, 0.001f);
    if (ui.shown.text[T_NOTE][0]) {
        memcpy(motion.note, ui.shown.text[T_NOTE], sizeof motion.note);
        motion.note_at = now;
    } else if (motion.note[0]) {
        moves = 1;
        if (now - motion.note_at > NOTE_MS)
            motion.note[0] = 0;
    }
    motion.moves |= (uint8_t)(moves || ui.shown.cc[CC_WARN] != 0u || view() == VIEW_TUNNEL);
}
