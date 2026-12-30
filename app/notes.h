/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* The pictures of the notes that are played */
#pragma once

/* ---- what comes in */

#define ROLL_X 28
#define ROLL_Y 10
#define ROLL_FOOT 152
#define ROLL_MS 4000.0f                      /* across the picture */
#define FLASH_MS 350.0f

static const char *note_name(uint32_t note)
{
    static const char *const NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static char t[5];
    const char *name = NAME[note % 12u];
    uint32_t n = 0;
    while (*name)
        t[n++] = *name++;
    if (note < 12u)
        t[n++] = '-';
    t[n++] = (char)('0' + (note < 12u ? 1u : note / 12u - 1u));
    t[n] = 0;
    return t;
}

/* 1 while the note is in the picture */
static int in_view(const struck_t *s) { return s->loud && (!s->end || (float)(motion.at - s->end) < ROLL_MS); }

/* two octaves at least, and what was struck of late well inside of them */
static void follow_notes(float passed)
{
    float low = 128.0f, high = -1.0f, room;
    uint32_t i;
    for (i = 0; i < NSTRUCK; i++)
        if (in_view(&ui.shown.struck[i])) {
            low = fm_minf(low, (float)ui.shown.struck[i].note);
            high = fm_maxf(high, (float)ui.shown.struck[i].note);
            motion.moves = 1;
        }
    if (high < 0.0f)
        low = high = motion.high > motion.low ? (motion.low + motion.high) * 0.5f : 60.0f;
    room = fm_maxf(24.0f - (high - low), 4.0f) * 0.5f;
    if (motion.high <= motion.low) {
        motion.low = low - room;
        motion.high = high + room;
    }
    /* not after every note: only for one near an edge, or far too much room */
    if (low < motion.low + 1.0f || high > motion.high - 1.0f || motion.high - motion.low > high - low + 30.0f) {
        motion.moves |= ease(&motion.low, low - room, passed, 120.0f, 0.05f);
        motion.moves |= ease(&motion.high, high + room, passed, 120.0f, 0.05f);
    }
}

static float roll_y(float note) { return ROLL_FOOT - (note - motion.low) / (motion.high - motion.low) * (float)(ROLL_FOOT - ROLL_Y); }

static float roll_x(uint32_t at) { return (float)(EDGE + WIDE - 8) - (float)(motion.at - at) * (float)(WIDE - ROLL_X - 2) / ROLL_MS; }

static void draw_roll(void)
{
    float tall = fm_clampf((float)(ROLL_FOOT - ROLL_Y) / (motion.high - motion.low) - 1.0f, 2.0f, 8.0f);
    int32_t right = EDGE + WIDE - 8, c;
    uint32_t i;
    for (c = 0; c <= 120; c += 12) {
        float y = roll_y((float)c);
        if (y < ROLL_Y + 6 || y > ROLL_FOOT)
            continue;
        cv_text(EDGE, (int32_t)y - 7, &FONT_XS, note_name((uint32_t)c), dim(0.6f));
        line(ROLL_X, y, (float)right, y, 1.0f, dim(0.28f));
    }
    for (i = 0; i <= 4u; i++)
        line((float)right - (float)((WIDE - ROLL_X - 2) * (int32_t)i) / 4.0f, ROLL_FOOT, (float)right - (float)((WIDE - ROLL_X - 2) * (int32_t)i) / 4.0f, ROLL_FOOT + 4, 1.0f, dim(0.6f));
    line(ROLL_X, ROLL_FOOT, (float)right, ROLL_FOOT, 1.0f, dim(0.45f));
    for (i = 0; i < NSTRUCK; i++) {
        const struck_t *s = &ui.shown.struck[i];
        float y = roll_y((float)s->note), x0, x1, y0;
        if (!in_view(s))
            continue;
        x0 = fm_maxf(roll_x(s->at), ROLL_X);
        x1 = s->end ? roll_x(s->end) : (float)right;
        for (y0 = y - tall * 0.5f; y0 <= y + tall * 0.5f; y0 += 2.0f)      /* the fuller the harder */
            line(x0, y0, x1, y0, 1.0f, dim(0.25f + 0.75f * (float)s->loud / 127.0f));
        line(x0, y - tall * 0.5f, x0, y + tall * 0.5f, 1.6f, color());
        if (!s->end) {
            float glow = fm_clampf(1.0f - (float)(motion.at - s->at) / FLASH_MS, 0.0f, 1.0f);
            line((float)right + 4.0f, y, (float)right + 4.0f, y, 5.0f + 4.0f * glow, C_WHITE);
        }
        if (i % 8u == 7u)
            input();
    }
    line((float)right, ROLL_Y, (float)right, ROLL_FOOT, 1.0f, dim(0.6f));
}

