#include "modes.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <linux/reboot.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

static int is_forbidden_shell_char(char c) {
    switch (c) {
        case ';': case '|': case '&': case '`': case '$':
        case '>': case '<': case '(': case ')':
        case '\n': case '\r':
            return 1;
        default:
            return 0;
    }
}

int lx_parse_safe_argv(const char *cmd, char *buf, size_t buf_sz, char *argv[], int max_argv) {
    if (!cmd || !buf || buf_sz < 2 || !argv || max_argv < 2) return -1;

    for (const char *p = cmd; *p; p++) {
        if (is_forbidden_shell_char(*p)) {
            return -1;
        }
    }

    int argc = 0;
    size_t bi = 0;
    const char *p = cmd;

    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;

        if (argc + 1 >= max_argv) return -1;
        argv[argc++] = &buf[bi];

        char quote = 0;
        while (*p) {
            if (quote) {
                if (*p == quote) {
                    quote = 0;
                    p++;
                } else {
                    if (bi + 1 >= buf_sz) return -1;
                    buf[bi++] = *p++;
                }
            } else {
                if (isspace((unsigned char)*p)) break;
                if (*p == '\'' || *p == '"') {
                    quote = *p++;
                } else {
                    if (bi + 1 >= buf_sz) return -1;
                    buf[bi++] = *p++;
                }
            }
        }
        if (quote != 0) return -1;
        if (bi >= buf_sz) return -1;
        buf[bi++] = '\0';
    }

    if (argc == 0) return -1;
    argv[argc] = NULL;
    return argc;
}

int lx_mode_is_builtin(const char *cmd) {
    if (!cmd) return 0;
    return (strcmp(cmd, "builtin:recovery") == 0 ||
            strcmp(cmd, "builtin:loader")   == 0 ||
            strcmp(cmd, "builtin:reboot")   == 0 ||
            strcmp(cmd, "builtin:poweroff") == 0);
}

int lx_mode_validate_cmd(const char *cmd) {
    if (!cmd || !*cmd) return 0;
    if (strncmp(cmd, "builtin:", 8) == 0) {
        return lx_mode_is_builtin(cmd);
    }
    char tmpbuf[300];
    char *argv[LX_MAX_ARGV];
    return (lx_parse_safe_argv(cmd, tmpbuf, sizeof(tmpbuf), argv, LX_MAX_ARGV) > 0) ? 1 : 0;
}

void lx_modes_load_defaults(LxModeList *ml) {
    memset(ml, 0, sizeof(*ml));

    LxMode defs[4] = {
        { "poweroff", "Apagar",          "Apagado seguro (sync + poweroff)",              "/sbin/poweroff",   1, 1 },
        { "reboot",   "Reiniciar",       "Reiniciar sistema Debian 12",                   "/sbin/reboot",     1, 1 },
        { "recovery", "Recovery (TWRP)", "Reinicio directo al kernel (SYS_reboot)",       "builtin:recovery", 1, 1 },
        { "loader",   "Rockchip Loader", "Modo Rockchip Loader USB (SYS_reboot)",         "builtin:loader",   1, 1 }
    };
    for (int i = 0; i < 4; i++) {
        ml->items[ml->count++] = defs[i];
    }
}

static LxMode *find_or_add_mode(LxModeList *ml, const char *id) {
    for (size_t i = 0; i < ml->count; i++) {
        if (strcmp(ml->items[i].id, id) == 0) {
            return &ml->items[i];
        }
    }
    if (ml->count >= LX_MAX_MODES) return NULL;
    LxMode *m = &ml->items[ml->count++];
    memset(m, 0, sizeof(*m));
    lx_strlcpy(m->id, id, sizeof(m->id));
    lx_strlcpy(m->label, id, sizeof(m->label));
    m->confirm = 1;
    m->needs_sync = 1;
    return m;
}

