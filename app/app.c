/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Daniel Pangerl */
/* The FM-1's half of the instrument: its keys, buttons, knobs, lights and screen. The phone is the other half and
 * holds the state. Everything touched here goes to the phone, and the phone says what the lights and the screen show
 * (docs/PROTOCOL.md). Nothing here knows what a track, a page or a sound is, and no sound is rendered.
 *
 * The audio interrupt takes the phone's messages into `said`; a frame copies that whole and draws the pieces of the
 * screen that differ. Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c is in
 * scope. */
#include "fastmath.h"

#define NTRACKS 8u
#define NKNOBS 4u
#define KEY_NOTE 53u
#define HELLO_MS 1000u                       /* hello again, until the phone answers */
#define LOST_MS 2500u                        /* a phone silent this long is gone: it says something each half second */
#define START_MS 900u                        /* the start screen, once the app runs */
#define SLIDE_MS 350u                        /* its two halves coming together */
#define CODE_MS 1000u                        /* SEL held this long makes a new code */
#define LARGE_MS 1000u                       /* what PRESET or ALGO came to stands large this long */
#define TURNED_MS 1000u                      /* the phone answers a turn within this */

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
    CC_TRACK,
    CC_COLOR,                                /* the knobs': 0 .. 7 a track's, 8 white */
    CC_BATCH,                                /* a batch's number, after it; answered with OUT_TAKEN once taken */
    CC_REC = 5,                              /* 0 not, 1 armed, 2 recording */
    CC_BEAT,                                 /* the bar's beat, 1 .. 4; 0 stopped */
    CC_SCREEN,                               /* the screen's brightness in quarters; 0 as it is */
    CC_KNOB = 16,                            /* .. 19: the positions, 0 .. 127 */
    CC_KNOB_KIND = 20,                       /* .. 23 */
    CC_BOX = 24,                             /* .. 31: the tracks' boxes */
    NCC = CC_BOX + NTRACKS
};
enum { KNOB_NONE, KNOB_PLAIN, KNOB_BIPOLAR };
enum { BOX_EMPTY, BOX_CLIPS, BOX_PLAYING, BOX_MUTED, BOX_NONE };

/* and its texts, on channel 15 */
enum {
    T_TITLE = 1,                             /* what one works on */
    T_MODE,                                  /* what a finger on the phone does, or what the keys play */
    T_NAME,                                  /* .. 6: the knobs' names */
    T_VALUE = T_NAME + NKNOBS,               /* .. 10: their values */
    T_COLUMNS = T_VALUE + NKNOBS,            /* the clips' columns shown, "1-4" */
    T_LENGTH,                                /* what a recording gets */
    T_TEMPO,
    T_PRESET,                                /* the name of what PRESET holds */
    T_ALGO,                                  /* the name of the 4 values ALGO holds */
    NTEXTS
};
#define TEXT_MAX 16u
#define TEXT_END 127u

#define C_RULE RGB(51, 51, 51)
#define C_LABEL RGB(140, 140, 140)
#define C_REC RGB(255, 40, 40)
#define C_QUIET RGB(82, 82, 82)              /* a dial's ring */

static const uint16_t COLORS[NTRACKS + 1u] = {
    RGB(255, 74, 28),   RGB(230, 255, 0), RGB(0, 217, 255), RGB(255, 46, 148), RGB(77, 255, 107),
    RGB(179, 135, 255), C_WHITE,          RGB(255, 176, 0), C_WHITE,
};

typedef struct {
    uint8_t heard;                           /* the phone has answered hello, and is still there */
    uint8_t cc[NCC];
    char text[NTEXTS][TEXT_MAX + 1u];
    uint8_t light[NLIGHTS];                  /* the buttons, PLAY's green, the keys; see lights() */
} word_t;

/* the phone's word: written by the audio interrupt, copied by the main loop under plat_lock */
static word_t said;
static volatile uint32_t said_count;         /* the messages taken into it */
static struct {                              /* the text coming in, shown only once it has ended */
    uint32_t field, len;
    char text[TEXT_MAX + 1u];
} coming = {.field = NTEXTS};

