#ifndef LANIX_SYSINFO_H
#define LANIX_SYSINFO_H

#include "config.h"

typedef struct {
    char battery_dir[LX_MAX_PATH_LEN];
    char backlight_dir[LX_MAX_PATH_LEN];
    char wifi_iface[64];

    int battery_pct;            /* 0..100, or -1 if unavailable */
    int battery_charging;       /* 1 if Charging/Full, 0 otherwise */

    int backlight_cur;
    int backlight_sysfs_max;
    int backlight_max_override; /* 0 = use sysfs max; >0 = clamp effective max */
    int backlight_eff_max;
    int backlight_pct;          /* 0..100, or -1 if unavailable */

    int wifi_up;                /* 1 if operstate == "up" */
} LxSysInfo;

/* Pure scaling helpers (also unit-tested) */
int lx_sysinfo_effective_max(int sysfs_max, int override_max);
int lx_sysinfo_raw_to_pct(int raw, int eff_max);
int lx_sysinfo_pct_to_raw(int pct, int eff_max);

/* Initialize and auto-discover sysfs paths (respecting optional overrides in cfg) */
void lx_sysinfo_init(LxSysInfo *si, const LxConfig *cfg);

/* Poll current battery, backlight, and Wi-Fi status */
void lx_sysinfo_poll(LxSysInfo *si);

/* Adjust backlight by delta_pct (e.g. -10 or +10). Clamps safely to [5%, 100%] of effective max. */
int lx_sysinfo_adjust_brightness(LxSysInfo *si, int delta_pct);

/* Set absolute backlight level in percent (1..100) of the effective max. */
int lx_sysinfo_set_brightness_pct(LxSysInfo *si, int pct);

/* Parse a saved "brightness" config value. Returns 1..100, or -1 if invalid/absent. */
int lx_sysinfo_parse_brightness(const char *val);

#endif /* LANIX_SYSINFO_H */