int lx_modes_load(LxModeList *ml, const char *path) {
    memset(ml, 0, sizeof(*ml));
    LxConfig raw;
    lx_config_init(&raw);
    if (!path || lx_config_load(&raw, path, NULL) != 0) {
        lx_modes_load_defaults(ml);
        return -1;
    }

    for (size_t i = 0; i < raw.count; i++) {
        const char *k = raw.items[i].key;
        const char *v = raw.items[i].val;
        if (strncmp(k, "mode.", 5) != 0) continue;
        const char *rest = k + 5;
        const char *dot = strchr(rest, '.');
        if (!dot || dot == rest) continue;

        char id[32];
        size_t idlen = (size_t)(dot - rest);
        if (idlen >= sizeof(id)) idlen = sizeof(id) - 1;
        memcpy(id, rest, idlen);
        id[idlen] = '\0';

        const char *field = dot + 1;
        LxMode *m = find_or_add_mode(ml, id);
        if (!m) continue;

        if (strcmp(field, "label") == 0) {
            lx_strlcpy(m->label, v, sizeof(m->label));
        } else if (strcmp(field, "desc") == 0) {
            lx_strlcpy(m->desc, v, sizeof(m->desc));
        } else if (strcmp(field, "cmd") == 0) {
            lx_strlcpy(m->cmd, v, sizeof(m->cmd));
        } else if (strcmp(field, "confirm") == 0) {
            m->confirm = (atoi(v) != 0);
        } else if (strcmp(field, "sync") == 0) {
            m->needs_sync = (atoi(v) != 0);
        }
    }

    size_t out = 0;
    for (size_t i = 0; i < ml->count; i++) {
        if (lx_mode_validate_cmd(ml->items[i].cmd)) {
            if (out != i) ml->items[out] = ml->items[i];
            out++;
        }
    }
    ml->count = out;
    if (ml->count == 0) {
        lx_modes_load_defaults(ml);
        return -1;
    }
    return 0;
}

int lx_mode_is_confirm_suppressed(const LxConfig *cfg, const char *mode_id) {
    if (!cfg || !mode_id || !*mode_id) return 0;
    char key[LX_MAX_KEY_LEN];
    snprintf(key, sizeof(key), "skip_confirm_%s", mode_id);
    return lx_config_get_int(cfg, key, 0) != 0;
}

int lx_mode_set_confirm_suppressed(LxConfig *cfg, const char *cfg_path, const char *mode_id, int suppress) {
    if (!cfg || !mode_id || !*mode_id) return -1;
    char key[LX_MAX_KEY_LEN];
    snprintf(key, sizeof(key), "skip_confirm_%s", mode_id);
    if (lx_config_set(cfg, key, suppress ? "1" : "0") != 0) return -1;
    if (cfg_path && *cfg_path) {
        return lx_config_save_atomic(cfg, cfg_path);
    }
    return 0;
}

int lx_modes_debounce_check(LxModeList *ml, uint64_t now_ms, uint64_t cooldown_ms) {
    if (!ml) return 0;
    if (ml->last_fire_ms != 0 && now_ms >= ml->last_fire_ms &&
        (now_ms - ml->last_fire_ms) < cooldown_ms) {
        return 0;
    }
    ml->last_fire_ms = now_ms;
    return 1;
}

static int exec_builtin_reboot(const char *cmd) {
    sync();
    usleep(200000);

    long rc = -1;
    if (strcmp(cmd, "builtin:recovery") == 0) {
        rc = syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
                     LINUX_REBOOT_CMD_RESTART2, "recovery");
    } else if (strcmp(cmd, "builtin:loader") == 0) {
        rc = syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
                     LINUX_REBOOT_CMD_RESTART2, "loader");
    } else if (strcmp(cmd, "builtin:reboot") == 0) {
        rc = syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
                     LINUX_REBOOT_CMD_RESTART, NULL);
        if (rc != 0 && errno == EPERM) {
            char *fb[] = { "/sbin/reboot", NULL };
            return (lx_spawn_argv(fb) > 0) ? 0 : -3;
        }
    } else if (strcmp(cmd, "builtin:poweroff") == 0) {
        rc = syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
                     LINUX_REBOOT_CMD_POWER_OFF, NULL);
        if (rc != 0 && errno == EPERM) {
            char *fb[] = { "/sbin/poweroff", NULL };
            return (lx_spawn_argv(fb) > 0) ? 0 : -3;
        }
    } else {
        return -1;
    }

    if (rc == 0) return 0;
    return (errno == EPERM) ? -3 : -1;
}

