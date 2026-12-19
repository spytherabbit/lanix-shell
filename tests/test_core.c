#include "config.h"
#include "modes.h"
#include "osk.h"
#include "sysinfo.h"
#include "util.h"

#include <assert.h>
#include <fcntl.h>
#include <sys/stat.h>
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
        "  backlight_max=128\n"
        "default_terminal = xterm\n"
        "skip_confirm_reboot = 1\n";

    int n = lx_config_parse_buf(&cfg, sample);
    assert(n == 4);
    assert(strcmp(lx_config_get(&cfg, "wifi_iface", ""), "wlan0") == 0);
    assert(lx_config_get_int(&cfg, "backlight_max", 0) == 128);
    assert(strcmp(lx_config_get(&cfg, "default_terminal", ""), "xterm") == 0);
    assert(lx_mode_is_confirm_suppressed(&cfg, "reboot") == 1);
    assert(lx_mode_is_confirm_suppressed(&cfg, "poweroff") == 0);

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

    lx_config_set(&cfg, "skip_confirm_reboot", "1");
    assert(lx_config_save_atomic(&cfg, path) == 0);
    assert(access(bak, R_OK) == 0);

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

static void test_backlight_max_scaling(void) {
    /* override=0 uses sysfs_max */
    assert(lx_sysinfo_effective_max(255, 0) == 255);
    /* override=128 clamps below sysfs_max=255 (Lanix E7 50% raw = 100% real) */
    assert(lx_sysinfo_effective_max(255, 128) == 128);
    /* override larger than sysfs_max clamps to sysfs_max */
    assert(lx_sysinfo_effective_max(100, 128) == 100);

    /* raw_to_pct & pct_to_raw across 0..128 */
    assert(lx_sysinfo_raw_to_pct(0, 128) == 0);
    assert(lx_sysinfo_raw_to_pct(64, 128) == 50);
    assert(lx_sysinfo_raw_to_pct(128, 128) == 100);
    assert(lx_sysinfo_raw_to_pct(255, 128) == 100); /* clamped cleanly */

    assert(lx_sysinfo_pct_to_raw(100, 128) == 128);
    assert(lx_sysinfo_pct_to_raw(50, 128) == 64);
    assert(lx_sysinfo_pct_to_raw(10, 128) == 13);
    assert(lx_sysinfo_pct_to_raw(5, 128) >= 1);
    printf("[PASS] test_backlight_max_scaling\n");
}

static void test_command_validator_and_builtins(void) {
    char buf[256];
    char *argv[LX_MAX_ARGV];

    int argc = lx_parse_safe_argv("/sbin/reboot", buf, sizeof(buf), argv, LX_MAX_ARGV);
    assert(argc == 1);
    assert(strcmp(argv[0], "/sbin/reboot") == 0);

    argc = lx_parse_safe_argv("xterm -title 'Mi Terminal' -bg #12151c", buf, sizeof(buf), argv, LX_MAX_ARGV);
    assert(argc == 5);
    assert(strcmp(argv[2], "Mi Terminal") == 0);

    /* Builtin targets */
    assert(lx_mode_is_builtin("builtin:recovery") == 1);
    assert(lx_mode_is_builtin("builtin:loader") == 1);
    assert(lx_mode_is_builtin("builtin:reboot") == 1);
    assert(lx_mode_is_builtin("builtin:poweroff") == 1);
    assert(lx_mode_is_builtin("builtin:evil") == 0);

    assert(lx_mode_validate_cmd("builtin:recovery") == 1);
    assert(lx_mode_validate_cmd("builtin:loader") == 1);
    assert(lx_mode_validate_cmd("builtin:unknown") == 0);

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
    printf("[PASS] test_command_validator_and_builtins\n");
}

