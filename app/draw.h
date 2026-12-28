/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Daniel Pangerl */
/* Smooth lines on a whole screen. Two pictures of 240 x 240 lie one above the other on gfx.c's canvas: one goes out while
 * the next is drawn, and only the rows from the first that differs to the last are sent. Coordinates are pixels, a pixel's middle at whole numbers. */
#pragma once

#define SCREEN 240

static uint32_t page;                        /* the picture being drawn, 0 or 1 */
static uint8_t page_whole;                   /* the screen has nothing of the other one: all of it goes out */

/* the last picture is out: another can go without a wait */
static int screen_ready(void)
{
#ifdef PLAT_HOST
    return 1;
#else
    return !lcd_busy || fm1_lcd_idle();
#endif
}

static uint16_t *page_row(uint32_t which, int32_t y) { return cv_px + (which * SCREEN + (uint32_t)y) * SCREEN; }

static void screen_begin(void)
{
    uint32_t *p, i;
    page ^= 1u;
    cv_w = SCREEN;
    cv_h = 2 * SCREEN;
    cv_band((int32_t)(page * SCREEN), SCREEN);
    p = (uint32_t *)(void *)page_row(page, 0);
    for (i = 0; i < SCREEN * SCREEN / 2; i++)
        p[i] = 0;
}