int lx_mode_execute(LxModeList *ml, const LxMode *mode, int dry_run) {
    if (!ml || !mode) return -1;

    if (!lx_mode_validate_cmd(mode->cmd)) {
        return -1;
    }

    if (!lx_modes_debounce_check(ml, lx_now_ms(), LX_DEBOUNCE_MS)) {
        return -2;
    }

    if (mode->needs_sync) {
        sync();
    }

    if (dry_run) {
        return 0;
    }

    if (lx_mode_is_builtin(mode->cmd)) {
        return exec_builtin_reboot(mode->cmd);
    }

    char argbuf[300];
    char *argv[LX_MAX_ARGV];
    if (lx_parse_safe_argv(mode->cmd, argbuf, sizeof(argbuf), argv, LX_MAX_ARGV) <= 0) {
        return -1;
    }
    return (lx_spawn_argv(argv) > 0) ? 0 : -1;
}

static unsigned long parse_hex_color(const char *s, unsigned long def) {
    if (!s || !*s) return def;
    if (s[0] == '#') s++;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (end == s) return def;
    return v & 0xFFFFFFUL;
}

void lx_apps_load_defaults(LxAppList *al) {
    memset(al, 0, sizeof(*al));
    LxAppEntry defs[6] = {
        { "htop",   "Monitor CPU", "xterm -bg #12151c -fg #e2e8f0 -e top",              0x10b981UL },
        { "net",    "Red / IP",    "xterm -bg #12151c -fg #e2e8f0 -e ip a",             0x06b6d4UL },
        { "dmesg",  "Logs Kernel", "xterm -bg #12151c -fg #e2e8f0 -e dmesg -w",         0x8b5cf6UL },
        { "disk",   "Espacio SD",  "xterm -bg #12151c -fg #e2e8f0 -e watch -n 2 df -h", 0xec4899UL },
        { "files",  "Archivos mc", "xterm -bg #12151c -fg #e2e8f0 -e mc",               0xf59e0bUL },
        { "calc",   "Calculadora", "xcalc",                                             0x3b82f6UL }
    };
    for (int i = 0; i < 6; i++) {
        al->items[al->count++] = defs[i];
    }
}

static LxAppEntry *find_or_add_app(LxAppList *al, const char *id) {
    for (size_t i = 0; i < al->count; i++) {
        if (strcmp(al->items[i].id, id) == 0) {
            return &al->items[i];
        }
    }
    if (al->count >= LX_MAX_APPS) return NULL;
    LxAppEntry *a = &al->items[al->count++];
    memset(a, 0, sizeof(*a));
    lx_strlcpy(a->id, id, sizeof(a->id));
    lx_strlcpy(a->name, id, sizeof(a->name));
    a->accent_rgb = 0x3b82f6UL;
    return a;
}

int lx_apps_load(LxAppList *al, const char *path) {
    memset(al, 0, sizeof(*al));
    LxConfig raw;
    lx_config_init(&raw);
    if (!path || lx_config_load(&raw, path, NULL) != 0) {
        lx_apps_load_defaults(al);
        return -1;
    }

    for (size_t i = 0; i < raw.count; i++) {
        const char *k = raw.items[i].key;
        const char *v = raw.items[i].val;
        if (strncmp(k, "app.", 4) != 0) continue;
        const char *rest = k + 4;
        const char *dot = strchr(rest, '.');
        if (!dot || dot == rest) continue;

        char id[32];
        size_t idlen = (size_t)(dot - rest);
        if (idlen >= sizeof(id)) idlen = sizeof(id) - 1;
        memcpy(id, rest, idlen);
        id[idlen] = '\0';

        const char *field = dot + 1;
        LxAppEntry *a = find_or_add_app(al, id);
        if (!a) continue;

        if (strcmp(field, "name") == 0) {
            lx_strlcpy(a->name, v, sizeof(a->name));
        } else if (strcmp(field, "cmd") == 0) {
            lx_strlcpy(a->cmd, v, sizeof(a->cmd));
        } else if (strcmp(field, "color") == 0) {
            a->accent_rgb = parse_hex_color(v, 0x3b82f6UL);
        }
    }

    size_t out = 0;
    for (size_t i = 0; i < al->count; i++) {
        if (al->items[i].cmd[0] != '\0') {
            if (out != i) al->items[out] = al->items[i];
            out++;
        }
    }
    al->count = out;
    if (al->count == 0) {
        lx_apps_load_defaults(al);
        return -1;
    }
    return 0;
}