static void test_modes_and_debounce(void) {
    LxModeList ml;
    lx_modes_load_defaults(&ml);
    assert(ml.count == 4);
    assert(strcmp(ml.items[2].cmd, "builtin:recovery") == 0);
    assert(strcmp(ml.items[3].cmd, "builtin:loader") == 0);

    assert(lx_modes_debounce_check(&ml, 1000, LX_DEBOUNCE_MS) == 1);
    assert(lx_modes_debounce_check(&ml, 1200, LX_DEBOUNCE_MS) == 0);
    assert(lx_modes_debounce_check(&ml, 1599, LX_DEBOUNCE_MS) == 0);
    assert(lx_modes_debounce_check(&ml, 1600, LX_DEBOUNCE_MS) == 1);

    /* Dry-run builtin:recovery execution */
    ml.last_fire_ms = 0;
    assert(lx_mode_execute(&ml, &ml.items[2], 1) == 0);
    assert(lx_mode_execute(&ml, &ml.items[2], 1) == -2); /* debounced */

    LxMode bad = { "bad", "Bad", "Bad", "/sbin/reboot; id", 1, 0 };
    ml.last_fire_ms = 0;
    assert(lx_mode_execute(&ml, &bad, 1) == -1);

    LxMode bad_builtin = { "bad2", "Bad2", "Bad2", "builtin:nope", 1, 0 };
    ml.last_fire_ms = 0;
    assert(lx_mode_execute(&ml, &bad_builtin, 1) == -1);
    printf("[PASS] test_modes_and_debounce\n");
}

static void test_cmd_installed(void) {
    assert(util_cmd_installed("sh") == 1);
    assert(util_cmd_installed("/bin/sh") == 1);
    assert(util_cmd_installed("sh -c echo") == 1);
    assert(util_cmd_installed("lanix_definitely_nonexistent_bin_999") == 0);
    assert(util_cmd_installed("/nonexistent/path/bin_999") == 0);
    assert(util_cmd_installed("") == 0);
    assert(util_cmd_installed("   ") == 0);
    printf("[PASS] test_cmd_installed\n");
}