/* the pieces of the screen, each drawn on its own, in this order: what a hand is on comes first */
enum {
    P_LARGE,                                 /* over the knobs' pieces, in place of them */
    P_KNOB,
    P_VALUE = P_KNOB + NKNOBS,
    P_NAME = P_VALUE + NKNOBS,
    P_HINT = P_NAME + NKNOBS,
    P_TITLE,
    P_BOXES,
    P_META,
    NPIECES
};
#define ALL_PIECES ((1u << NPIECES) - 1u)
#define KNOB_PIECES ((1u << P_HINT) - (1u << P_KNOB))

static struct {
    uint32_t keys, btn;                      /* held at the last input */
    word_t shown;                            /* the phone's word as the screen has it */
    uint32_t count;                          /* said_count when it was copied */
    uint32_t redraw;                         /* bit P_* */
    uint32_t hello_at, word_at, sel_at;      /* the last hello, the phone's last word, SEL pressed (0 let go) */
    uint32_t start_at;                       /* when the start screen began to move */
    float dial[NKNOBS];                      /* where the dials' pointers are, 0 .. 1, on the way to their values */
    float light[NLIGHTS];                    /* how bright the lights are to the eye, 0 .. 1, on the way to their levels */
    uint32_t light_at, press_at;             /* when they last moved, and the pressure was last sent */
    int32_t master;                          /* MASTER as last sent, 0 .. 4096; -1 not yet */
    int32_t battery;                         /* as last sent; -1 not yet */
    uint8_t press;                           /* how hard the hardest key is held, as last sent */
    float box_x;                             /* where the selected track's block is, on the way to its box */
    uint32_t turned, turned_at;              /* the dial turned last, EN_*, and when; NE none */
    uint32_t named, named_at;                /* the text that is to stand large, and since when; 0 none */
    uint32_t large;                          /* the one that does */
    uint8_t started;                         /* the start screen is over */
    uint8_t linked, alone;                   /* a Bluetooth link is up; the screen waits for the phone */
} ui;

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
        said.cc[d1] = (uint8_t)d2;
    } else if (st == 0x9Fu && d1 - KEY_NOTE < NKEYS) {
        said.light[NB + 1u + d1 - KEY_NOTE] = (uint8_t)d2;
    } else if (st == 0x9Eu && d1 <= NB) {
        said.light[d1] = (uint8_t)d2;
    } else if (st == 0xBEu) {
        text_message(d1, d2);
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

#define PRESS_MS 12u                         /* the pressure goes out this often at most */
#define MASTER_STEP 24                       /* less is the pot's noise: 32 are a step of 127 */

/* how hard the hardest of the held keys is pressed. The top seven cannot tell */
static void send_pressure(uint32_t keys)
{
    uint32_t k, most = 0, now = plat_ms();
    for (k = 0; k < NKEYS; k++)
        if (keys >> k & 1u && touch_pressure(k) > most)
            most = touch_pressure(k);
    if (now - ui.press_at < PRESS_MS || most == ui.press
        || (most && most + 1u >= ui.press && most <= ui.press + 1u))           /* a step alone is noise */
        return;
    ui.press = (uint8_t)most;
    ui.press_at = now;
    send(0xD0u, most, 0);
}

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
        ui.redraw |= 1u << P_META;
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

/* a dial is turned, or NE: a button pressed. A name stands large only by its own dial, and the next thing touched has the
 * knobs back */
static void hand_on(uint32_t dial)
{
    if (dial != ui.turned)
        ui.named = 0;
    ui.turned = dial;
    ui.turned_at = plat_ms();
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit))
            send(0x90u, KEY_NOTE + k, touch_vel(k));
        else if (!(keys & bit) && (ui.keys & bit))
            send(0x80u, KEY_NOTE + k, 0);
    }
    if ((btn ^ ui.btn) & 1u << B_SEL)
        ui.sel_at = (btn & 1u << B_SEL) ? plat_ms() | 1u : 0u;
    for (k = 0; k < NB; k++)
        if ((btn ^ ui.btn) >> k & 1u)
            send(0xBFu, OUT_BUTTON + k, (btn >> k & 1u) ? 127u : 0u);
    if (btn & ~ui.btn)
        hand_on(NE);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0) {
            send(0xBFu, OUT_ENCODER + k, (uint32_t)(64 + clamp(e, -63, 63)));
            hand_on(k);
        }
    ui.keys = keys;
    ui.btn = btn;
    send_pressure(keys);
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
            ui.redraw = ALL_PIECES;
    }
    if (ui.shown.heard && plat_ms() - ui.word_at >= LOST_MS)
        forget();
    if (!ui.shown.heard && plat_ms() - ui.hello_at >= HELLO_MS)
        hello();
}

