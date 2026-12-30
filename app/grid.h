/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The tracks and their clips, while the phone is inside of one of them */
#pragma once

#define TRACK_W 28
#define TRACK_STEP 30
#define HEAD_Y 4
#define HEAD_H 24
#define CLIPS_Y 34
#define CLIP_H 42
#define CLIP_STEP 45

static void frame(int32_t x, int32_t y, int32_t w, int32_t h, int32_t thick, uint16_t c)
{
    cv_rect(x, y, w, thick, c);
    cv_rect(x, y + h - thick, w, thick, c);
    cv_rect(x, y, thick, h, c);
    cv_rect(x + w - thick, y, thick, h, c);
}

/* its number: filled while it is heard, brighter with each hit, red once it clips. The one the phone is in has a white frame */
static void draw_track(uint32_t i, int32_t x, uint16_t c)
{
    uint32_t is = ui.shown.cc[CC_TRACK + i];
    char number[2] = {(char)('1' + i), 0};
    if (is & TRACK_OVER)
        cv_rect(x, HEAD_Y, TRACK_W, HEAD_H, mixed(C_BLACK, C_REC, 0.55f + 0.45f * wave_of(motion.at, 400)));
    else if (is & TRACK_MUTED)
        frame(x, HEAD_Y, TRACK_W, HEAD_H, 1, mixed(C_BLACK, c, 0.4f));
    else
        cv_rect(x, HEAD_Y, TRACK_W, HEAD_H, mixed(mixed(C_BLACK, c, 0.5f), c, flash(1u + i) * 1.6f));
    if (is & TRACK_OWN)
        frame(x, HEAD_Y, TRACK_W, HEAD_H, 3, C_WHITE);
    centred(x + TRACK_W / 2, HEAD_Y + HEAD_H / 2 + FONT_B.h / 2, &FONT_B, number, is & TRACK_OVER ? C_WHITE : is & TRACK_MUTED ? mixed(C_BLACK, c, 0.6f) : C_BLACK);
}

/* full as far as it has played; one that waits for its beat blinks */
static void draw_clip(uint32_t track, uint32_t row, int32_t x, uint16_t c)
{
    int32_t y = CLIPS_Y + (int32_t)row * CLIP_STEP, along;
    float heard = ui.shown.cc[CC_TRACK + track] & TRACK_MUTED ? 0.4f : 1.0f;
    switch (ui.shown.cc[CC_CLIP + track * NROWS + row]) {
    case CLIP_RESTS:
        cv_rect(x, y, TRACK_W, CLIP_H, mixed(C_BLACK, c, 0.3f * heard));
        break;
    case CLIP_PLAYS:
        along = (int32_t)(motion.along[track] * (float)TRACK_W + 0.5f);
        cv_rect(x, y, TRACK_W, CLIP_H, mixed(C_BLACK, c, 0.42f * heard));
        cv_rect(x, y, along, CLIP_H, mixed(C_BLACK, c, heard));
        cv_rect(x + (along > TRACK_W - 2 ? TRACK_W - 2 : along), y, 2, CLIP_H, mixed(C_BLACK, C_WHITE, heard));
        break;
    case CLIP_WAITS:
        cv_rect(x, y, TRACK_W, CLIP_H, mixed(C_BLACK, c, 0.3f * heard));
        frame(x, y, TRACK_W, CLIP_H, 3, mixed(mixed(C_BLACK, c, 0.3f), C_WHITE, wave_of(motion.at, 500)));
        break;
    default:
        cv_rect(x + TRACK_W / 2 - 2, y + CLIP_H / 2 - 1, 4, 2, mixed(C_BLACK, c, 0.35f));
    }
}

static void draw_grid(void)
{
    uint32_t i, k;
    for (i = 0; i < NTRACKS; i++) {
        uint16_t c = COLORS[ui.shown.cc[CC_TRACK + i] >> 3 & 7u];
        int32_t x = 1 + (int32_t)i * TRACK_STEP;
        if (ui.shown.cc[CC_TRACK + i] & TRACK_NONE)
            continue;
        draw_track(i, x, c);
        for (k = 0; k < NROWS; k++)
            draw_clip(i, k, x, c);
    }
    draw_stats();
}