static void test_brightness_persistence(void) {
    /* Parsing of brightness= values */
    assert(lx_sysinfo_parse_brightness("50") == 50);
    assert(lx_sysinfo_parse_brightness("1") == 1);
    assert(lx_sysinfo_parse_brightness("100") == 100);
    assert(lx_sysinfo_parse_brightness(" 70 ") == 70);
    assert(lx_sysinfo_parse_brightness(NULL) == -1);
    assert(lx_sysinfo_parse_brightness("") == -1);
    assert(lx_sysinfo_parse_brightness("0") == -1);
    assert(lx_sysinfo_parse_brightness("101") == -1);
    assert(lx_sysinfo_parse_brightness("-5") == -1);
    assert(lx_sysinfo_parse_brightness("abc") == -1);
    assert(lx_sysinfo_parse_brightness("50%") == -1);

    char dir[] = "/tmp/lanix_test_bri_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char cfgp[256], bl[300], blmax[400];
    snprintf(cfgp, sizeof(cfgp), "%s/config.conf", dir);

    /* Fake backlight sysfs: max 255, current 255 */
    snprintf(bl, sizeof(bl), "%s/bl", dir);
    assert(mkdir(bl, 0755) == 0);
    char path[400];
    snprintf(blmax, sizeof(blmax), "%s/max_brightness", bl);
    int fd = open(blmax, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0 && write(fd, "255\n", 4) == 4); close(fd);
    snprintf(path, sizeof(path), "%s/brightness", bl);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0 && write(fd, "255\n", 4) == 4); close(fd);

    LxConfig cfg;
    lx_config_init(&cfg);
    lx_config_set(&cfg, "backlight_max", "128");
    lx_config_set(&cfg, "backlight_path", bl);
    lx_config_set(&cfg, "default_terminal", "xterm");
    assert(lx_config_save_atomic(&cfg, cfgp) == 0);

    /* Simulate user pressing '-' twice: 100% -> 80% */
    LxSysInfo si;
    lx_sysinfo_init(&si, &cfg);
    assert(si.backlight_eff_max == 128);
    assert(lx_sysinfo_adjust_brightness(&si, -10) == 0);
    assert(lx_sysinfo_adjust_brightness(&si, -10) == 0);
    assert(si.backlight_pct == 80);
    lx_config_set(&cfg, "brightness", "80");
    assert(lx_config_save_atomic(&cfg, cfgp) == 0);

    /* "Reboot": hardware back at 255, reload config -> restore 80% = raw 102 */
    fd = open(path, O_WRONLY | O_TRUNC); assert(fd >= 0 && write(fd, "255\n", 4) == 4); close(fd);
    LxConfig cfg2;
    lx_config_init(&cfg2);
    assert(lx_config_load(&cfg2, cfgp, NULL) == 0);
    int saved = lx_sysinfo_parse_brightness(lx_config_get(&cfg2, "brightness", NULL));
    assert(saved == 80);
    LxSysInfo si2;
    lx_sysinfo_init(&si2, &cfg2);
    assert(si2.backlight_pct == 100);
    assert(lx_sysinfo_set_brightness_pct(&si2, saved) == 0);
    char buf[32];
    assert(lx_read_file_line(path, buf, sizeof(buf)) == 0);
    assert(atoi(buf) == 102);
    assert(si2.backlight_pct == 80);
    /* Other keys preserved by the atomic rewrite */
    assert(strcmp(lx_config_get(&cfg2, "default_terminal", ""), "xterm") == 0);
    assert(lx_config_get_int(&cfg2, "backlight_max", 0) == 128);
    /* .bak exists (atomic writer keeps backup) */
    char bak[300];
    snprintf(bak, sizeof(bak), "%s.bak", cfgp);
    assert(access(bak, R_OK) == 0);
    /* Invalid set rejected */
    assert(lx_sysinfo_set_brightness_pct(&si2, 0) == -1);
    assert(lx_sysinfo_set_brightness_pct(&si2, 101) == -1);

    unlink(path); unlink(blmax); rmdir(bl);
    unlink(bak); unlink(cfgp);
    char tmp[300]; snprintf(tmp, sizeof(tmp), "%s.tmp", cfgp); unlink(tmp);
    rmdir(dir);
    printf("[PASS] test_brightness_persistence\n");
}

static void test_osk_layout_keys(void) {
    for (int layer = 0; layer <= 1; layer++) {
        assert(lx_osk_layout_count(layer, XK_Up, NULL) >= 1);
        assert(lx_osk_layout_count(layer, XK_Down, NULL) >= 1);
        assert(lx_osk_layout_count(layer, XK_Left, NULL) >= 1);
        assert(lx_osk_layout_count(layer, XK_Right, NULL) >= 1);
        assert(lx_osk_layout_count(layer, XK_BackSpace, NULL) >= 1);
        if (layer == 0) assert(lx_osk_layout_count(layer, XK_Return, NULL) >= 1);
        assert(lx_osk_layout_count(layer, XK_space, NULL) >= 1);
    }
    /* Pipe clearly present on the symbols layer as its own key labelled "|" */
    assert(lx_osk_layout_count(1, XK_bar, "|") >= 1);
    /* Letters still present */
    assert(lx_osk_layout_count(0, XK_q, NULL) == 1);
    assert(lx_osk_layout_count(0, XK_m, NULL) == 1);
    printf("[PASS] test_osk_layout_keys\n");
}

int main(void) {
    test_config_parser();
    test_atomic_save_and_bak_recovery();
    test_backlight_max_scaling();
    test_command_validator_and_builtins();
    test_modes_and_debounce();
    test_cmd_installed();
    test_brightness_persistence();
    test_osk_layout_keys();
    printf("ALL UNIT TESTS PASSED\n");
    return 0;
}
