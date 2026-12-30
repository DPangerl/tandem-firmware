/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Daniel Pangerl */
/* What the phone and the FM-1 say to each other in numbers (docs/PROTOCOL.md), and what the FM-1 keeps of it */
#pragma once

#define NKNOBS 4u
#define KEY_NOTE 53u
#define KEY_VELOCITY 100u
#define HELLO_MS 1000u                       /* hello again, until the phone answers */
#define LOST_MS 2500u                        /* a phone silent this long is gone: it says something each half second */
#define START_MS 900u                        /* the start screen, once the app runs */
#define SLIDE_MS 350u                        /* its two halves coming together */
#define CODE_MS 1000u                        /* SEL held this long makes a new code */

/* to the phone, on channel 16 */
#define OUT_BUTTON 20u                       /* + B_*: 127 down, 0 up */
#define OUT_ENCODER 40u                      /* + EN_*: 64 + the detents turned */
#define OUT_HELLO 60u
#define OUT_TAKEN 61u
#define OUT_JACK 66u                         /* the next message came in through the MIDI jack */
#define OUT_MASTER 67u                       /* MASTER's position, 0 .. 127 */
#define OUT_BATTERY 68u                      /* 0 empty .. 3 full, 4 on the cable */
#define OUT_CODE 62u                         /* .. 65: the code's four digits, on the cable only */

/* from the phone: the controllers on channel 16 */
enum {
    CC_HERE,                                 /* 1 the answer to hello, all of the state follows; 0 still here */
    CC_COLOR = 2,                            /* the screen's, one of COLORS */
    CC_BATCH,                                /* a batch's number, after it; answered with OUT_TAKEN once taken */
    CC_VIEW,                                 /* what the screen has, VIEW_* */
    CC_REC,                                  /* 0 not, 1 armed, 2 recording */
    CC_SCREEN = 7,                           /* the screen's brightness in quarters; 0 as it is */
    CC_PLACE,                                /* how far a recording is, or the note, 0 .. 127 */
    CC_SIDE,                                 /* what of the lens is kept, SIDE_* */
    CC_GRID,                                 /* where across the lens the grid is, 1 .. 127; 0 nowhere */
    CC_ZOOM,                                 /* 1 the spectrum is three octaves, around what is turned; the lens has a line */
    CC_HELD,                                 /* .. 13: the notes held of the twelve, a bit each, six and six */
    CC_SPEED = 14,                           /* the tunnel's: half the tempo; 0 stopped */
    CC_BASS,                                 /* how loud the bass of the whole mix is, 0 .. 127 */
    CC_LEVEL = 24,                           /* the output's peak: 127 full scale, 2 less a dB */
    CC_WARN,                                 /* what is wrong with it, bit WARN_* */
    CC_KNOB,                                 /* the one a hand is on; 4 none */
    CC_CENTS,                                /* 64 + how far the output's note is off */
    CC_DIAL,                                 /* .. 31: where the knobs are, 0 .. 127 */
    CC_KIND = CC_DIAL + NKNOBS,              /* .. 35: KIND_*, or one more than the options there are */
    NCC = CC_KIND + NKNOBS
};
enum { KIND_NONE, KIND_PLAIN, KIND_BIPOLAR };
enum { VIEW_KNOBS, VIEW_WAVE, VIEW_SPECTRUM, VIEW_LOUDNESS, VIEW_INPUT, VIEW_LENS, VIEW_RECORDING, VIEW_TUNER, VIEW_METER, VIEW_CIRCLE,
       VIEW_HIT, VIEW_ENVELOPE, VIEW_BITE, VIEW_GROWL, VIEW_VOICES, VIEW_CLOUD, VIEW_TUNNEL };
enum { SIDE_BOTH, SIDE_AFTER, SIDE_BEFORE };
enum { WARN_OVER, WARN_PHASE, WARN_SUB, NWARN };

/* and its texts, on channel 15 */
enum {
    T_TITLE = 1,                             /* the patch, or what else one works on */
    T_COUNT,                                 /* the bars or beats of a recording */
    T_NAME,                                  /* .. 6: the knobs' names, where the phone does not have them */
    T_VALUE = T_NAME + NKNOBS,               /* .. 10: what they are at this moment */
    T_UNIT = T_VALUE + NKNOBS,
    T_TEMPO = T_UNIT + NKNOBS,
    T_NOTE,                                  /* what the output plays, "A2" */
    T_PEAK,                                  /* in dB */
    NTEXTS
};
#define TEXT_MAX 12u
#define TEXT_END 127u

