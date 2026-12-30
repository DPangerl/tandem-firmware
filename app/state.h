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

#define NTRACKS 8u
#define NROWS 4u

/* from the phone: the controllers on channel 16 */
enum {
    CC_HERE,                                 /* 1 the answer to hello, all of the state follows; 0 still here */
    CC_COLOR = 2,                            /* the screen's, one of COLORS */
    CC_BATCH,                                /* a batch's number, after it; answered with OUT_TAKEN once taken */
    CC_VIEW,                                 /* what the screen has, VIEW_* */
    CC_REC,                                  /* 0 not, 1 armed, 2 recording */
    CC_SCREEN = 7,                           /* the screen's brightness in quarters; 0 as it is */
    CC_PLACE,                                /* how far a recording is, 0 .. 127 */
    CC_PIECES,                               /* what a recording's ring is cut into, see MOST_BEATS */
    CC_LEVEL = 24,                           /* the output's peak: 127 full scale, 2 less a dB */
    CC_WARN,                                 /* 1: the line of what is so now is about something wrong */
    CC_KNOB,                                 /* the one a hand is on; 4 none */
    CC_CENTS,                                /* 64 + how far the output's note is off */
    CC_AT,                                   /* .. 31: where each knob stands, 0 .. 127 */
    CC_DIAL = CC_AT + NKNOBS,                /* .. 35: 0 none, 1 from its beginning, 2 from its middle, else one more than its options */
    CC_CLIP = 48,                            /* .. 79: the clips in view, track by track, CLIP_* */
    CC_ALONG = CC_CLIP + NTRACKS * NROWS,    /* .. 87: how far each track's clip is, 0 .. 127 */
    CC_TRACK = CC_ALONG + NTRACKS,           /* .. 95: TRACK_*, and 8 for each step of its colour */
    NCC = CC_TRACK + NTRACKS
};
enum { VIEW_KNOBS, VIEW_GRID, VIEW_RECORDING, VIEW_TUNER };
enum { CLIP_NONE, CLIP_RESTS, CLIP_PLAYS, CLIP_WAITS };
enum { TRACK_MUTED = 1, TRACK_OVER = 2, TRACK_OWN = 4, TRACK_NONE = 64 };

/* and its texts, on channel 15 */
enum {
    T_TITLE = 1,                             /* what a recording's number counts */
    T_COUNT,                                 /* the bars or beats of a recording */
    T_NAME,                                  /* .. 6: the knobs' names */
    T_VALUE = T_NAME + NKNOBS,               /* .. 10: what they are at this moment */
    T_UNIT = T_VALUE + NKNOBS,
    T_NOTE = T_UNIT + NKNOBS,                /* what the output plays, "A2" */
    T_STATS,                                 /* what is so now and good to know: "ARP OCT +1" */
    NTEXTS
};
#define TEXT_MAX 16u
#define TEXT_END 127u

/* and hits, on channel 14: AD n loud, one of track n, from 1 on, and the beat */
#define HIT_BAR 9u                           /* the channels a new bar and another beat come in on */
#define HIT_BEAT 10u
#define NHITS 11u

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
    uint32_t hit_at[NHITS];                  /* the last hit of each */
    uint8_t hit[NHITS];                      /* and how loud it was */
} word_t;

/* the phone's word: written by the audio interrupt, copied by the main loop under plat_lock */
static word_t said;
static volatile uint32_t said_count;         /* the messages taken into it */
static struct {                              /* the text coming in, shown only once it has ended */
    uint32_t field, len;
    char text[TEXT_MAX + 1u];
} coming = {.field = NTEXTS};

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

/* what is on the way to what the phone said, so nothing jumps */
static struct {
    uint32_t at;                             /* the last frame */
    float level, cents, place, along[NTRACKS], turned[NKNOBS], grip[NKNOBS];
    char note[TEXT_MAX + 1u];                /* the last one that was clear, and when */
    uint32_t note_at;
    uint8_t moves;                           /* there is something to draw */
} motion;

/* what Bluetooth keeps. The address names the FM-1: its last four digits are the code of "FM-1 4C66" */
static struct plat_ble_rec ble;
