/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What the screen shows once the phone is there, drawn anew for every frame in which something moves: the knobs while the phone has
 * the tracks, the tracks while it is inside one, and a picture of its own only to record and to tune. */
#pragma once
#include "motion.h"
#include "parts.h"
#include "recording.h"
#include "tuner.h"
#include "grid.h"
#include "knobs.h"

/* a frame, if something is not as the last one shows it */
static void draw_screen(void)
{
    move();
    if (!motion.moves)
        return;
    motion.moves = 0;
    screen_begin();
    switch (view()) {
    case VIEW_RECORDING: draw_recording(); break;
    case VIEW_TUNER: draw_tuner(); break;
    case VIEW_KNOBS: draw_knobs(); break;
    default: draw_grid();
    }
    screen_end();
}
