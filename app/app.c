/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Daniel Pangerl */
/* The FM-1's half of the instrument: its keys, buttons, knobs, lights and screen. The phone is the other half and
 * holds the state. Everything touched here goes to the phone, and the phone says what the lights and the screen show
 * (docs/PROTOCOL.md). Nothing here knows what a track, a page or a sound is, and no sound is rendered.
 *
 * The audio interrupt takes the phone's messages into `said`; a frame copies that whole and draws it (screen.h). Part of
 * the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c is in scope. */
#include "fastmath.h"

#define NTRACKS 8u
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
    CC_TRACK,                                /* the selected one; 8 while the phone shows the tracks itself */
    CC_COLOR,                                /* the screen's, one of COLORS */
    CC_BATCH,                                /* a batch's number, after it; answered with OUT_TAKEN once taken */
    CC_VIEW,                                 /* what the screen has: the knobs, or a picture of the track's output */
    CC_REC,                                  /* 0 not, 1 armed, 2 recording */
    CC_BEAT,                                 /* the bar's beat, 1 .. 4; 0 stopped */
    CC_SCREEN,                               /* the screen's brightness in quarters; 0 as it is */
    CC_BOX,                                  /* .. 15: the tracks */
    CC_TINT = CC_BOX + NTRACKS,              /* .. 23: their colours */
    CC_LEVEL = CC_TINT + NTRACKS,            /* the output's peak: 127 full scale, 2 less a dB */
    CC_WARN,                                 /* what is wrong with it, bit WARN_* */
    CC_KNOB,                                 /* the one a hand is on; 4 none */
    CC_CENTS,                                /* 64 + how far the output's note is off */
    CC_DIAL,                                 /* .. 31: where the knobs are, 0 .. 127 */
    CC_KIND = CC_DIAL + NKNOBS,              /* .. 35: KIND_*, or one more than the options there are */
    NCC = CC_KIND + NKNOBS
};
enum { KIND_NONE, KIND_PLAIN, KIND_BIPOLAR };
enum { VIEW_KNOBS, VIEW_WAVE, VIEW_SPECTRUM, VIEW_LOUDNESS, VIEW_INPUT };
enum { WARN_OVER, WARN_PHASE, WARN_SUB, NWARN };
enum { BOX_EMPTY, BOX_CLIPS, BOX_PLAYING, BOX_MUTED, BOX_NONE };