/* the 15 channels and the keys: each flashes when a note comes in on it, the track's own is framed */
static void draw_channels(void)
{
    uint32_t i, own = (uint32_t)((float)ui.shown.cc[CC_DIAL] * 15.0f / 127.0f + 0.5f);
    for (i = 1; i <= CHANNELS; i++) {
        int32_t keys = i == CHANNELS, x = EDGE + (int32_t)(i - 1u) * 11 + (i > 9u ? (int32_t)(i - 10u) * 5 : 0), w = keys ? EDGE + WIDE - x : i > 9u ? 15 : 10, ours = i == own || keys;
        float flash = ui.shown.hit[i] ? 1.0f - (float)(motion.at - ui.shown.hit_at[i]) / FLASH_MS : 0.0f;
        char t[5] = "KEYS";
        if (!keys) {
            t[0] = (char)(i < 10u ? '0' + i : '1');
            t[1] = i < 10u ? 0 : (char)('0' + i - 10u);
            t[2] = 0;
        }
        if (flash > 0.0f) {
            cv_rect(x, 162, w, 15, mixed(C_BLACK, ours ? color() : C_LABEL, flash));
            motion.moves = 1;
        }
        cv_rect(x, 177, w, ours ? 2 : 1, ours ? color() : dim(0.3f));
        centred(x + w / 2, 175, &FONT_T, t, flash > 0.5f ? C_BLACK : ours ? color() : mixed(C_BLACK, C_LABEL, 0.8f));
    }
}

/* the newest note, and how hard the track got it */
static void draw_struck(void)
{
    const struck_t *s = &ui.shown.struck[ui.shown.last];
    char t[4] = {0};
    int32_t i, n = 0;
    if (!s->loud) {
        cv_text(EDGE, 206, &FONT_B, "play a note", dim(0.7f));
        return;
    }
    cv_text(EDGE, 214 - FONT_L.h + 6, &FONT_L, note_name(s->note), s->end ? dim(0.8f) : C_WHITE);
    for (i = 0; i < 127; i += 3)
        cv_rect(90 + i, 202, 2, 16, i < s->loud ? color() : dim(0.16f));
    if (s->loud > 99)
        t[n++] = '1';
    if (s->loud > 9)
        t[n++] = (char)('0' + s->loud / 10 % 10);
    t[n] = (char)('0' + s->loud % 10);
    cv_text(EDGE + WIDE - text_w(&FONT_B, t), 221, &FONT_B, t, C_WHITE);
    cv_text(90, 223, &FONT_XS, "velocity", dim(0.7f));
}

static void draw_input(float passed)
{
    follow_notes(passed);
    draw_roll();
    draw_channels();
    draw_struck();
}

/* ---- what ARP plays */

#define TRAIL 12u
#define TRAIL_MS 2400.0f

#define HELD_R 78.0f

/* the notes held, joined: the chord as a shape */
static void draw_held(uint32_t held)
{
    float x0 = 0.0f, y0 = 0.0f, first_x = 0.0f, first_y = 0.0f;
    uint32_t i, n = 0;
    for (i = 0; i < 12u; i++) {
        float angle = (float)i * FM_PI / 6.0f, x = 120.0f + fm_sinf(angle) * HELD_R, y = 120.0f - fm_cosf(angle) * HELD_R;
        if (!(held >> i & 1u))
            continue;
        if (n++) {
            line(x0, y0, x, y, 1.6f, dim(0.45f));
        } else {
            first_x = x;
            first_y = y;
        }
        x0 = x;
        y0 = y;
    }
    if (n > 2u)
        line(x0, y0, first_x, first_y, 1.6f, dim(0.45f));
    for (i = 0; i < 12u; i++) {
        float angle = (float)i * FM_PI / 6.0f, x = 120.0f + fm_sinf(angle) * HELD_R, y = 120.0f - fm_cosf(angle) * HELD_R;
        if (!(held >> i & 1u))
            continue;
        line(x, y, x, y, 17.0f, color());
        line(x, y, x, y, 11.0f, C_BLACK);
    }
}

