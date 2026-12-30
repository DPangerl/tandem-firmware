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
#include "state.h"
#include "phone.h"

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

static void draw_code(int32_t y)
{
    char code[5];
    int32_t w;
    code_text(code);
    w = text_w(&FONT_XL, code);
    cv_begin(w, FONT_XL.h, C_BLACK);
    cv_text(0, 0, &FONT_XL, code, C_WHITE);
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
        motion.moves |= now.has_curve[i] != ui.shown.has_curve[i] || memcmp(now.curve[i], ui.shown.curve[i], POINTS);
    motion.moves |= now.last != ui.shown.last || memcmp(now.hit_at, ui.shown.hit_at, sizeof now.hit_at);
    for (i = 1; i <= CHANNELS; i++)
        if (now.cc[CC_VIEW] == VIEW_TUNNEL && now.hit_at[i] != ui.shown.hit_at[i])
            tunnel_hit(i - 1u, now.hit[i]);
    i = now.cc[CC_VIEW] != ui.shown.cc[CC_VIEW] || now.cc[CC_ZOOM] != ui.shown.cc[CC_ZOOM];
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
