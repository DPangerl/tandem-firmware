/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* What the screen shows once the phone is there, drawn anew for every frame in which something moves: one picture, the one worth most
 * beside what the phone has. In the phone's look: smooth lines on black that each measure something, the strong one what is now. */
#pragma once
#include "motion.h"
#include "parts.h"
#include "output.h"
#include "recording.h"
#include "meters.h"
#include "notes.h"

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
