#include "config.h"
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int lx_config_dir(char *out, size_t out_size) {
    if (!out || out_size == 0) return -1;
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] != '\0') {
        snprintf(out, out_size, "%s/lanix-shell", xdg);
        return 0;
    }
    const char *home = getenv("HOME");
    if (home && home[0] != '\0') {
        snprintf(out, out_size, "%s/.config/lanix-shell", home);
        return 0;
    }
    lx_strlcpy(out, "/tmp/lanix-shell-config", out_size);
    return 0;
}

void lx_config_init(LxConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
}

int lx_config_set(LxConfig *cfg, const char *key, const char *val) {
    if (!cfg || !key || !*key || !val) return -1;
    for (size_t i = 0; i < cfg->count; i++) {
        if (strcmp(cfg->items[i].key, key) == 0) {
            lx_strlcpy(cfg->items[i].val, val, LX_MAX_VAL_LEN);
            return 0;
        }
    }
    if (cfg->count >= LX_MAX_KV_PAIRS) return -1;
    lx_strlcpy(cfg->items[cfg->count].key, key, LX_MAX_KEY_LEN);
    lx_strlcpy(cfg->items[cfg->count].val, val, LX_MAX_VAL_LEN);
    cfg->count++;
    return 0;
}

const char *lx_config_get(const LxConfig *cfg, const char *key, const char *default_val) {
    if (!cfg || !key) return default_val;
    for (size_t i = 0; i < cfg->count; i++) {
        if (strcmp(cfg->items[i].key, key) == 0) {
            return cfg->items[i].val;
        }
    }
    return default_val;
}

int lx_config_get_int(const LxConfig *cfg, const char *key, int default_val) {
    const char *v = lx_config_get(cfg, key, NULL);
    if (!v || !*v) return default_val;
    char *end = NULL;
    long n = strtol(v, &end, 10);
    if (end == v) return default_val;
    return (int)n;
}

int lx_config_parse_buf(LxConfig *cfg, const char *buf) {
    if (!cfg || !buf) return -1;
    const char *p = buf;
    char line[LX_MAX_KEY_LEN + LX_MAX_VAL_LEN + 32];
    int parsed = 0;
    int bad_lines = 0;

    while (*p) {
        size_t len = 0;
        while (*p && *p != '\n') {
            if (len + 1 < sizeof(line)) {
                line[len++] = *p;
            }
            p++;
        }
        if (*p == '\n') p++;
        line[len] = '\0';

        /* Reject NUL/binary corruption heuristics */
        char *trimmed = lx_trim(line);
        if (*trimmed == '\0' || *trimmed == '#') continue;

        char *eq = strchr(trimmed, '=');
        if (!eq) {
            bad_lines++;
            continue;
        }
        *eq = '\0';
        char *k = lx_trim(trimmed);
        char *v = lx_trim(eq + 1);
        if (*k == '\0') {
            bad_lines++;
            continue;
        }
        if (lx_config_set(cfg, k, v) == 0) {
            parsed++;
        }
    }
    if (parsed == 0 && bad_lines > 0) {
        return -1; /* Corrupt / non-INI file */
    }
    return parsed;
}

static int read_entire_file(const char *path, char **out_buf, size_t *out_len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0 || st.st_size > 1024 * 1024) {
        close(fd);
        return -1;
    }
    size_t sz = (size_t)st.st_size;
    char *buf = (char *)malloc(sz + 1);
    if (!buf) {
        close(fd);
        return -1;
    }
    size_t total = 0;
    while (total < sz) {
        ssize_t r = read(fd, buf + total, sz - total);
        if (r <= 0) break;
        total += (size_t)r;
    }
    close(fd);
    /* Check for embedded NUL bytes (sign of flash/power-cut corruption) */
    for (size_t i = 0; i < total; i++) {
        if (buf[i] == '\0') {
            free(buf);
            return -1;
        }
    }
    buf[total] = '\0';
    *out_buf = buf;
    if (out_len) *out_len = total;
    return 0;
}

