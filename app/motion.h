/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What is on the screen on its way to what the phone said */
#pragma once

#define EDGE 6
#define WIDE 228
#define NOTE_MS 1500u                        /* a note can still be read so long after it */
#define FLASH_MS 260u                        /* and a hit seen */

static uint32_t view(void) { return ui.shown.cc[CC_VIEW]; }
static uint16_t color(void) { return COLORS[ui.shown.cc[CC_COLOR] > 8u ? 8u : ui.shown.cc[CC_COLOR]]; }
static uint16_t dim(float a) { return mixed(C_BLACK, color(), a); }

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

/* 1 when the hit came, then down to 0 */
static float flash(uint32_t hit)
{
    uint32_t since = motion.at - ui.shown.hit_at[hit];
    return ui.shown.hit[hit] && since < FLASH_MS ? 1.0f - (float)since / (float)FLASH_MS : 0.0f;
}

static void move(void)
{
    uint32_t now = plat_ms(), i;
    float passed = (float)(now - motion.at), level = (float)ui.shown.cc[CC_LEVEL];
    int moves = 0;
    motion.at = now;
    moves |= ease(&motion.level, level, passed, level > motion.level ? 25.0f : 160.0f, 0.3f);
    moves |= ease(&motion.cents, (float)ui.shown.cc[CC_CENTS] - 64.0f, passed, 90.0f, 0.2f);
    moves |= ease(&motion.place, (float)ui.shown.cc[CC_PLACE] / 127.0f, passed, 80.0f, 0.001f);
    for (i = 0; i < NKNOBS; i++) {
        moves |= ease(&motion.turned[i], (float)ui.shown.cc[CC_AT + i] / 127.0f, passed, 45.0f, 0.002f);
        moves |= ease(&motion.grip[i], ui.shown.cc[CC_KNOB] == i ? 1.0f : 0.0f, passed, 70.0f, 0.02f);
    }
    for (i = 0; i < NTRACKS; i++) {
        float to = (float)ui.shown.cc[CC_ALONG + i] / 127.0f;
        if (to < motion.along[i] - 0.05f)
            motion.along[i] = to;            /* it begins again */
        moves |= ease(&motion.along[i], to, passed, 90.0f, 0.002f);
        moves |= view() == VIEW_GRID && (flash(1u + i) > 0.0f || (ui.shown.cc[CC_TRACK + i] & TRACK_OVER));
    }
    for (i = 0; i < NTRACKS * NROWS && view() == VIEW_GRID; i++)
        moves |= ui.shown.cc[CC_CLIP + i] == CLIP_WAITS;
    if (ui.shown.text[T_NOTE][0]) {
        memcpy(motion.note, ui.shown.text[T_NOTE], sizeof motion.note);
        motion.note_at = now;
    } else if (motion.note[0]) {
        moves = 1;
        if (now - motion.note_at > NOTE_MS)
            motion.note[0] = 0;
    }
    motion.moves |= (uint8_t)moves;
}
