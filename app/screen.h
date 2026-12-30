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

static void draw_view(float passed)
{
    switch (view()) {
    case VIEW_KNOBS: draw_knobs(); break;
    case VIEW_INPUT: draw_input(passed); break;
    case VIEW_LENS: draw_lens(); break;
    case VIEW_RECORDING: draw_recording(); break;
    case VIEW_TUNER: draw_tuner(); break;
    case VIEW_METER: draw_meter(); break;
    case VIEW_CIRCLE: draw_circle(); break;
    case VIEW_TUNNEL: draw_tunnel(passed); break;
    default: draw_output();
    }
}

/* these have the value of the knob in hand in them, as they are about it */
static int is_own_value(void) { return view() == VIEW_LENS || view() == VIEW_METER || view() == VIEW_RECORDING || (view() == VIEW_TUNER && motion.note[0]); }

/* a frame, if something is not as the last one shows it */
static void draw_screen(void)
{
    float passed = (float)(plat_ms() - motion.at);
    uint32_t knob;
    move();
    if (!motion.moves)
        return;
    motion.moves = 0;
    screen_begin();
    knob = is_own_value() ? NKNOBS : turned_knob();
    if (knob < NKNOBS)
        draw_dial(knob);
    else
        draw_view(passed);
    screen_end();
}