/* ---- drawing */

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

/* a name, in capitals as on the phone */
static const char *name_text(const char *s)
{
    static char t[TEXT_MAX + 1u];
    uint32_t i;
    for (i = 0; i < TEXT_MAX && s[i]; i++)
        t[i] = upper(s[i]);
    t[i] = 0;
    return t;
}

static int same_text(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* the first of the large, the middle and the small letters that has room for it */
static const felucca_font_t *fitting(const felucca_font_t *f, const char *s, int32_t w)
{
    static const felucca_font_t *const SMALLER[] = {&FONT_M, &FONT_B, &FONT_XS};
    uint32_t i;
    for (i = 0; i < 3u && text_w(f, s) > w; i++)
        if (SMALLER[i]->h < f->h)
            f = SMALLER[i];
    return f;
}

static void frame_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
}

/* the page in columns of 57, one a knob, 6 from the edges. From the top: what one works on, the tempo's line, the tracks,
 * the knobs, and under the rule what PRESET and ALGO hold */
#define EDGE 6
#define WIDE 228
#define COLUMN 57
#define CELL 54                              /* what a column shows, 3 apart */
#define TITLE_Y 5
#define META_Y 33
#define BOXES_Y 53
#define NAME_Y 82
#define DIAL_Y 106
#define VALUE_Y 158
#define DIAL_H 48
#define BOX_STEP 28.6f                       /* from a track's box to the next */
#define BOX_W 28
#define BOX_H 22

#define FOOT_Y 193
#define ALGO_X 144                           /* the foot's halves: PRESET's name has 12 characters, ALGO's 8 */
#define MODE_W 50
#define REC_X 72
#define REC_W 48

static uint16_t color(void) { return COLORS[ui.shown.cc[CC_COLOR] > NTRACKS ? NTRACKS : ui.shown.cc[CC_COLOR]]; }

/* how far round a dial a point is, 0 .. 1 over its 270 degrees; its gap at the bottom counts as before 0 or past 1 */
static float dial_place(float x, float y)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), q = ax > ay ? ay / ax : ax / ay, a;
    a = q * (0.97239411f - 0.19194795f * q * q);       /* atan to 0.005: a tenth of a pixel here */
    if (ay > ax)
        a = FM_PI / 2.0f - a;                          /* now from the horizontal, 0 .. pi/2 */
    a = x < 0.0f ? (y > 0.0f ? -a : a) : (y > 0.0f ? FM_PI + a : FM_PI - a);     /* clockwise from the left */
    return (a + FM_PI / 4.0f) / (1.5f * FM_PI);
}

static float covered(float inside) { return fm_clampf(inside + 0.5f, 0.0f, 1.0f); }

