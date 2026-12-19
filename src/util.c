#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

uint64_t lx_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
}

char *lx_trim(char *s) {
    if (!s) return s;
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

void lx_strlcpy(char *dst, const char *src, size_t dst_size) {
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_size) n = dst_size - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int lx_mkdir_p(const char *path, unsigned int mode) {
    char tmp[512];
    if (!path || !*path) return -1;
    lx_strlcpy(tmp, path, sizeof(tmp));
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, (mode_t)mode) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, (mode_t)mode) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

int lx_read_file_line(const char *path, char *buf, size_t buf_size) {
    if (!path || !buf || buf_size == 0) return -1;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t r = read(fd, buf, buf_size - 1);
    close(fd);
    if (r <= 0) {
        buf[0] = '\0';
        return -1;
    }
    buf[r] = '\0';
    char *nl = strchr(buf, '\n');
    if (nl) *nl = '\0';
    nl = strchr(buf, '\r');
    if (nl) *nl = '\0';
    return 0;
}

int lx_write_file_str(const char *path, const char *val) {
    if (!path || !val) return -1;
    int fd = open(path, O_WRONLY | O_TRUNC);
    if (fd < 0) return -1;
    size_t len = strlen(val);
    ssize_t w = write(fd, val, len);
    close(fd);
    return (w == (ssize_t)len) ? 0 : -1;
}

static int is_exec_file(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    if (!S_ISREG(st.st_mode)) return 0;
    return (access(path, X_OK) == 0) ? 1 : 0;
}

int util_cmd_installed(const char *cmd_line) {
    if (!cmd_line) return 0;
    while (*cmd_line && isspace((unsigned char)*cmd_line)) cmd_line++;
    if (!*cmd_line) return 0;

    char prog[256];
    size_t pi = 0;
    char quote = 0;
    if (*cmd_line == '\'' || *cmd_line == '"') {
        quote = *cmd_line++;
    }
    while (*cmd_line && pi + 1 < sizeof(prog)) {
        if (quote) {
            if (*cmd_line == quote) break;
        } else if (isspace((unsigned char)*cmd_line)) {
            break;
        }
        prog[pi++] = *cmd_line++;
    }
    prog[pi] = '\0';
    if (pi == 0) return 0;

    if (strchr(prog, '/') != NULL) {
        return is_exec_file(prog);
    }

    const char *path_env = getenv("PATH");
    if (!path_env || !*path_env) {
        path_env = "/usr/local/bin:/usr/bin:/bin:/usr/local/sbin:/usr/sbin:/sbin";
    }

    const char *p = path_env;
    char candidate[512];
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t dlen = colon ? (size_t)(colon - p) : strlen(p);
        if (dlen == 0) {
            snprintf(candidate, sizeof(candidate), "./%s", prog);
        } else if (dlen + 1 + pi < sizeof(candidate)) {
            memcpy(candidate, p, dlen);
            candidate[dlen] = '/';
            memcpy(candidate + dlen + 1, prog, pi + 1);
        } else {
            candidate[0] = '\0';
        }
        if (candidate[0] != '\0' && is_exec_file(candidate)) {
            return 1;
        }
        if (!colon) break;
        p = colon + 1;
    }
    return 0;
}

int lx_spawn_argv(char *const argv[]) {
    if (!argv || !argv[0]) return -1;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        (void)setsid();
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            if (devnull > 2) close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    return (int)pid;
}