int lx_config_load(LxConfig *cfg, const char *path, int *used_backup) {
    if (!cfg || !path) return -1;
    if (used_backup) *used_backup = 0;

    char *buf = NULL;
    size_t len = 0;
    if (read_entire_file(path, &buf, &len) == 0) {
        if (len > 0 && lx_config_parse_buf(cfg, buf) >= 0) {
            free(buf);
            return 0;
        }
        free(buf);
    }

    /* Fallback to <path>.bak */
    char bak_path[LX_MAX_PATH_LEN + 16];
    snprintf(bak_path, sizeof(bak_path), "%s.bak", path);
    if (read_entire_file(bak_path, &buf, &len) == 0) {
        if (len > 0 && lx_config_parse_buf(cfg, buf) >= 0) {
            free(buf);
            if (used_backup) *used_backup = 1;
            return 0;
        }
        free(buf);
    }
    return -1;
}

static int fsync_parent_dir(const char *path) {
    char copy[LX_MAX_PATH_LEN];
    lx_strlcpy(copy, path, sizeof(copy));
    char *dir = dirname(copy);
    int dfd = open(dir, O_RDONLY | O_DIRECTORY);
    if (dfd < 0) return -1;
    int rc = fsync(dfd);
    close(dfd);
    return rc;
}

static int write_all_fsync(int fd, const char *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return fsync(fd);
}

static void copy_to_backup(const char *src_path, const char *bak_path) {
    char *buf = NULL;
    size_t len = 0;
    if (read_entire_file(src_path, &buf, &len) != 0 || len == 0) {
        return;
    }
    char bak_tmp[LX_MAX_PATH_LEN + 16];
    snprintf(bak_tmp, sizeof(bak_tmp), "%s.tmp", bak_path);
    int fd = open(bak_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        if (write_all_fsync(fd, buf, len) == 0) {
            close(fd);
            (void)rename(bak_tmp, bak_path);
            (void)fsync_parent_dir(bak_path);
        } else {
            close(fd);
            unlink(bak_tmp);
        }
    }
    free(buf);
}

int lx_config_save_atomic(const LxConfig *cfg, const char *path) {
    if (!cfg || !path) return -1;

    char dir_copy[LX_MAX_PATH_LEN];
    lx_strlcpy(dir_copy, path, sizeof(dir_copy));
    (void)lx_mkdir_p(dirname(dir_copy), 0755);

    char bak_path[LX_MAX_PATH_LEN];
    char tmp_path[LX_MAX_PATH_LEN + 16];
    snprintf(bak_path, sizeof(bak_path), "%s.bak", path);
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);

    /* Preserve previous valid primary as .bak before overwriting */
    copy_to_backup(path, bak_path);

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;

    const char *hdr = "# lanix-shell config (atomic key=value)\n";
    if (write_all_fsync(fd, hdr, strlen(hdr)) != 0) {
        close(fd);
        unlink(tmp_path);
        return -1;
    }

    char line[LX_MAX_KEY_LEN + LX_MAX_VAL_LEN + 8];
    for (size_t i = 0; i < cfg->count; i++) {
        int n = snprintf(line, sizeof(line), "%s=%s\n", cfg->items[i].key, cfg->items[i].val);
        if (n < 0) continue;
        size_t off = 0;
        size_t l = (size_t)n;
        while (off < l) {
            ssize_t w = write(fd, line + off, l - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                close(fd);
                unlink(tmp_path);
                return -1;
            }
            off += (size_t)w;
        }
    }

    if (fsync(fd) != 0) {
        close(fd);
        unlink(tmp_path);
        return -1;
    }
    if (close(fd) != 0) {
        unlink(tmp_path);
        return -1;
    }

    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        return -1;
    }
    (void)fsync_parent_dir(path);
    return 0;
}