static uint16_t mixed(uint16_t from, uint16_t to, float a)
{
    int32_t k = (int32_t)(a * 32.0f + 0.5f), r = from >> 11, g = from >> 5 & 63, b = from & 31;
    r += ((to >> 11) - r) * k / 32;
    g += ((to >> 5 & 63) - g) * k / 32;
    b += ((to & 31) - b) * k / 32;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* the phone's dial (NeonRotary): a hairline ring open at the bottom, an arc up to the value, bipolar from the top, and
 * a pointer */
static void draw_knob(uint32_t i)
{
    static const float OUTER = 25.5f, THICK = 4.0f;
    uint32_t kind = ui.shown.cc[CC_KNOB_KIND + i];
    float at = ui.dial[i], from = kind == KNOB_BIPOLAR ? fm_minf(at, 0.5f) : 0.0f,
          to = kind == KNOB_BIPOLAR ? fm_maxf(at, 0.5f) : at, turn = (0.75f + 1.5f * at) * FM_PI,
          px = fm_cosf(turn), py = fm_sinf(turn);
    uint16_t tint = color();
    int32_t x, y;
    cv_begin(CELL, DIAL_H, C_BLACK);
    for (y = 0; kind != KNOB_NONE && y < DIAL_H; y++)
        for (x = 0; x < CELL; x++) {
            float dx = (float)x + 0.5f - CELL / 2, dy = (float)y + 0.5f - OUTER - 0.5f, d2 = dx * dx + dy * dy, d,
                  along = dx * px + dy * py, aside = fm_fabsf(dx * py - dy * px);
            uint16_t c = C_BLACK;
            if (d2 > (OUTER + 1.0f) * (OUTER + 1.0f))
                continue;
            if (d2 > (OUTER - THICK - 1.0f) * (OUTER - THICK - 1.0f)) {
                float place = dial_place(dx, dy), length = 1.5f * FM_PI * OUTER;       /* of the ring, in pixels */
                d = fm_sqrtf(d2);
                c = mixed(c, C_QUIET, covered(OUTER - d) * covered(d - OUTER + 1.0f)
                                          * covered(place * length) * covered((1.0f - place) * length));
                c = mixed(c, tint, covered(OUTER - d) * covered(d - OUTER + THICK)
                                       * covered((place - from) * length) * covered((to - place) * length));
            }
            c = mixed(c, C_WHITE, covered(along - 6.0f) * covered(OUTER - THICK - 2.0f - along) * covered(1.1f - aside));
            if (c != C_BLACK)
                cv_pset(x, y, c);
        }
    cv_blit(EDGE + i * COLUMN, DIAL_Y);
}

/* the number as large as it fits, its unit small beside it */
static void draw_value(uint32_t i)
{
    char number[TEXT_MAX + 1u];
    const char *unit = "";
    const felucca_font_t *f;
    uint32_t n;
    int32_t x, unit_w;
    memcpy(number, ui.shown.text[T_VALUE + i], sizeof number);
    for (n = 0; number[n]; n++)
        if (number[n] == ' ' && n && number[n - 1u] >= '0' && number[n - 1u] <= '9') {
            number[n] = 0;
            unit = &number[n + 1u];
            break;
        }
    unit_w = *unit ? 2 + text_w(&FONT_XS, unit) : 0;
    f = fitting(&FONT_M, number, COLUMN - 1 - unit_w);
    cv_begin(COLUMN, 26, C_BLACK);
    if (ui.shown.cc[CC_KNOB_KIND + i] != KNOB_NONE) {
        x = cv_text(0, f == &FONT_M ? 0 : f == &FONT_B ? 4 : 9, f, number, C_WHITE);
        cv_text(x + 2, 9, &FONT_XS, unit, C_LABEL);
    }
    cv_blit(EDGE + i * COLUMN, VALUE_Y);
}

/* over its dial: what a knob turns is said nowhere else */
static void draw_name(uint32_t i)
{
    const char *name = name_text(ui.shown.text[T_NAME + i]);
    const felucca_font_t *f = fitting(&FONT_B, name, CELL);
    cv_begin(COLUMN, 22, C_BLACK);
    if (ui.shown.cc[CC_KNOB_KIND + i] != KNOB_NONE)
        cv_text(0, f == &FONT_B ? 0 : 5, f, f == &FONT_B ? name : ui.shown.text[T_NAME + i], C_WHITE);
    cv_blit(EDGE + i * COLUMN, NAME_Y);
}

/* the tracks there are as numbered boxes: the selected one filled, the block sliding there. One that plays has the bar's 4
 * beats under its number, the one now bright */
static void draw_boxes(void)
{
    uint32_t i, k, beat = ui.shown.cc[CC_BEAT], track = ui.shown.cc[CC_TRACK] % NTRACKS;
    int32_t block = (int32_t)(ui.box_x + 0.5f);
    cv_begin(WIDE + 1, BOX_H, C_BLACK);
    for (i = 0; i < NTRACKS; i++)
        if (ui.shown.cc[CC_BOX + i] != BOX_NONE)
            frame_rect((int32_t)((float)i * BOX_STEP), 0, BOX_W + 1, BOX_H, C_RULE);
    cv_rect(block, 0, BOX_W + 1, BOX_H, COLORS[track]);
    for (i = 0; i < NTRACKS; i++) {
        uint32_t state = ui.shown.cc[CC_BOX + i];
        int32_t x = (int32_t)((float)i * BOX_STEP), mid = x + BOX_W / 2;
        uint32_t on = mid >= block && mid <= block + BOX_W;
        uint16_t ink = on ? C_BLACK : state == BOX_EMPTY || state == BOX_MUTED ? C_LABEL : COLORS[i];
        char t[2] = {(char)('1' + i), 0};
        if (state == BOX_NONE)
            continue;
        cv_text(x + (BOX_W + 1 - text_w(&FONT_B, t)) / 2, state == BOX_PLAYING ? -1 : 1, &FONT_B, t, ink);
        if (state == BOX_PLAYING)
            for (k = 0; k < 4u; k++)
                cv_rect(x + 4 + (int32_t)k * 6, 17, 4, 3,
                        k + 1u == beat ? ink : mixed(on ? COLORS[track] : C_BLACK, ink, 0.35f));
        else if (state == BOX_MUTED)
            cv_line(x + 2, 19, x + 26, 2, ink);
    }
    cv_blit(EDGE, BOXES_Y);
}

#define BATTERY_W 17

/* three blocks in a frame, red when the last one is gone; all of them on the cable */
static void draw_battery(int32_t x, int32_t y)
{
    uint16_t c = ui.battery ? C_LABEL : C_REC;
    int32_t i;
    if (ui.battery < 0)
        return;
    frame_rect(x, y, 15, 9, c);
    cv_rect(x + 15, y + 3, 2, 3, c);
    for (i = 0; i < 3 && i < ui.battery; i++)
        cv_rect(x + 2 + i * 4, y + 2, 3, 5, c);
}

/* what one works on in its track's colour, and what a finger on the phone does while that is not playing */
static void draw_title(void)
{
    const char *mode = ui.shown.text[T_MODE], *title = name_text(ui.shown.text[T_TITLE]);
    int32_t on = *mode && !same_text(mode, "keys") && !same_text(mode, "pads");
    const felucca_font_t *f = fitting(&FONT_M, title, on ? WIDE - MODE_W - 6 : WIDE);
    cv_begin(WIDE, 26, C_BLACK);
    cv_text(0, (25 - f->h) / 2, f, title, color());
    if (on) {
        cv_rect(WIDE - MODE_W, 3, MODE_W, 19, C_WHITE);
        cv_text(WIDE - (MODE_W + text_w(&FONT_XS, mode)) / 2, 5, &FONT_XS, mode, C_BLACK);
    }
    cv_blit(EDGE, TITLE_Y);
}

/* a recording and the length it gets: framed while armed, filled while it runs */
static void draw_rec(void)
{
    const char *length = ui.shown.text[T_LENGTH];
    uint32_t rec = ui.shown.cc[CC_REC];
    uint16_t ink = rec > 1u ? C_BLACK : C_REC;
    int32_t x, length_w = *length >= '0' && *length <= '9' ? 6 + text_w(&FONT_XS, length) : 0;
    if (!rec)
        return;
    if (rec > 1u)
        cv_rect(REC_X, 0, REC_W, 15, C_REC);
    else
        frame_rect(REC_X, 0, REC_W, 15, C_REC);
    x = cv_text(REC_X + (REC_W - text_w(&FONT_XS, "rec") - length_w) / 2, 1, &FONT_XS, "rec", ink);
    if (length_w)
        cv_text(x + 6, 1, &FONT_XS, length, ink);
}

/* the tempo, a recording, the clips' columns shown and the battery */
static void draw_meta(void)
{
    const char *tempo = ui.shown.text[T_TEMPO], *columns = ui.shown.text[T_COLUMNS];
    int32_t x;
    cv_begin(WIDE, 15, C_BLACK);
    if (*tempo)
        cv_text(cv_text(0, 1, &FONT_XS, tempo, C_WHITE) + 3, 1, &FONT_XS, "bpm", C_LABEL);
    draw_rec();
    if (*columns) {
        x = WIDE - BATTERY_W - 8 - text_w(&FONT_XS, columns);
        cv_text(x, 1, &FONT_XS, columns, C_WHITE);
        cv_text(x - 5 - text_w(&FONT_XS, "clips"), 1, &FONT_XS, "clips", C_LABEL);
    }
    draw_battery(WIDE - BATTERY_W, 3);
    cv_blit(EDGE, META_Y);
}

static void draw_held(int32_t x, int32_t w, const char *dial, const char *text)
{
    const char *name = name_text(text);
    const felucca_font_t *f = fitting(&FONT_B, name, w);
    if (!*name)
        return;
    cv_text(x, 0, &FONT_XS, dial, C_LABEL);
    cv_text(x, 15 + (20 - f->h) / 2, f, name, C_WHITE);
}

/* what the two dials hold now */
static void draw_hint(void)
{
    cv_begin(WIDE, 38, C_BLACK);
    draw_held(0, ALGO_X - EDGE - 6, "preset", ui.shown.text[T_PRESET]);
    draw_held(ALGO_X - EDGE, WIDE + EDGE - ALGO_X, "algo", ui.shown.text[T_ALGO]);
    cv_blit(EDGE, FOOT_Y + 4);
}

/* the same, for whoever is turning one of them */
static void draw_large(void)
{
    const char *name = name_text(ui.shown.text[ui.large]);
    const felucca_font_t *f = fitting(&FONT_L, name, WIDE);
    cv_begin(WIDE, 58, C_BLACK);
    cv_text(0, 0, &FONT_XS, ui.large == T_PRESET ? "preset" : "algo", C_LABEL);
    cv_text(0, 18 + (38 - f->h) / 2, f, name, color());
    cv_blit(EDGE, NAME_Y + 20);
}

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

static void draw_piece(uint32_t p)
{
    if (p == P_LARGE)
        draw_large();
    else if (p < P_VALUE)
        draw_knob(p - P_KNOB);
    else if (p < P_NAME)
        draw_value(p - P_VALUE);
    else if (p < P_HINT)
        draw_name(p - P_NAME);
    else if (p == P_HINT)
        draw_hint();
    else if (p == P_TITLE)
        draw_title();
    else if (p == P_BOXES)
        draw_boxes();
    else
        draw_meta();
}

/* the pieces a controller or a text is on */
static uint32_t cc_pieces(uint32_t i)
{
    static const uint32_t KNOBS = (1u << NKNOBS) - 1u;
    if (i >= CC_BOX || i == CC_TRACK || i == CC_BEAT)
        return 1u << P_BOXES;
    if (i >= CC_KNOB_KIND)
        return (1u << P_KNOB | 1u << P_VALUE | 1u << P_NAME) << (i - CC_KNOB_KIND);
    if (i >= CC_KNOB)
        return 0;                            /* animate() turns the dial there */
    return i == CC_COLOR ? KNOBS << P_KNOB | 1u << P_TITLE | 1u << P_LARGE : i == CC_REC ? 1u << P_META : 0u;
}

static uint32_t text_pieces(uint32_t i)
{
    if (i >= T_NAME && i < T_VALUE)
        return 1u << (P_NAME + i - T_NAME);
    if (i >= T_VALUE && i < T_VALUE + NKNOBS)
        return 1u << (P_VALUE + i - T_VALUE);
    if (i >= T_PRESET)
        return 1u << P_HINT | 1u << P_LARGE;
    return i >= T_COLUMNS ? 1u << P_META : 1u << P_TITLE;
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
    for (i = 0; i < NCC; i++)
        if (now.cc[i] != ui.shown.cc[i])
            ui.redraw |= cc_pieces(i);
    if (now.cc[CC_SCREEN])
        plat_backlight(now.cc[CC_SCREEN] * PLAT_BACKLIGHT_MIN);
    for (i = 0; i < NTEXTS; i++)
        if (!same_text(now.text[i], ui.shown.text[i])) {
            ui.redraw |= text_pieces(i);
            if (i >= T_PRESET && ui.turned == (i == T_PRESET ? EN_PRESET : EN_ALGO)
                && plat_ms() - ui.turned_at < TURNED_MS) {
                ui.named = now.text[i][0] ? i : 0u;
                ui.named_at = plat_ms();
            }
        }
    ui.shown = now;
}

/* a part of the way from `at` to `to`, at 60 frames a second there in about 0.1 s; 0 once it is there */
static int glide(float *at, float to, float close)
{
    float left = to - *at;
    if (left == 0.0f)
        return 0;
    *at = fm_fabsf(left) <= close ? to : *at + left * 0.4f;
    return 1;
}

/* a bipolar knob's middle is 64 */
static float dial_target(uint32_t i)
{
    float at = ui.shown.cc[CC_KNOB + i];
    if (ui.shown.cc[CC_KNOB_KIND + i] != KNOB_BIPOLAR)
        return at / 127.0f;
    return at < 64.0f ? at / 128.0f : 0.5f + (at - 64.0f) / 126.0f;
}

/* what moves by itself: the dials to their values, up from 0 when they come, and the block to the selected track */
static void animate(void)
{
    uint32_t i;
    for (i = 0; i < NKNOBS; i++)
        if (ui.shown.cc[CC_KNOB_KIND + i] == KNOB_NONE)
            ui.dial[i] = 0.0f;
        else if (glide(&ui.dial[i], dial_target(i), 0.004f))
            ui.redraw |= 1u << (P_KNOB + i);
    if (glide(&ui.box_x, (float)(int32_t)((float)(ui.shown.cc[CC_TRACK] % NTRACKS) * BOX_STEP), 1.0f))
        ui.redraw |= 1u << P_BOXES;
}

/* a name turned to takes the knobs' place, and gives it back */
static void change_large(void)
{
    if (ui.named && plat_ms() - ui.named_at >= LARGE_MS)
        ui.named = 0;
    if (ui.named != ui.large) {
        ui.large = ui.named;
        ui.redraw |= 1u << P_LARGE | KNOB_PIECES;
        lcd_fill(0, NAME_Y, 240, VALUE_Y + 26 - NAME_Y, C_BLACK);
    }
    ui.redraw &= ui.large ? ~KNOB_PIECES : ~(1u << P_LARGE);
}

void app_ui_init(void)
{
    struct plat_ble_rec r;
    app_ble_load(&r);                        /* the code shows with Bluetooth off as well */
    touch_on(1);
#ifndef PLAT_HOST
    fm1_an.probe = 0;                        /* it makes the top 7 keys glow; without it they play at velocity 100 */
#endif
    if (!ui.started)
        ui.start_at = plat_ms();
    ui.alone = 0;                            /* the first frame clears the screen and draws it all */
    ui.shown.heard = 0;
    ui.btn = plat_buttons();                 /* SEL still held from the last code makes no other */
    ui.sel_at = 0;
    ui.count = said_count - 1u;
    hello();
}

void app_frame(void)
{
    uint32_t p;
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
        ui.redraw = ALL_PIECES;
        ui.named = ui.large = 0;
        lcd_fill(0, 0, 240, 240, C_BLACK);
        if (!ui.alone)
            lcd_fill(0, FOOT_Y - 1, 240, 1, C_RULE);
    }
    if (ui.alone) {
        if (ui.redraw)
            draw_alone();
        ui.redraw = 0;
        if (ui.sel_at && plat_ms() - ui.sel_at >= CODE_MS) {
            make_code();
            plat_restart();                  /* Bluetooth takes an address only at its start */
        }
        return;
    }
    animate();
    change_large();
    for (p = 0; p < NPIECES; p++)
        if (ui.redraw >> p & 1u) {
            ui.redraw &= ~(1u << p);
            draw_piece(p);
            plat_yield();                    /* Bluetooth's short queue is emptied between the pieces */
            input();
        }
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
    else if (!strcmp(what, "large"))         /* the text that stands over the knobs, 0 none */
        *got = (int)ui.large;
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
    sscanf(plat_host_line, "%*s %*s %16[^\n]", words);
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
