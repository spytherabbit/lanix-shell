#include "config.h"
#include "modes.h"
#include "util.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void test_config_parser(void) {
    LxConfig cfg;
    lx_config_init(&cfg);

    const char *sample =
        "# comment line\n"
        "   \n"
        "wifi_iface = wlan0  \n"
        "  brightness_step=10\n"
        "battery_path = /sys/class/power_supply/battery\n"
        "skip_confirm_reboot = 1\n";

    int n = lx_config_parse_buf(&cfg, sample);
    assert(n == 4);
    assert(strcmp(lx_config_get(&cfg, "wifi_iface", ""), "wlan0") == 0);
    assert(lx_config_get_int(&cfg, "brightness_step", 0) == 10);
    assert(strcmp(lx_config_get(&cfg, "battery_path", ""), "/sys/class/power_supply/battery") == 0);
    assert(lx_mode_is_confirm_suppressed(&cfg, "reboot") == 1);
    assert(lx_mode_is_confirm_suppressed(&cfg, "poweroff") == 0);

    /* Corrupt non-INI text must return -1 */
    LxConfig bad;
    lx_config_init(&bad);
    assert(lx_config_parse_buf(&bad, "garbage without equals\nmore garbage\n") == -1);
    printf("[PASS] test_config_parser\n");
}

static void test_atomic_save_and_bak_recovery(void) {
    char dir[] = "/tmp/lanix_test_XXXXXX";
    assert(mkdtemp(dir) != NULL);

    char path[256], bak[256];
    snprintf(path, sizeof(path), "%s/config.conf", dir);
    snprintf(bak,  sizeof(bak),  "%s/config.conf.bak", dir);

    LxConfig cfg;
    lx_config_init(&cfg);
    lx_config_set(&cfg, "wifi_iface", "wlan0");
    lx_config_set(&cfg, "skip_confirm_reboot", "0");
    assert(lx_config_save_atomic(&cfg, path) == 0);

    /* Second save must create .bak containing previous version */
    lx_config_set(&cfg, "skip_confirm_reboot", "1");
    assert(lx_config_save_atomic(&cfg, path) == 0);
    assert(access(bak, R_OK) == 0);

    /* Load primary */
    LxConfig loaded;
    lx_config_init(&loaded);
    int used_bak = 0;
    assert(lx_config_load(&loaded, path, &used_bak) == 0);
    assert(used_bak == 0);
    assert(lx_config_get_int(&loaded, "skip_confirm_reboot", 0) == 1);

    /* Simulate power-cut corruption (NUL bytes in primary) -> must recover from .bak */
    int fd = open(path, O_WRONLY | O_TRUNC);
    assert(fd >= 0);
    const char zeros[16] = {0};
    assert(write(fd, zeros, sizeof(zeros)) == (ssize_t)sizeof(zeros));
    close(fd);

    LxConfig recovered;
    lx_config_init(&recovered);
    used_bak = 0;
    assert(lx_config_load(&recovered, path, &used_bak) == 0);
    assert(used_bak == 1);
    assert(strcmp(lx_config_get(&recovered, "wifi_iface", ""), "wlan0") == 0);
    assert(lx_config_get_int(&recovered, "skip_confirm_reboot", -1) == 0);

    /* Also test missing primary -> must recover from .bak */
    unlink(path);
    LxConfig rec2;
    lx_config_init(&rec2);
    used_bak = 0;
    assert(lx_config_load(&rec2, path, &used_bak) == 0);
    assert(used_bak == 1);

    unlink(bak);
    rmdir(dir);
    printf("[PASS] test_atomic_save_and_bak_recovery\n");
}

static void test_command_validator(void) {
    char buf[256];
    char *argv[LX_MAX_ARGV];

    /* Valid commands */
    int argc = lx_parse_safe_argv("/sbin/reboot recovery", buf, sizeof(buf), argv, LX_MAX_ARGV);
    assert(argc == 2);
    assert(strcmp(argv[0], "/sbin/reboot") == 0);
    assert(strcmp(argv[1], "recovery") == 0);
    assert(argv[2] == NULL);

    argc = lx_parse_safe_argv("xterm -title 'Mi Terminal' -bg #12151c", buf, sizeof(buf), argv, LX_MAX_ARGV);
    assert(argc == 5);
    assert(strcmp(argv[2], "Mi Terminal") == 0);

    /* Dangerous shell metacharacters MUST be rejected */
    assert(lx_parse_safe_argv("/sbin/reboot; rm -rf /",   buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("cat /etc/passwd | nc a 1", buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("/sbin/poweroff && id",     buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("echo `id`",              buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("echo $(id)",               buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("echo x > /tmp/pwn",        buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("cat < /etc/shadow",        buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("xterm -title 'unclosed",   buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    assert(lx_parse_safe_argv("   ",                      buf, sizeof(buf), argv, LX_MAX_ARGV) == -1);
    printf("[PASS] test_command_validator\n");
}

static void test_modes_and_debounce(void) {
    LxModeList ml;
    lx_modes_load_defaults(&ml);
    assert(ml.count == 4);

    /* Debounce check */
    assert(lx_modes_debounce_check(&ml, 1000, LX_DEBOUNCE_MS) == 1);
    assert(lx_modes_debounce_check(&ml, 1200, LX_DEBOUNCE_MS) == 0); /* 200ms < 600ms */
    assert(lx_modes_debounce_check(&ml, 1599, LX_DEBOUNCE_MS) == 0); /* 599ms < 600ms */
    assert(lx_modes_debounce_check(&ml, 1600, LX_DEBOUNCE_MS) == 1); /* 600ms allowed */

    /* Dry-run execution */
    ml.last_fire_ms = 0;
    assert(lx_mode_execute(&ml, &ml.items[0], 1) == 0);
    /* Immediate second call must be debounced (-2) */
    assert(lx_mode_execute(&ml, &ml.items[0], 1) == -2);

    /* Malicious mode command must be rejected (-1) */
    LxMode bad = { "bad", "Bad", "Bad", "/sbin/reboot; id", 1, 0 };
    ml.last_fire_ms = 0;
    assert(lx_mode_execute(&ml, &bad, 1) == -1);

    printf("[PASS] test_modes_and_debounce\n");
}

int main(void) {
    test_config_parser();
    test_atomic_save_and_bak_recovery();
    test_command_validator();
    test_modes_and_debounce();
    printf("ALL UNIT TESTS PASSED\n");
    return 0;
}