/* The twelve notes in a circle, C on top, an octave higher further out, and the way from each one played to the next */
static void draw_circle(void)
{
    static const char *const NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    float x1 = 0.0f, y1 = 0.0f;
    uint32_t i, has_next = 0, held = ui.shown.cc[CC_HELD] | (uint32_t)ui.shown.cc[CC_HELD + 1] << 6;
    for (i = 0; i < 12u; i++) {
        float angle = (float)i * FM_PI / 6.0f, x = fm_sinf(angle), y = -fm_cosf(angle);
        line(120.0f + x * 34.0f, 120.0f + y * 34.0f, 120.0f + x * 94.0f, 120.0f + y * 94.0f, 1.0f, dim(0.2f));
        centred(120 + (int32_t)(x * 108.0f), 127 + (int32_t)(y * 108.0f), held >> i & 1u ? &FONT_B : &FONT_XS, NAME[i], held >> i & 1u ? C_WHITE : dim(0.75f));
    }
    draw_held(held);
    for (i = 0; i < TRAIL; i++) {
        const struck_t *s = &ui.shown.struck[(ui.shown.last + NSTRUCK - i) % NSTRUCK];
        float fresh = 1.0f - (float)(motion.at - s->at) / TRAIL_MS, angle = (float)(s->note % 12u) * FM_PI / 6.0f, r, x, y;
        if (!s->loud || (fresh <= 0.0f && s->end))
            break;
        fresh = fm_maxf(fresh, 0.15f);
        r = fm_clampf(40.0f + ((float)(s->note / 12u) - 2.0f) * 10.0f, 36.0f, 92.0f);
        x = 120.0f + fm_sinf(angle) * r;
        y = 120.0f - fm_cosf(angle) * r;
        if (has_next)
            line(x, y, x1, y1, 2.4f, dim(fresh));
        line(x, y, x, y, i ? 7.0f : 13.0f + 5.0f * fm_clampf(1.0f - (float)(motion.at - s->at) / FLASH_MS, 0.0f, 1.0f), i ? dim(fresh) : C_WHITE);
        x1 = x;
        y1 = y;
        has_next = 1;
        motion.moves = 1;
    }
}

/* ---- the tunnel */

#define NRINGS 48u
#define RADII 340u                           /* half pixels from the middle to a corner */
#define FLIGHT 4.0f                          /* beats from the middle to the edge */
#define DRIFT 0.35f                          /* beats a second while the song is stopped */
#define BAR_COLOR 8u                         /* a new bar's ring is white */

static struct {
    struct { float way; uint8_t color, loud; } ring[NRINGS];     /* way: 0 in the middle, 1 at the edge; loud 0 is none */
    float beat, bass;
    uint32_t next;
} tunnel;

/* a track's hit, by its colour, or a new bar */
static void tunnel_hit(uint32_t c, uint32_t loud)
{
    if (c > BAR_COLOR || !loud)
        return;
    if (c == BAR_COLOR)
        tunnel.beat = fm_floorf(tunnel.beat + 0.5f);
    tunnel.ring[tunnel.next].way = 0.0f;
    tunnel.ring[tunnel.next].color = (uint8_t)c;
    tunnel.ring[tunnel.next].loud = (uint8_t)loud;
    tunnel.next = (tunnel.next + 1u) % NRINGS;
}

static uint16_t tunnel_light[3][RADII];      /* red, green and blue at each radius */

/* near the middle it is slow, as what is far away */
static float tunnel_radius(float way) { return 5.0f * fm_exp2f(way * 5.2f); }

