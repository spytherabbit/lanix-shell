#ifndef LANIX_SYSINFO_H
#define LANIX_SYSINFO_H

#include "config.h"

typedef struct {
    char battery_dir[LX_MAX_PATH_LEN];
    char backlight_dir[LX_MAX_PATH_LEN];
    char wifi_iface[64];

    int battery_pct;      /* 0..100, or -1 if unavailable */
    int battery_charging; /* 1 if Charging/Full, 0 otherwise */

    int backlight_cur;
    int backlight_max;
    int backlight_pct;    /* 0..100, or -1 if unavailable */

    int wifi_up;          /* 1 if operstate == "up" */
} LxSysInfo;

/* Initialize and auto-discover sysfs paths (respecting optional overrides in cfg) */
void lx_sysinfo_init(LxSysInfo *si, const LxConfig *cfg);

/* Poll current battery, backlight, and Wi-Fi status */
void lx_sysinfo_poll(LxSysInfo *si);

/* Adjust backlight by delta_pct (e.g. -10 or +10). Clamps safely to [5%, 100%]. Returns 0 on success. */
int lx_sysinfo_adjust_brightness(LxSysInfo *si, int delta_pct);

#endif /* LANIX_SYSINFO_H */
