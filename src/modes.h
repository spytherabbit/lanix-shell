#ifndef LANIX_MODES_H
#define LANIX_MODES_H

#include "config.h"
#include <stddef.h>
#include <stdint.h>

#define LX_MAX_MODES       16
#define LX_MAX_APPS        32
#define LX_MAX_ARGV        24
#define LX_DEBOUNCE_MS     600ULL

typedef struct {
    char id[32];
    char label[64];
    char desc[128];
    char cmd[256];
    int  confirm;      /* 1 = ask confirmation unless suppressed in config.conf */
    int  needs_sync;   /* 1 = call sync() before executing */
} LxMode;

typedef struct {
    LxMode   items[LX_MAX_MODES];
    size_t   count;
    uint64_t last_fire_ms;
} LxModeList;

typedef struct {
    char id[32];
    char name[64];
    char cmd[256];
    unsigned long accent_rgb;
} LxAppEntry;

typedef struct {
    LxAppEntry items[LX_MAX_APPS];
    size_t     count;
} LxAppList;

/*
 * Parse and strictly validate a command string into argv[] without /bin/sh -c.
 * Rejects dangerous shell metacharacters: ; | & ` $ > < ( ) \n \r
 * Returns argc (>= 1) on success, or -1 if invalid/unsafe.
 */
int lx_parse_safe_argv(const char *cmd, char *buf, size_t buf_sz, char *argv[], int max_argv);

/* Returns 1 if cmd is a supported built-in target (builtin:recovery|loader|reboot|poweroff) */
int lx_mode_is_builtin(const char *cmd);

/* Returns 1 if cmd is either a valid builtin:* target or passes lx_parse_safe_argv() */
int lx_mode_validate_cmd(const char *cmd);

/* Load built-in default modes (poweroff, reboot, recovery, loader) */
void lx_modes_load_defaults(LxModeList *ml);

/* Load modes from a key=value modes.conf file (falls back to defaults if missing) */
int lx_modes_load(LxModeList *ml, const char *path);

/* Check whether a mode's confirmation dialog is suppressed in user config */
int lx_mode_is_confirm_suppressed(const LxConfig *cfg, const char *mode_id);

/* Set and atomically persist skip_confirm_<mode_id>=1 in config.conf */
int lx_mode_set_confirm_suppressed(LxConfig *cfg, const char *cfg_path, const char *mode_id, int suppress);

/* Enforce touch debounce cooldown. Returns 1 if allowed (and updates last_fire_ms), 0 if debounced. */
int lx_modes_debounce_check(LxModeList *ml, uint64_t now_ms, uint64_t cooldown_ms);

/*
 * Safely execute a mode:
 * - validates command (builtin:* or safe argv[], no shell)
 * - checks touch debounce
 * - calls sync() if mode->needs_sync
 * - if dry_run == 0, executes builtin reboot syscall or spawns argv[]
 * Returns 0 on success, -1 on validation/exec error, -2 on debounce, -3 on EPERM.
 */
int lx_mode_execute(LxModeList *ml, const LxMode *mode, int dry_run);

/* Load apps.conf (falls back to sensible defaults if missing) */
void lx_apps_load_defaults(LxAppList *al);
int lx_apps_load(LxAppList *al, const char *path);

#endif /* LANIX_MODES_H */