/* and its texts, on channel 15 */
enum {
    T_TITLE = 1,                             /* the patch, or what else one works on */
    T_LENGTH,                                /* what a recording gets */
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

/* and its curves, on channel 14: what is heard, and what was before a knob was turned */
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

static const uint16_t COLORS[NTRACKS + 1u] = {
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
    uint32_t at, row_at, curve_at;           /* the last frame, the last row, the curve's last change */
    float curve[POINTS];
    uint8_t row[ROWS + 1u][POINTS];
    float dial[NKNOBS], level, hold, cents;
    float low, high;                         /* the notes in view */
    uint32_t hold_at;
    uint8_t dial_kind[NKNOBS];
    uint8_t moves;                           /* there is something to draw */
} motion;

/* what Bluetooth keeps. The address names the FM-1: its last four digits are the code of "FM-1 4C66" */
static struct plat_ble_rec ble;

/* ---- the code the phone finds this FM-1 by */

/* A new address with a new code. To a phone it is another FM-1, so whatever was paired with the old one is off */
static void make_code(void)
{
    uint32_t h = plat_ticks24() ^ (uint32_t)plat_dev_id() << 16 ^ plat_ms() * 2654435761u, i;
    uint8_t old[2] = {ble.addr[0], ble.addr[1]};
    memset(&ble, 0, sizeof ble);
    do
        for (i = 0; i < 6u; i++) {
            h = (h ^ h >> 15) * 2246822519u + 0x9E3779B9u;
            ble.addr[i] = (uint8_t)(h >> 24);
        }
    while (ble.addr[0] == old[0] && ble.addr[1] == old[1]);
    ble.addr[5] |= 0xC0u;                    /* a static random address */
    (void)app_ble_save(&ble);
}

static void code_text(char t[5])
{
    static const char HEX[] = "0123456789ABCDEF";
    t[0] = HEX[ble.addr[1] >> 4];
    t[1] = HEX[ble.addr[1] & 15u];
    t[2] = HEX[ble.addr[0] >> 4];
    t[3] = HEX[ble.addr[0] & 15u];
    t[4] = 0;
}

int app_ble_load(struct plat_ble_rec *r)
{
    if (plat_store_load(OBJ_BLE, &ble, sizeof ble) != (int)sizeof ble || ble.addr[5] >> 6 != 3u)
        make_code();
    *r = ble;
    return 1;
}

int app_ble_save(const struct plat_ble_rec *r)
{
    ble = *r;
    return plat_store_save(OBJ_BLE, &ble, sizeof ble);
}

/* ---- the phone's messages */

static void text_message(uint32_t d1, uint32_t d2)
{
    if (d1 < NTEXTS) {
        coming.field = d1;
        coming.len = 0;
    } else if (d1 == TEXT_END && d2 == coming.field && d2 < NTEXTS) {
        coming.text[coming.len] = 0;
        memcpy(said.text[d2], coming.text, coming.len + 1u);
        coming.field = NTEXTS;
    }
}

static void add_char(uint32_t c)
{
    if (c >= 32u && c < 127u && coming.len < TEXT_MAX)
        coming.text[coming.len++] = (char)c;
}

static void let_go(uint32_t note)
{
    uint32_t i;
    for (i = 0; i < NSTRUCK; i++)
        if (said.struck[i].loud && !said.struck[i].end && said.struck[i].note == note)
            said.struck[i].end = plat_ms() | 1u;
}

static void note_message(uint32_t note, uint32_t loud)
{
    let_go(note);
    if (loud) {
        said.last = (said.last + 1u) % NSTRUCK;
        said.struck[said.last] = (struck_t){.at = plat_ms(), .note = (uint8_t)note, .loud = (uint8_t)loud};
    }
}

/* a curve comes in two points at a time, and is shown once it is whole */
static void curve_message(uint32_t d1, uint32_t d2)
{
    if (d1 == CURVE_BEGIN) {
        drawing.len = 0;
    } else if (d1 == NOTES_CLEAR) {
        memset(said.struck, 0, sizeof said.struck);
    } else if (d2 < NCURVES) {
        if (d1 == CURVE_SHOW && drawing.len == POINTS)
            memcpy(said.curve[d2], drawing.point, POINTS);
        said.has_curve[d2] = d1 == CURVE_SHOW && drawing.len == POINTS;
        drawing.len = 0;
    }
}

static void receive(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (st == 0xBFu && d1 == CC_HERE) {
        if (d2) {
            memset(&said, 0, sizeof said);
            coming.field = NTEXTS;
            said.heard = 1;
        }
    } else if (!said.heard) {
        return;
    } else if (st == 0xBFu && d1 < NCC) {
        if (d1 == CC_VIEW && d2 != said.cc[d1]) {
            memset(said.has_curve, 0, sizeof said.has_curve);
            memset(said.struck, 0, sizeof said.struck);
            memset(said.hit, 0, sizeof said.hit);
        }
        said.cc[d1] = (uint8_t)d2;
    } else if (st == 0x9Fu && d1 - KEY_NOTE < NKEYS) {
        said.light[NB + 1u + d1 - KEY_NOTE] = (uint8_t)d2;
    } else if (st == 0x9Eu && d1 <= NB) {
        said.light[d1] = (uint8_t)d2;
    } else if (st == 0xBEu) {
        text_message(d1, d2);
    } else if (st == 0x9Du) {
        note_message(d1, d2);
    } else if (st == 0xADu && d1 - 1u < CHANNELS) {
        said.hit_at[d1] = plat_ms();
        said.hit[d1] = (uint8_t)d2;
    } else if (st == 0xBDu) {
        curve_message(d1, d2);
    } else if (st == 0xEDu) {
        if (drawing.len + 2u <= POINTS) {
            drawing.point[drawing.len++] = (uint8_t)d1;
            drawing.point[drawing.len++] = (uint8_t)d2;
        }
    } else if (st == 0xEEu) {
        add_char(d1);
        add_char(d2);
    } else {
        return;                              /* a computer on USB may send anything */
    }
    said_count++;
}

static void send(uint32_t status, uint32_t d1, uint32_t d2)
{
    plat_midi_send(status >> 4 | status << 8 | d1 << 16 | d2 << 24, TO_USB | TO_BLE);
}

/* a keyboard's or sequencer's message goes on to the phone behind a word of where it is from, or neither does. Not the
 * clock: over Bluetooth it would come in bunches */
static void from_jack(uint32_t pkt)
{
    uint32_t status = pkt >> 8 & 0xFFu;
    if (!said.heard || status < 0x80u || status >= 0xF0u || plat_midi_out_room(TO_USB | TO_BLE) < 2u)
        return;
    send(0xBFu, OUT_JACK, 1);
    plat_midi_send(pkt, TO_USB | TO_BLE);
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, i;
    int port;
    (void)master_q12;
    while (plat_midi_in(&pkt, &port))
        if (port == PORT_TRS)
            from_jack(pkt);
        else
            receive((pkt >> 8) & 0xFFu, (pkt >> 16) & 0x7Fu, (pkt >> 24) & 0x7Fu);
    for (i = 0; i < 2u * n; i++)
        lr[i] = 0;
}

void app_panic(void) {}
void app_init(void) {}

void app_say(const char *a, const char *b)
{
    (void)a;
    (void)b;
}

/* ---- to the phone */

#define MASTER_STEP 24                       /* less is the pot's noise: 32 are a step of 127 */

static void send_state(void)
{
    int32_t master = (int32_t)plat_master(), battery = plat_battery();
    if (!ui.shown.heard) {
        ui.master = -1;                      /* to be said once the phone has answered */
        ui.battery = -1;
        return;
    }
    if (ui.master < 0 || master - ui.master > MASTER_STEP || ui.master - master > MASTER_STEP
        || (master != ui.master && (master == 0 || master == 4096))) {
        ui.master = master;
        send(0xBFu, OUT_MASTER, (uint32_t)(master * 127 + 2048) / 4096u);
    }
    if (battery >= 0 && battery != ui.battery) {
        ui.battery = battery;
        motion.moves = 1;
        send(0xBFu, OUT_BATTERY, (uint32_t)battery);
    }
}

#define PULSE_MS 1000u
#define BREATH_MS 2000u
#define BREATH 0.45f                         /* how far a breath goes down */
#define RISE_MS 30.0f                        /* a light from dark to bright, and back */
#define FALL_MS 180.0f

/* the phone's word for a light, as bright as it is to the eye: 0 .. 3 off, faint, half, bright; 16 + a + 4 b goes
 * smoothly between a and b of those; 32 is bright and breathes; 64 .. 127 any brightness */
static float light_target(uint32_t v, float wave, float breath)
{
    static const float LEVEL[4] = {0.0f, 0.18f, 0.6f, 1.0f};
    if (v & 64u)
        return (float)(v & 63u) / 63.0f;
    if (v & 32u)
        return 1.0f - BREATH + BREATH * breath;
    if (v & 16u)
        return LEVEL[v >> 2 & 3u] + (LEVEL[v & 3u] - LEVEL[v >> 2 & 3u]) * wave;
    return LEVEL[v & 3u];
}

/* the eye sees about the square root; close to dark a light would flicker, and only the glow is left */
#define GLOW_LEVEL 32.0f                     /* what the glow under it adds */
#define LEAST_LEVEL 64.0f

static uint16_t light_level(float x)
{
    float lit = x * x * ((float)PLAT_LIGHT_FULL + GLOW_LEVEL);
    if (lit < GLOW_LEVEL / 2.0f)
        return 0;
    lit -= GLOW_LEVEL;
    return (uint16_t)(PLAT_LIGHT_GLOW | (lit < LEAST_LEVEL ? 0u : (uint32_t)(lit + 0.5f)));
}

/* 1 .. 0 .. 1 */
static float wave_of(uint32_t now, uint32_t period)
{
    return 0.5f + 0.5f * fm_cosf(2.0f * FM_PI * (float)(now % period) / (float)period);
}

static void lights(void)
{
    uint16_t levels[NLIGHTS];
    uint32_t i, now = plat_ms(), passed = now - ui.light_at;
    float wave = wave_of(now, PULSE_MS), breath = wave_of(now, BREATH_MS);
    if (passed < 4u)
        return;
    ui.light_at = now;
    for (i = 0; i < NLIGHTS; i++) {
        uint32_t v = ui.shown.heard ? ui.shown.light[i] : i == B_SEL ? 2u : 0u;
        float to = light_target(v, wave, breath), left = to - ui.light[i],
              step = (float)passed / (left > 0.0f ? RISE_MS : FALL_MS);
        ui.light[i] = fm_fabsf(left) <= step ? to : ui.light[i] + (left > 0.0f ? step : -step);
        levels[i] = light_level(ui.light[i]);
    }
    plat_light_levels(levels);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    keys = plat_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit))
            send(0x90u, KEY_NOTE + k, KEY_VELOCITY);
        else if (!(keys & bit) && (ui.keys & bit))
            send(0x80u, KEY_NOTE + k, 0);
    }
    if ((btn ^ ui.btn) & 1u << B_SEL)
        ui.sel_at = (btn & 1u << B_SEL) ? plat_ms() | 1u : 0u;
    for (k = 0; k < NB; k++)
        if ((btn ^ ui.btn) >> k & 1u)
            send(0xBFu, OUT_BUTTON + k, (btn >> k & 1u) ? 127u : 0u);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            send(0xBFu, OUT_ENCODER + k, (uint32_t)(64 + clamp(e, -63, 63)));
    ui.keys = keys;
    ui.btn = btn;
    send_state();
    lights();
}

