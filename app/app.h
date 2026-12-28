/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* The app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "TANDEM"
#define APP_SPLASH                       /* the start screen is the app's */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_BLE_AT_BOOT 1                /* the phone is half of the instrument: Bluetooth always on */
#define APP_BLE_STORE                    /* the app makes Bluetooth's address, for the code in the FM-1's name */
#define APP_RESTART
#define APP_CANVAS_PX (2u * 240u * 240u) /* two whole pictures: one goes out while the next is drawn (draw.h) */
/* The link's interval, in 1.25 ms: 15 ms, the fastest an iPhone gives an app, and it refuses a timeout under 2 s
 * (in 10 ms) whatever the interval. Refused, any it gives up to 30 ms */
#define BLE_CONN_MIN 12u
#define BLE_CONN_MAX 12u
#define BLE_CONN_RETRY_MIN 12u
#define BLE_CONN_RETRY_MAX 24u
#define BLE_CONN_TIMEOUT 200u

/* the store: the panel calibration (the platform's) and Bluetooth's address and pairing, and their flash offsets */
enum { OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u, 0xDE000u}

/* the contract: the platform calls these */
void app_splash(void);                   /* the start screen, before all else */
void app_init(void);                     /* boot: nothing to do */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: the phone's messages in, silence out */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* the platform's messages: not shown */

/* the host simulator's checks (host/plat_host.c): "expect phoneN" and "expect heard", "text N WORDS" and
 * "expect_text N WORDS" */
#define APP_HOST_EXPECT
#define APP_HOST_CMD
#define APP_HOST_FAILS
int app_expect(const char *what, int *got);
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
int app_host_fails(void);