static int same_row(int32_t y)
{
    const uint32_t *a = (const uint32_t *)(const void *)page_row(0, y), *b = (const uint32_t *)(const void *)page_row(1, y);
    uint32_t i;
    for (i = 0; i < SCREEN / 2; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void screen_end(void)
{
    int32_t from = 0, to = SCREEN;
    if (!page_whole) {
        while (from < SCREEN && same_row(from))
            from++;
        while (to > from && same_row(to - 1))
            to--;
    }
    page_whole = 0;
    if (from == to)
        return;
    while (!screen_ready()) {
        plat_yield();
        input();
    }
    lcd_blit(0, (uint32_t)from, SCREEN, (uint32_t)(to - from), page_row(page, from));
}

/* `a` of 0 .. 1 of the colour over what is there */
static inline void blend(int32_t x, int32_t y, uint16_t c, float a)
{
    uint32_t k = (uint32_t)(a * 32.0f + 0.5f), under, over;
    uint16_t *p;
    if ((uint32_t)x >= SCREEN || (uint32_t)y >= SCREEN || !k)
        return;
    p = page_row(page, y) + x;
    if (k >= 32u) {
        *p = swap16(c);
        return;
    }
    under = swap16(*p);
    under = (under | under << 16) & 0x07E0F81Fu;
    over = ((uint32_t)c | (uint32_t)c << 16) & 0x07E0F81Fu;
    under = (under + ((over - under) * k >> 5)) & 0x07E0F81Fu;
    *p = swap16((under | under >> 16) & 0xFFFFu);
}

static uint16_t mixed(uint16_t from, uint16_t to, float a)
{
    int32_t k = (int32_t)(fm_clampf(a, 0.0f, 1.0f) * 32.0f + 0.5f), r = from >> 11, g = from >> 5 & 63, b = from & 31;
    r += ((to >> 11) - r) * k / 32;
    g += ((to >> 5 & 63) - g) * k / 32;
    b += ((to & 31) - b) * k / 32;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* `s` of a pixel is on it, `far` from its middle line */
static inline float cover(float width, float far) { return fm_clampf(width * 0.5f + 0.5f - far, 0.0f, fm_minf(width, 1.0f)); }

/* a line with round ends */
static void line(float x0, float y0, float x1, float y1, float width, uint16_t c)
{
    float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy, over = length > 0.0001f ? 1.0f / length : 0.0f, m = width * 0.5f + 1.0f;
    int32_t left = (int32_t)fm_floorf(fm_minf(x0, x1) - m), right = (int32_t)(fm_maxf(x0, x1) + m) + 1;
    int32_t top = (int32_t)fm_floorf(fm_minf(y0, y1) - m), foot = (int32_t)(fm_maxf(y0, y1) + m) + 1, x, y;
    for (y = top; y <= foot; y++)
        for (x = left; x <= right; x++) {
            float px = (float)x - x0, py = (float)y - y0, t = fm_clampf((px * dx + py * dy) * over, 0.0f, 1.0f), d2;
            px -= t * dx;
            py -= t * dy;
            d2 = px * px + py * py;
            if (d2 < m * m)
                blend(x, y, c, cover(width, fm_sqrtf(d2)));
        }
}

/* a dial's scale: 0 .. 1 are 270 degrees clockwise, from the lower left to the lower right */
#define DIAL_STEPS 270
static float dial_x[DIAL_STEPS + 1], dial_y[DIAL_STEPS + 1];

static void draw_init(void)
{
    uint32_t i;
    for (i = 0; i <= DIAL_STEPS; i++) {
        float angle = ((float)i - 135.0f) * FM_PI / 180.0f;
        dial_x[i] = fm_sinf(angle);
        dial_y[i] = -fm_cosf(angle);
    }
}

static void dial_way(float at, float *x, float *y)
{
    float step = fm_clampf(at, 0.0f, 1.0f) * (float)DIAL_STEPS;
    uint32_t i = (uint32_t)step < DIAL_STEPS - 1u ? (uint32_t)step : DIAL_STEPS - 1u;
    float rest = step - (float)i;
    *x = dial_x[i] + (dial_x[i + 1u] - dial_x[i]) * rest;
    *y = dial_y[i] + (dial_y[i + 1u] - dial_y[i]) * rest;
}

static void spoke(float cx, float cy, float from, float to, float at, float width, uint16_t c)
{
    float x, y;
    dial_way(at, &x, &y);
    line(cx + x * from, cy + y * from, cx + x * to, cy + y * to, width, c);
}

static void arc(float cx, float cy, float r, float from, float to, float width, uint16_t c)
{
    float ax, ay, bx, by, m = r + width * 0.5f + 1.0f, in = fm_maxf(r - width * 0.5f - 1.0f, 0.0f);
    int32_t x, y, is_wide = (to - from) * 270.0f > 180.0f;
    dial_way(from, &ax, &ay);
    dial_way(to, &bx, &by);
    for (y = (int32_t)(cy - m); y <= (int32_t)(cy + m) + 1; y++)
        for (x = (int32_t)(cx - m); x <= (int32_t)(cx + m) + 1; x++) {
            float px = (float)x - cx, py = (float)y - cy, d2 = px * px + py * py;
            int after_a, before_b;
            if (d2 > m * m || d2 < in * in)
                continue;
            after_a = ax * py - ay * px >= 0.0f;
            before_b = px * by - py * bx >= 0.0f;
            if (is_wide ? after_a || before_b : after_a && before_b)
                blend(x, y, c, cover(width, fm_fabsf(fm_sqrtf(d2) - r)));
        }
}

/* Lines across the screen one behind the other: what is behind one nearer is not seen. `nearest` has, for each column, how
 * high up it is taken */
static int16_t nearest[SCREEN];

static void nearest_clear(void)
{
    uint32_t i;
    for (i = 0; i < SCREEN; i++)
        nearest[i] = SCREEN;
}

/* `n` heights evenly from x0 to x1, straight between them. `hides` what comes behind it */
static void across(const float *y, uint32_t n, float x0, float x1, float width, uint16_t c, int hides)
{
    int32_t first = (int32_t)fm_floorf(x0) + 1, last = (int32_t)fm_floorf(x1), x;
    float per = (float)(n - 1u) / (x1 - x0), before, here, m = width * 0.5f + 0.5f;
#define AT(px) ({ float t_ = fm_clampf(((px) - x0) * per, 0.0f, (float)(n - 1u)); uint32_t i_ = (uint32_t)t_ < n - 2u ? (uint32_t)t_ : n - 2u; \
                  y[i_] + (y[i_ + 1u] - y[i_]) * (t_ - (float)i_); })
    if (first < 0)
        first = 0;
    if (last > SCREEN - 1)
        last = SCREEN - 1;
    before = AT((float)first - 0.5f);
    for (x = first; x <= last; x++, before = here) {
        float slope, steep, mid, reach;
        int32_t py, foot;
        here = AT((float)x + 0.5f);
        slope = here - before;
        steep = fm_sqrtf(1.0f + slope * slope);
        mid = (before + here) * 0.5f;
        reach = fm_minf(m * steep, fm_fabsf(slope) * 0.5f + m);
        foot = (int32_t)(mid + reach) + 1;
        if (foot >= nearest[x])
            foot = nearest[x] - 1;
        for (py = (int32_t)fm_floorf(mid - reach); py <= foot; py++) {
            float up = fm_fabsf((float)py - mid);
            if (up <= reach + 0.5f)
                blend(x, py, c, fm_minf(cover(width, up / steep), reach + 0.5f - up));
        }
        if (hides && mid < (float)nearest[x])
            nearest[x] = (int16_t)mid;
    }
#undef AT
}

/* a straight line that hides behind what is nearer */
static void behind(float x0, float y0, float x1, float y1, uint16_t c)
{
    float n = fm_maxf(fm_fabsf(x1 - x0), fm_fabsf(y1 - y0)), i;
    if (n < 1.0f)
        return;
    for (i = 0.0f; i <= n; i += 1.0f) {
        float x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n, left = x - fm_floorf(x);
        int32_t px = (int32_t)x, py = (int32_t)(y + 0.5f);
        if ((uint32_t)px < SCREEN - 1u && py < nearest[px]) {
            blend(px, py, c, 1.0f - left);
            blend(px + 1, py, c, left);
        }
    }
}

/* the surface of what is a button on the phone: fine lines in a frame with cut corners */
static void surface(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t lines, uint16_t frame)
{
    float l = (float)x, r = (float)(x + w - 1), t = (float)y, b = (float)(y + h - 1), cut = 4.0f;
    int32_t i;
    for (i = 2; i < h - 1; i += 3)
        cv_rect(x + 2, y + i, w - 4, 1, lines);
    line(l + cut, t, r - cut, t, 1.0f, frame);
    line(r - cut, t, r, t + cut, 1.0f, frame);
    line(r, t + cut, r, b - cut, 1.0f, frame);
    line(r, b - cut, r - cut, b, 1.0f, frame);
    line(r - cut, b, l + cut, b, 1.0f, frame);
    line(l + cut, b, l, b - cut, 1.0f, frame);
    line(l, b - cut, l, t + cut, 1.0f, frame);
    line(l, t + cut, l + cut, t, 1.0f, frame);
}
