#ifndef LANIX_UTIL_H
#define LANIX_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Monotonic timestamp in milliseconds */
uint64_t lx_now_ms(void);

/* Trim leading and trailing ASCII whitespace in-place; returns pointer inside buf */
char *lx_trim(char *s);

/* Safe string copy that always NUL-terminates */
void lx_strlcpy(char *dst, const char *src, size_t dst_size);

/* Ensure directory (and missing parents) exists. Returns 0 on success. */
int lx_mkdir_p(const char *path, unsigned int mode);

/* Read first line of a small text file (e.g. sysfs) into buf. Returns 0 on success. */
int lx_read_file_line(const char *path, char *buf, size_t buf_size);

/* Write a short string to a file (e.g. sysfs brightness). Returns 0 on success. */
int lx_write_file_str(const char *path, const char *val);

/* Check if the executable in cmd_line (first token) exists and is executable on $PATH. Returns 1 if installed, 0 otherwise. */
int util_cmd_installed(const char *cmd_line);

/* Launch an argv[] command non-blockingly (fork + setsid + execvp). Returns child pid or -1. */
int lx_spawn_argv(char *const argv[]);

#endif /* LANIX_UTIL_H */
