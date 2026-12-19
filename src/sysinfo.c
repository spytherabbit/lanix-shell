#include "sysinfo.h"
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int lx_sysinfo_effective_max(int sysfs_max, int override_max) {
    if (override_max > 0) {
        if (sysfs_max > 0 && sysfs_max < override_max) {
            return sysfs_max;
        }
        return override_max;
    }
    return (sysfs_max > 0) ? sysfs_max : 0;
}

int lx_sysinfo_raw_to_pct(int raw, int eff_max) {
    if (eff_max <= 0) return -1;
    if (raw < 0) raw = 0;
    if (raw > eff_max) raw = eff_max;
    int pct = (raw * 100 + eff_max / 2) / eff_max;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

int lx_sysinfo_pct_to_raw(int pct, int eff_max) {
    if (eff_max <= 0) return 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int raw = (pct * eff_max + 50) / 100;
    if (pct > 0 && raw < 1) raw = 1;
    if (raw > eff_max) raw = eff_max;
    return raw;
}

static void discover_battery(char *out, size_t out_sz) {
    out[0] = '\0';
    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return;

    struct dirent *ent;
    char fallback[LX_MAX_PATH_LEN] = "";
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char dirpath[LX_MAX_PATH_LEN];
        char typepath[LX_MAX_PATH_LEN + 32];
        char cappath[LX_MAX_PATH_LEN + 32];
        char typebuf[64] = "";

        snprintf(dirpath, sizeof(dirpath), "/sys/class/power_supply/%s", ent->d_name);
        snprintf(cappath, sizeof(cappath), "%s/capacity", dirpath);
        if (access(cappath, R_OK) != 0) continue;

        snprintf(typepath, sizeof(typepath), "%s/type", dirpath);
        if (lx_read_file_line(typepath, typebuf, sizeof(typebuf)) == 0 &&
            strcmp(typebuf, "Battery") == 0) {
            lx_strlcpy(out, dirpath, out_sz);
            closedir(d);
            return;
        }
        if (fallback[0] == '\0') {
            lx_strlcpy(fallback, dirpath, sizeof(fallback));
        }
    }
    closedir(d);
    if (fallback[0] != '\0') {
        lx_strlcpy(out, fallback, out_sz);
    }
}

static void discover_backlight(char *out, size_t out_sz) {
    out[0] = '\0';
    DIR *d = opendir("/sys/class/backlight");
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char dirpath[LX_MAX_PATH_LEN];
        char bpath[LX_MAX_PATH_LEN + 32];
        snprintf(dirpath, sizeof(dirpath), "/sys/class/backlight/%s", ent->d_name);
        snprintf(bpath, sizeof(bpath), "%s/brightness", dirpath);
        if (access(bpath, R_OK) == 0) {
            lx_strlcpy(out, dirpath, out_sz);
            break;
        }
    }
    closedir(d);
}

void lx_sysinfo_init(LxSysInfo *si, const LxConfig *cfg) {
    memset(si, 0, sizeof(*si));
    si->battery_pct = -1;
    si->backlight_pct = -1;

    const char *bat = cfg ? lx_config_get(cfg, "battery_path", "") : "";
    const char *bl  = cfg ? lx_config_get(cfg, "backlight_path", "") : "";
    const char *wif = cfg ? lx_config_get(cfg, "wifi_iface", "wlan0") : "wlan0";
    si->backlight_max_override = cfg ? lx_config_get_int(cfg, "backlight_max", 0) : 0;
    if (si->backlight_max_override < 0) si->backlight_max_override = 0;

    lx_strlcpy(si->wifi_iface, (wif && *wif) ? wif : "wlan0", sizeof(si->wifi_iface));

    if (bat && *bat) {
        lx_strlcpy(si->battery_dir, bat, sizeof(si->battery_dir));
    } else {
        discover_battery(si->battery_dir, sizeof(si->battery_dir));
    }

    if (bl && *bl) {
        lx_strlcpy(si->backlight_dir, bl, sizeof(si->backlight_dir));
    } else {
        discover_backlight(si->backlight_dir, sizeof(si->backlight_dir));
    }

    lx_sysinfo_poll(si);
}