void app_input_only(void) { input(); }

/* A phone on the cable learns by the code which one to link by Bluetooth */
static void hello(void)
{
    static const uint8_t PLACE[4] = {1, 1, 0, 0};
    uint32_t i;
    for (i = 0; i < 4u; i++)
        plat_midi_send(0xBu | 0xBFu << 8 | (OUT_CODE + i) << 16 | (uint32_t)(ble.addr[PLACE[i]] >> (i & 1u ? 0 : 4) & 15) << 24, TO_USB);
    send(0xBFu, OUT_HELLO, 1);
    ui.hello_at = plat_ms();
}

/* what the phone said is void */
static void forget(void)
{
    uint32_t f = plat_lock();
    memset(&said, 0, sizeof said);
    coming.field = NTEXTS;
    said_count++;
    plat_unlock(f);
}

/* Hello when a link comes up, and on until the phone answers. A phone whose app has died can keep the link up, so its
 * silence counts as well as a link lost */
static void link_poll(void)
{
    uint8_t linked = plat_ble_connected() != 0;
    if (linked != ui.linked) {
        ui.linked = linked;
        if (linked)
            hello();
        else
            forget();
        if (ui.alone)
            ui.waiting = 0;
    }
    if (ui.shown.heard && plat_ms() - ui.word_at >= LOST_MS)
        forget();
    if (!ui.shown.heard && plat_ms() - ui.hello_at >= HELLO_MS)
        hello();
}

