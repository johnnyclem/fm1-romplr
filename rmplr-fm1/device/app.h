/* RmPLR on fm1-base. The platform (device/unity.c) calls the functions below. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "RMPLR"
#define APP_SPLASH_RGB RGB(80, 200, 140)
#define APP_BLOCK 256u
#define APP_BLE_AT_BOOT 0

/* Panel calibration is the platform's. Settings keep the four-part Set and sequence. No Bluetooth record. */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