void lx_sysinfo_poll(LxSysInfo *si) {
    char path[LX_MAX_PATH_LEN + 32];
    char buf[64];

    /* Battery */
    if (si->battery_dir[0] != '\0') {
        snprintf(path, sizeof(path), "%s/capacity", si->battery_dir);
        if (lx_read_file_line(path, buf, sizeof(buf)) == 0) {
            int pct = atoi(buf);
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            si->battery_pct = pct;
        } else {
            si->battery_pct = -1;
        }
        snprintf(path, sizeof(path), "%s/status", si->battery_dir);
        if (lx_read_file_line(path, buf, sizeof(buf)) == 0) {
            si->battery_charging = (strcmp(buf, "Charging") == 0 || strcmp(buf, "Full") == 0);
        } else {
            si->battery_charging = 0;
        }
    }

    /* Backlight */
    if (si->backlight_dir[0] != '\0') {
        snprintf(path, sizeof(path), "%s/max_brightness", si->backlight_dir);
        if (lx_read_file_line(path, buf, sizeof(buf)) == 0) {
            si->backlight_sysfs_max = atoi(buf);
        }
        si->backlight_eff_max = lx_sysinfo_effective_max(si->backlight_sysfs_max, si->backlight_max_override);

        snprintf(path, sizeof(path), "%s/brightness", si->backlight_dir);
        if (lx_read_file_line(path, buf, sizeof(buf)) == 0 && si->backlight_eff_max > 0) {
            si->backlight_cur = atoi(buf);
            si->backlight_pct = lx_sysinfo_raw_to_pct(si->backlight_cur, si->backlight_eff_max);
        }
    }

    /* Wi-Fi */
    snprintf(path, sizeof(path), "/sys/class/net/%s/operstate", si->wifi_iface);
    if (lx_read_file_line(path, buf, sizeof(buf)) == 0) {
        si->wifi_up = (strcmp(buf, "up") == 0);
    } else {
        si->wifi_up = 0;
    }
}

int lx_sysinfo_adjust_brightness(LxSysInfo *si, int delta_pct) {
    if (!si || si->backlight_dir[0] == '\0' || si->backlight_eff_max <= 0) {
        return -1;
    }
    lx_sysinfo_poll(si);
    int cur_pct = (si->backlight_pct >= 0) ? si->backlight_pct : 50;
    int target_pct = cur_pct + delta_pct;
    if (target_pct < 5) target_pct = 5;
    if (target_pct > 100) target_pct = 100;

    int raw = lx_sysinfo_pct_to_raw(target_pct, si->backlight_eff_max);
    char path[LX_MAX_PATH_LEN + 32];
    char val[32];
    snprintf(path, sizeof(path), "%s/brightness", si->backlight_dir);
    snprintf(val, sizeof(val), "%d\n", raw);
    if (lx_write_file_str(path, val) != 0) {
        return -1;
    }
    si->backlight_cur = raw;
    si->backlight_pct = lx_sysinfo_raw_to_pct(raw, si->backlight_eff_max);
    return 0;
}

int lx_sysinfo_set_brightness_pct(LxSysInfo *si, int pct) {
    if (!si || si->backlight_dir[0] == '\0' || si->backlight_eff_max <= 0) {
        return -1;
    }
    if (pct < 1 || pct > 100) return -1;
    int raw = lx_sysinfo_pct_to_raw(pct, si->backlight_eff_max);
    char path[LX_MAX_PATH_LEN + 32];
    char val[32];
    snprintf(path, sizeof(path), "%s/brightness", si->backlight_dir);
    snprintf(val, sizeof(val), "%d\n", raw);
    if (lx_write_file_str(path, val) != 0) {
        return -1;
    }
    si->backlight_cur = raw;
    si->backlight_pct = lx_sysinfo_raw_to_pct(raw, si->backlight_eff_max);
    return 0;
}

int lx_sysinfo_parse_brightness(const char *val) {
    if (!val) return -1;
    while (*val == ' ' || *val == '\t') val++;
    if (*val < '0' || *val > '9') return -1;
    int n = 0;
    while (*val >= '0' && *val <= '9') {
        n = n * 10 + (*val - '0');
        if (n > 100) return -1;
        val++;
    }
    while (*val == ' ' || *val == '\t' || *val == '\r') val++;
    if (*val != '\0') return -1;
    if (n < 1 || n > 100) return -1;
    return n;
}
