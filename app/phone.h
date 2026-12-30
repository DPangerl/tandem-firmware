/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Daniel Pangerl */
/* The code the phone finds this FM-1 by, and the messages in both directions */
#pragma once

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
        if ((d1 == CC_VIEW || d1 == CC_ZOOM) && d2 != said.cc[d1])
            memset(said.has_curve, 0, sizeof said.has_curve);
        if (d1 == CC_VIEW && d2 != said.cc[d1]) {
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
