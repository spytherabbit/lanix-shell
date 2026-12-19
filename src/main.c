#include "config.h"
#include "modes.h"
#include "osk.h"
#include "sysinfo.h"
#include "ui.h"
#include "util.h"
#include "wm.h"

#include <X11/Xlib.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;

static void on_term(int sig) {
    (void)sig;
    g_running = 0;
}

static void on_sigchld(int sig) {
    (void)sig;
    int saved = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        /* reap child processes cleanly */
    }
    errno = saved;
}

int main(int argc, char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            printf("lanix-shell 0.1.2 (MIT, X11 2D)\n");
            return 0;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    struct sigaction sc;
    memset(&sc, 0, sizeof(sc));
    sc.sa_handler = on_sigchld;
    sc.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sc, NULL);

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "lanix-shell: cannot open X display (is DISPLAY set?)\n");
        return 1;
    }

    int screen = DefaultScreen(dpy);
    Window root = RootWindow(dpy, screen);
    int screen_w = DisplayWidth(dpy, screen);
    int screen_h = DisplayHeight(dpy, screen);

    char cfg_dir[LX_MAX_PATH_LEN];
    char cfg_path[LX_MAX_PATH_LEN + 32];
    char modes_path[LX_MAX_PATH_LEN + 32];
    char apps_path[LX_MAX_PATH_LEN + 32];

    lx_config_dir(cfg_dir, sizeof(cfg_dir));
    snprintf(cfg_path,   sizeof(cfg_path),   "%s/config.conf", cfg_dir);
    snprintf(modes_path, sizeof(modes_path), "%s/modes.conf",  cfg_dir);
    snprintf(apps_path,  sizeof(apps_path),  "%s/apps.conf",   cfg_dir);

    LxConfig cfg;
    lx_config_init(&cfg);
    int used_bak = 0;
    if (lx_config_load(&cfg, cfg_path, &used_bak) == 0) {
        if (used_bak) {
            fprintf(stderr, "lanix-shell: recovered config from %s.bak\n", cfg_path);
        }
    } else {
        (void)lx_config_load(&cfg, "/etc/lanix-shell/config.conf", NULL);
    }

    LxSysInfo sysinfo;
    lx_sysinfo_init(&sysinfo, &cfg);

    /* Restore the brightness saved in the previous session (brightness=1..100) */
    {
        int saved = lx_sysinfo_parse_brightness(lx_config_get(&cfg, "brightness", NULL));
        if (saved > 0) {
            if (lx_sysinfo_set_brightness_pct(&sysinfo, saved) != 0) {
                fprintf(stderr, "lanix-shell: could not restore brightness=%d\n", saved);
            }
        }
    }

    /* Keep the screen on while idle (no X screensaver blanking) */
    XSetScreenSaver(dpy, 0, 0, DontPreferBlanking, DefaultExposures);

    LxModeList modes;
    if (lx_modes_load(&modes, modes_path) != 0) {
        (void)lx_modes_load(&modes, "/etc/lanix-shell/modes.conf");
    }

    LxAppList apps;
    if (lx_apps_load(&apps, apps_path) != 0) {
        (void)lx_apps_load(&apps, "/etc/lanix-shell/apps.conf");
    }

    XFontStruct *shared_font = XLoadQueryFont(dpy, "9x15bold");
    if (!shared_font) shared_font = XLoadQueryFont(dpy, "fixed");

    LxWM wm;
    lx_wm_init(&wm, dpy, root, screen_w, screen_h, LX_TOP_BAR_H, shared_font);

    LxOSK osk;
    lx_osk_init(&osk, dpy, screen, root, screen_w, screen_h, shared_font);

    LxUI ui;
    lx_ui_init(&ui, dpy, screen, root, screen_w, screen_h,
               &cfg, cfg_path, &sysinfo, &modes, &apps, &wm, &osk);

    int xfd = ConnectionNumber(dpy);
    uint64_t last_poll_ms = lx_now_ms();

    while (g_running) {
        while (XPending(dpy) > 0) {
            XEvent ev;
            XNextEvent(dpy, &ev);

            int osk_rc = lx_osk_handle_event(&osk, &ev);
            if (osk_rc == 2) {
                lx_osk_set_visible(&osk, 0);
                lx_wm_set_osk_height(&wm, 0);
                lx_ui_draw_bar(&ui);
                continue;
            } else if (osk_rc == 1) {
                continue;
            }

            if (lx_wm_handle_event(&wm, &ev)) {
                if (ui.overlay != OVERLAY_NONE) XRaiseWindow(dpy, ui.overlay_win);
                if (osk.visible) XRaiseWindow(dpy, osk.win);
                XRaiseWindow(dpy, ui.bar_win);
                lx_ui_draw_bar(&ui);
            }
            lx_ui_handle_event(&ui, &ev);
        }

        uint64_t tnow = lx_now_ms();
        int timeout_ms = 1000;
        int t_osk = lx_osk_next_timeout_ms(&osk, tnow);
        int t_ui  = lx_ui_next_timeout_ms(&ui, tnow);
        if (t_osk >= 0 && t_osk < timeout_ms) timeout_ms = t_osk;
        if (t_ui  >= 0 && t_ui  < timeout_ms) timeout_ms = t_ui;

        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(xfd, &fds);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;

        int sr = select(xfd + 1, &fds, NULL, NULL, &tv);
        if (sr < 0 && errno != EINTR) {
            break;
        }

        uint64_t now = lx_now_ms();
        lx_osk_tick(&osk, now);
        lx_ui_tick(&ui, now);
        if (now - last_poll_ms >= 2000ULL) {
            last_poll_ms = now;
            lx_sysinfo_poll(&sysinfo);
            lx_ui_draw_bar(&ui);
        }
    }

    lx_ui_flush_brightness(&ui);
    lx_ui_destroy(&ui);
    lx_osk_destroy(&osk);
    lx_wm_destroy(&wm);
    if (shared_font) XFreeFont(dpy, shared_font);
    XCloseDisplay(dpy);
    return 0;
}