/* light around radius `r`, `width` of it full and a glow beside */
static void tunnel_glow(float r, float width, uint16_t c, float bright)
{
    const float parts[3] = {(float)(c >> 11) * 8.2f, (float)(c >> 5 & 63u) * 4.0f, (float)(c & 31u) * 8.2f};
    float reach = width * 3.0f + 1.0f;
    int32_t i = (int32_t)((r - reach) * 2.0f), last = (int32_t)((r + reach) * 2.0f), k;
    if (i < 0)
        i = 0;
    if (last > (int32_t)RADII - 1)
        last = (int32_t)RADII - 1;
    for (; i <= last; i++) {
        float far = fm_fabsf((float)i * 0.5f - r), glow = fm_clampf(1.0f - far / reach, 0.0f, 1.0f), a = bright * fm_maxf(cover(width, far), 0.35f * glow * glow);
        for (k = 0; k < 3; k++)
            tunnel_light[k][i] = (uint16_t)(tunnel_light[k][i] + (uint32_t)(a * parts[k]));
    }
}

/* A flight through the whole song: each hit is a ring in its track's colour, thicker and brighter the louder it is, and the
 * bass widens it all. Every ring lies round the middle, so the light is worked out once for each radius, however many there are */
static void draw_tunnel(float passed)
{
    static uint16_t shade[RADII];
    uint32_t i;
    float tempo = (float)ui.shown.cc[CC_SPEED] / 30.0f, beats = fm_minf(passed, 100.0f) * 0.001f * (tempo > 0.0f ? tempo : DRIFT);
    float bass = (float)ui.shown.cc[CC_BASS] / 127.0f, all = tempo > 0.0f ? 1.0f : 0.6f, swell;
    int32_t x, y;
    (void)ease(&tunnel.bass, bass, passed, bass > tunnel.bass ? 20.0f : 140.0f, 0.005f);
    swell = 1.0f + 0.14f * tunnel.bass;
    tunnel.beat += beats;
    if (tunnel.beat >= 1024.0f)
        tunnel.beat -= 1024.0f;
    memset(tunnel_light, 0, sizeof tunnel_light);
    for (i = 0; i < 8u; i++) {               /* its wall, a line each half beat */
        float half = tunnel.beat * 2.0f, way = ((float)i + half - fm_floorf(half)) / 8.0f, r = tunnel_radius(way) * swell;
        tunnel_glow(r, 0.5f + r / 160.0f, color(), all * way * (0.16f + 0.3f * tunnel.bass));
    }
    for (i = 0; i < NRINGS; i++) {
        float loud = (float)tunnel.ring[i].loud / 127.0f, way = tunnel.ring[i].way, r;
        if (!tunnel.ring[i].loud)
            continue;
        r = tunnel_radius(way) * swell;
        if (way < 0.08f)                     /* it flashes up in the middle */
            tunnel_glow(0.0f, 9.0f + 8.0f * loud, COLORS[tunnel.ring[i].color], loud * (1.0f - way / 0.08f));
        tunnel_glow(r, (0.8f + 3.2f * loud) * (0.3f + r / 80.0f), COLORS[tunnel.ring[i].color], all * (0.25f + 0.75f * loud) * (0.45f + 0.55f * way));
        tunnel.ring[i].way += beats / FLIGHT;
        if (tunnel.ring[i].way > 1.0f)
            tunnel.ring[i].loud = 0;
    }
    for (i = 0; i < RADII; i++) {
        uint32_t r = tunnel_light[0][i], g = tunnel_light[1][i], b = tunnel_light[2][i];
        shade[i] = swap16((uint16_t)RGB(r > 255u ? 255u : r, g > 255u ? 255u : g, b > 255u ? 255u : b));
    }
    input();
    for (y = 0; y < SCREEN / 2; y++) {       /* a quarter, and with it the other three */
        uint16_t *up = page_row(page, SCREEN / 2 - 1 - y), *down = page_row(page, SCREEN / 2 + y);
        uint32_t far = 0, down2 = (uint32_t)((2 * y + 1) * (2 * y + 1));
        for (x = 0; x < SCREEN / 2; x++) {
            uint32_t d2 = (uint32_t)((2 * x + 1) * (2 * x + 1)) + down2;
            while ((far + 1u) * (far + 1u) <= d2)
                far++;
            up[SCREEN / 2 - 1 - x] = up[SCREEN / 2 + x] = down[SCREEN / 2 - 1 - x] = down[SCREEN / 2 + x] = shade[far];
        }
    }
}