/* ---- drawing */

static int same_text(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

#include "draw.h"
#include "screen.h"

#define CODE_H 38

/* twice as large, centred */
static void draw_code(int32_t y)
{
    char code[5];
    int32_t w, px, py;
    code_text(code);
    w = 2 * text_w(&FONT_L, code);
    cv_begin(w, 2 * CODE_H, C_BLACK);
    cv_text(0, 0, &FONT_L, code, C_WHITE);
    for (py = 2 * CODE_H - 1; py >= 0; py--)           /* from the end: a pixel is read before it is drawn over */
        for (px = w - 1; px >= 0; px--)
            cv_px[py * w + px] = cv_px[py / 2 * w + px / 2];
    cv_blit((uint32_t)(240 - w) / 2u, y);
}

static void draw_line(int32_t y, const char *s, uint16_t c)
{
    cv_begin(WIDE, 15, C_BLACK);
    cv_text((WIDE - text_w(&FONT_XS, s)) / 2, 0, &FONT_XS, s, c);
    cv_blit(EDGE, y);
}

/* a block of the mark in its row, the rest of the row black: nothing is drawn twice, so nothing flickers */
static void draw_block(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    if (x > 0)
        lcd_fill(0, (uint32_t)y, (uint32_t)x, (uint32_t)h, C_BLACK);
    lcd_fill((uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, c);
    if (x + w < 240)
        lcd_fill((uint32_t)(x + w), (uint32_t)y, (uint32_t)(240 - x - w), (uint32_t)h, C_BLACK);
}

/* the T of Tandem: the phone lies on the FM-1. The numbers are those of Tools/Brand/build.py */
static void draw_mark(int32_t apart)
{
    draw_block(60 - apart, 40, 120, 50, COLORS[0]);
    draw_block(95 + apart, 96, 50, 64, COLORS[1]);
}

void app_splash(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_mark(60);
}

/* the two halves slide together, then the name; 0 once it is over */
static int start_screen(void)
{
    static int32_t drawn = 60;
    uint32_t t = plat_ms() - ui.start_at, left = t < SLIDE_MS ? SLIDE_MS - t : 0u;
    int32_t apart = (int32_t)(60u * left / SLIDE_MS * left / SLIDE_MS);
    if (apart != drawn) {
        draw_mark(apart);
        drawn = apart;
        if (!apart) {
            cv_begin(WIDE, 38, C_BLACK);
            cv_text((WIDE - text_w(&FONT_L, APP_NAME)) / 2, 0, &FONT_L, APP_NAME, C_WHITE);
            cv_blit(EDGE, 180);
        }
    }
    return t < START_MS;
}

/* the phone is not there */
static void draw_alone(void)
{
    draw_line(20, ui.linked ? "connected, app not answering" : "open the app on your phone", C_WHITE);
    draw_line(66, "FM-1", C_LABEL);
    draw_code(84);
    draw_line(200, "hold SEL for a new code", C_LABEL);
}

/* the phone's word as it is now, whole, and what of the screen it changes */
static void take_word(void)
{
    static word_t now;
    uint32_t f, i;
    if (ui.count == said_count)
        return;
    f = plat_lock();
    now = said;
    ui.count = said_count;
    plat_unlock(f);
    ui.word_at = plat_ms();
    if (now.cc[CC_BATCH] && now.cc[CC_BATCH] != ui.shown.cc[CC_BATCH])
        send(0xBFu, OUT_TAKEN, now.cc[CC_BATCH]);
    if (now.cc[CC_SCREEN])
        plat_backlight(now.cc[CC_SCREEN] * PLAT_BACKLIGHT_MIN);
    for (i = 0; i < NCC; i++)
        motion.moves |= i != CC_BATCH && now.cc[i] != ui.shown.cc[i];
    for (i = 0; i < NTEXTS; i++)
        motion.moves |= !same_text(now.text[i], ui.shown.text[i]);
    for (i = 0; i < NCURVES; i++)
        if (now.has_curve[i] != ui.shown.has_curve[i] || memcmp(now.curve[i], ui.shown.curve[i], POINTS)) {
            motion.moves = 1;
            motion.curve_at = ui.word_at;
        }
    motion.moves |= now.last != ui.shown.last || memcmp(now.hit_at, ui.shown.hit_at, sizeof now.hit_at);
    i = now.cc[CC_VIEW] != ui.shown.cc[CC_VIEW];
    ui.shown = now;
    if (i)
        motion_clear();
}

void app_ui_init(void)
{
    struct plat_ble_rec r;
    app_ble_load(&r);                        /* the code shows with Bluetooth off as well */
    if (!ui.started)
        ui.start_at = plat_ms();
    ui.alone = 0;                            /* the first frame clears the screen and draws it all */
    ui.shown.heard = 0;
    draw_init();
    ui.btn = plat_buttons();                 /* SEL still held from the last code makes no other */
    ui.sel_at = 0;
    ui.count = said_count - 1u;
    hello();
}

void app_frame(void)
{
    input();
    link_poll();
    take_word();
    if (!ui.started) {
        if (start_screen())
            return;
        ui.started = 1;
        ui.alone = ui.shown.heard;           /* clears the screen and draws it all */
    }
    if (ui.alone == ui.shown.heard) {        /* the phone's first word, or the link lost */
        ui.alone = !ui.shown.heard;
        ui.waiting = 0;
        motion_clear();
        motion.moves = page_whole = 1;
        lcd_fill(0, 0, SCREEN, SCREEN, C_BLACK);
    }
    if (ui.alone) {
        if (!ui.waiting)
            draw_alone();
        ui.waiting = 1;
        if (ui.sel_at && plat_ms() - ui.sel_at >= CODE_MS) {
            make_code();
            plat_restart();                  /* Bluetooth takes an address only at its start */
        }
        return;
    }
    draw_screen();
}

#ifdef PLAT_HOST
static int text_fails;

int app_expect(const char *what, int *got)
{
    if (!strncmp(what, "light", 5)) {        /* lightN: how bright light N is now, 0 .. 100 */
        *got = (int)(ui.light[atoi(what + 5) % (int)NLIGHTS] * 100.0f + 0.5f);
        return 1;
    }
    if (!strncmp(what, "phone", 5))          /* phoneN: controller N as the screen has it */
        *got = ui.shown.cc[atoi(what + 5) % (int)NCC];
    else if (!strcmp(what, "heard"))
        *got = ui.shown.heard;
    else if (!strcmp(what, "code"))
        *got = ble.addr[1] << 8 | ble.addr[0];
    else
        return 0;
    return 1;
}

/* "text N WORDS": the phone's messages for text N. "expect_text N WORDS": the screen has it */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    char words[TEXT_MAX + 2u] = "";
    uint32_t n = (uint32_t)atoi(a), i;
    (void)b, (void)c, (void)d;
    if (strcmp(cmd, "text") && strcmp(cmd, "expect_text"))
        return 0;
    sscanf(plat_host_line, "%*s %*s %12[^\n]", words);
    if (cmd[0] == 'e') {
        int same = n < NTEXTS && same_text(ui.shown.text[n], words);
        printf("%s text %u \"%s\"\n", same ? "  ok" : "FAIL", (unsigned)n, words);
        text_fails += !same;
        return 1;
    }
    receive(0xBEu, n, 0);
    for (i = 0; i < strlen(words); i += 2u)
        receive(0xEEu, (uint8_t)words[i], (uint8_t)words[i + 1u]);
    receive(0xBEu, TEXT_END, n);
    return 1;
}

int app_host_fails(void) { return text_fails; }
#endif