/* and its curves, on channel 14: what is heard, and what was before a knob was turned, or before the effect; of the lens
 * its line's left and right half, or as of a hit the highest and the lowest, of the level how far right and how far up the two sides are */
enum { CURVE_BEGIN, CURVE_SHOW, CURVE_CLEAR, NOTES_CLEAR };
enum { C_NOW, C_BEFORE, NCURVES };
#define POINTS 64u

/* the notes that come in, on channel 14 as well: 9D note velocity those of the selected track, AD channel velocity any */
#define NSTRUCK 48u
#define CHANNELS 16u                         /* the 16th is the keys */
typedef struct {
    uint32_t at, end;                        /* when it was struck, and let go; 0 while it is held */
    uint8_t note, loud;                      /* 0 is none */
} struck_t;

#define C_LABEL RGB(140, 140, 140)
#define C_REC RGB(255, 40, 40)

static const uint16_t COLORS[] = {
    RGB(255, 74, 28),   RGB(230, 255, 0), RGB(0, 217, 255), RGB(255, 46, 148), RGB(77, 255, 107),
    RGB(179, 135, 255), C_WHITE,          RGB(255, 176, 0), C_WHITE,
};

typedef struct {
    uint8_t heard;                           /* the phone has answered hello, and is still there */
    uint8_t cc[NCC];
    char text[NTEXTS][TEXT_MAX + 1u];
    uint8_t light[NLIGHTS];                  /* the buttons, PLAY's green, the keys; see lights() */
    uint8_t curve[NCURVES][POINTS], has_curve[NCURVES];
    struck_t struck[NSTRUCK];                /* a ring, `last` the newest */
    uint32_t last;
    uint32_t hit_at[CHANNELS + 1u];          /* a channel's last note */
    uint8_t hit[CHANNELS + 1u];              /* and how hard it was */
} word_t;

/* the phone's word: written by the audio interrupt, copied by the main loop under plat_lock */
static word_t said;
static volatile uint32_t said_count;         /* the messages taken into it */
static struct {                              /* the text coming in, shown only once it has ended */
    uint32_t field, len;
    char text[TEXT_MAX + 1u];
} coming = {.field = NTEXTS};
static struct {                              /* and the curve */
    uint32_t len;
    uint8_t point[POINTS];
} drawing;

static struct {
    uint32_t keys, btn;                      /* held at the last input */
    word_t shown;                            /* the phone's word as the screen has it */
    uint32_t count;                          /* said_count when it was copied */
    uint32_t hello_at, word_at, sel_at;      /* the last hello, the phone's last word, SEL pressed (0 let go) */
    uint32_t start_at;                       /* when the start screen began to move */
    float light[NLIGHTS];                    /* how bright the lights are to the eye, 0 .. 1, on the way to their levels */
    uint32_t light_at;                       /* when they last moved */
    int32_t master;                          /* MASTER as last sent, 0 .. 4096; -1 not yet */
    int32_t battery;                         /* as last sent; -1 not yet */
    uint8_t started;                         /* the start screen is over */
    uint8_t waiting;                         /* the waiting screen is drawn */
    uint8_t linked, alone;                   /* a Bluetooth link is up; the screen waits for the phone */
} ui;

#define ROWS 14u                             /* of a landscape: how it was, the newest in front */

/* what is on the way to what the phone said, so nothing jumps */
static struct {
    uint32_t at, row_at, pair_at;            /* the last frame, the last row, the pair's last change */
    float curve[POINTS];
    uint8_t pair[NCURVES][POINTS];           /* two curves of one moment, however they came in */
    uint8_t row[ROWS + 1u][POINTS];
    float dial[NKNOBS], level, hold, cents, place;
    char note[TEXT_MAX + 1u];                /* the last one that was clear, and when */
    uint32_t note_at;
    float low, high;                         /* the notes in view */
    uint32_t hold_at;
    uint8_t dial_kind[NKNOBS];
    uint8_t moves;                           /* there is something to draw */
} motion;

/* what Bluetooth keeps. The address names the FM-1: its last four digits are the code of "FM-1 4C66" */
static struct plat_ble_rec ble;
