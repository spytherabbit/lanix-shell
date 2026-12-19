#ifndef LANIX_CONFIG_H
#define LANIX_CONFIG_H

#include <stddef.h>

#define LX_MAX_KV_PAIRS   128
#define LX_MAX_KEY_LEN    64
#define LX_MAX_VAL_LEN    256
#define LX_MAX_PATH_LEN   512

typedef struct {
    char key[LX_MAX_KEY_LEN];
    char val[LX_MAX_VAL_LEN];
} LxKvPair;

typedef struct {
    LxKvPair items[LX_MAX_KV_PAIRS];
    size_t count;
} LxConfig;

/* Resolve config dir: $XDG_CONFIG_HOME/lanix-shell or $HOME/.config/lanix-shell */
int lx_config_dir(char *out, size_t out_size);

/* Initialize empty config */
void lx_config_init(LxConfig *cfg);

/* Single-pass key=value parser from buffer. Returns number of pairs loaded, or -1 on format error. */
int lx_config_parse_buf(LxConfig *cfg, const char *buf);

/*
 * Load key=value file with automatic .bak fallback if primary is missing or unreadable/corrupt.
 * Sets *used_backup = 1 if loaded from .bak (optional, may be NULL).
 * Returns 0 on success, -1 if neither primary nor .bak could be loaded.
 */
int lx_config_load(LxConfig *cfg, const char *path, int *used_backup);

/*
 * Atomically write key=value file:
 * 1) Copy existing primary to <path>.bak (fsynced) if it exists
 * 2) Write to <path>.tmp -> fsync() -> close()
 * 3) rename(<path>.tmp, <path>) + fsync parent directory
 * Returns 0 on success, -1 on failure.
 */
int lx_config_save_atomic(const LxConfig *cfg, const char *path);

/* Lookup / mutate helpers */
const char *lx_config_get(const LxConfig *cfg, const char *key, const char *default_val);
int lx_config_get_int(const LxConfig *cfg, const char *key, int default_val);
int lx_config_set(LxConfig *cfg, const char *key, const char *val);

#endif /* LANIX_CONFIG_H */
