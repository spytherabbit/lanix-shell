#include "ui.h"
#include "util.h"

#include <X11/extensions/XTest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int x, y, w, h;
} Rect;

typedef struct {
    const char    *cfg_key;
    const char    *label;
    const char    *fallback;
    unsigned long  accent_rgb;
    const char    *candidates[10];
} PrimaryRole;

#define LX_PRIMARY_ROLES 5

static const PrimaryRole PRIMARY_ROLES[LX_PRIMARY_ROLES] = {
    {
        "default_terminal", "Terminal", "xterm", 0x3b82f6UL,
        { "xterm", "uxterm", "rxvt", "urxvt", "lxterminal", "sakura", "xfce4-terminal", "st", NULL }
    },
    {
        "default_files", "Archivos", "pcmanfm", 0xf59e0bUL,
        { "pcmanfm", "thunar", "mc", "ranger", "lf", "nnn", "rox", NULL }
    },
    {
        "default_browser", "Navegador", "netsurf-gtk", 0x10b981UL,
        { "netsurf-gtk", "netsurf", "dillo", "midori", "falkon", "chromium", "firefox-esr", "links2", "lynx", NULL }
    },
    {
        "default_editor", "Editor", "nano", 0x8b5cf6UL,
        { "nano", "mousepad", "leafpad", "geany", "micro", "vim", "vi", NULL }
    },
    {
        "default_network", "Red", "nmtui", 0x06b6d4UL,
        { "nmtui", "nm-connection-editor", "wicd-curses", "wpa_gui", "connman-gtk", NULL }
    }
};

static int is_cli_app(const char *prog) {
    const char *clis[] = {
        "nano", "vim", "vi", "micro", "mc", "ranger", "lf", "nnn",
        "nmtui", "wicd-curses", "lynx", "links2", NULL
    };
    for (int i = 0; clis[i] != NULL; i++) {
        if (strcmp(prog, clis[i]) == 0) return 1;
    }
    return 0;
}

static const char *get_role_app(const LxUI *ui, int r) {
    const char *v = lx_config_get(ui->cfg, PRIMARY_ROLES[r].cfg_key, PRIMARY_ROLES[r].fallback);
    return (v && *v) ? v : PRIMARY_ROLES[r].fallback;
}

static int pt_in(Rect r, int px, int py) {
    return (px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h);
}

static XFontStruct *load_best_font(Display *dpy, int bold) {
    const char *candidates_bold[] = {
        "-misc-fixed-bold-r-normal--15-140-75-75-c-90-iso8859-1",
        "9x15bold",
        "-misc-fixed-bold-r-normal--13-120-75-75-c-70-iso8859-1",
        "fixed",
        NULL
    };
    const char *candidates_reg[] = {
        "-misc-fixed-medium-r-normal--14-130-75-75-c-70-iso8859-1",
        "7x14",
        "8x13",
        "fixed",
        NULL
    };
    const char **list = bold ? candidates_bold : candidates_reg;
    for (int i = 0; list[i] != NULL; i++) {
        XFontStruct *f = XLoadQueryFont(dpy, list[i]);
        if (f) return f;
    }
    return NULL;
}

static void draw_text_centered(Display *dpy, Drawable d, GC gc, XFontStruct *f,
                               Rect r, const char *txt, unsigned long fg) {
    if (!txt) return;
    int len = (int)strlen(txt);
    int tw = f ? XTextWidth(f, txt, len) : (len * 7);
    int asc = f ? f->ascent : 10;
    int desc = f ? f->descent : 3;
    int tx = r.x + (r.w - tw) / 2;
    int ty = r.y + (r.h + asc - desc) / 2;
    if (f) XSetFont(dpy, gc, f->fid);
    XSetForeground(dpy, gc, fg);
    XDrawString(dpy, d, gc, tx, ty, txt, len);
}

static void draw_text_left(Display *dpy, Drawable d, GC gc, XFontStruct *f,
                           int x, int y, int h, const char *txt, unsigned long fg) {
    if (!txt) return;
    int len = (int)strlen(txt);
    int asc = f ? f->ascent : 10;
    int desc = f ? f->descent : 3;
    int ty = y + (h + asc - desc) / 2;
    if (f) XSetFont(dpy, gc, f->fid);
    XSetForeground(dpy, gc, fg);
    XDrawString(dpy, d, gc, x, ty, txt, len);
}

static void draw_button(Display *dpy, Drawable d, GC gc, XFontStruct *f,
                        Rect r, const char *label,
                        unsigned long bg, unsigned long border, unsigned long fg) {
    XSetForeground(dpy, gc, bg);
    XFillRectangle(dpy, d, gc, r.x, r.y, (unsigned int)r.w, (unsigned int)r.h);
    XSetForeground(dpy, gc, border);
    XDrawRectangle(dpy, d, gc, r.x, r.y, (unsigned int)(r.w - 1), (unsigned int)(r.h - 1));
    draw_text_centered(dpy, d, gc, f, r, label, fg);
}

/* Top bar button geometry */
static Rect bar_rect_apps(void)    { Rect r = { 6, 5, 74, 30 }; return r; }
static Rect bar_rect_kb(void)      { Rect r = { 86, 5, 52, 30 }; return r; }
static Rect bar_rect_scroll_up(void)   { Rect r = { 144, 5, 42, 30 }; return r; }
static Rect bar_rect_scroll_down(void) { Rect r = { 190, 5, 42, 30 }; return r; }
static Rect bar_rect_win(void)     { Rect r = { 238, 5, 128, 30 }; return r; }
static Rect bar_rect_close(void)   { Rect r = { 370, 5, 34, 30 }; return r; }

static Rect bar_rect_power(int w)  { Rect r = { w - 80, 5, 74, 30 }; return r; }
static Rect bar_rect_bplus(int w)  { Rect r = { w - 280, 5, 30, 30 }; return r; }
static Rect bar_rect_bminus(int w) { Rect r = { w - 356, 5, 30, 30 }; return r; }

void lx_ui_init(LxUI *ui, Display *dpy, int screen, Window root,
                int screen_w, int screen_h,
                LxConfig *cfg, const char *cfg_path,
                LxSysInfo *sysinfo, LxModeList *modes, LxAppList *apps,
                LxWM *wm, LxOSK *osk) {
    memset(ui, 0, sizeof(*ui));
    ui->dpy = dpy;
    ui->screen = screen;
    ui->root = root;
    ui->screen_w = screen_w;
    ui->screen_h = screen_h;
    ui->cfg = cfg;
    if (cfg_path) lx_strlcpy(ui->cfg_path, cfg_path, sizeof(ui->cfg_path));
    ui->sysinfo = sysinfo;
    ui->modes = modes;
    ui->apps = apps;
    ui->wm = wm;
    ui->osk = osk;
    ui->confirm_mode_idx = -1;
    {
        int ev_b, err_b, maj, min;
        ui->xtest_avail = XTestQueryExtension(dpy, &ev_b, &err_b, &maj, &min) ? 1 : 0;
    }

    ui->font = load_best_font(dpy, 0);
    ui->font_bold = load_best_font(dpy, 1);
    if (!ui->font) ui->font = ui->font_bold;
    if (!ui->font_bold) ui->font_bold = ui->font;

    XSetWindowAttributes swa;
    memset(&swa, 0, sizeof(swa));
    swa.override_redirect = True;
    swa.background_pixel  = 0x11151dUL;
    swa.event_mask        = ExposureMask | ButtonPressMask;
    ui->bg_win = XCreateWindow(
        dpy, root,
        0, LX_TOP_BAR_H,
        (unsigned int)screen_w, (unsigned int)(screen_h - LX_TOP_BAR_H),
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWOverrideRedirect | CWBackPixel | CWEventMask, &swa
    );

    swa.background_pixel = 0x1c222eUL;
    swa.event_mask       = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                           PointerMotionMask | LeaveWindowMask;
    ui->bar_win = XCreateWindow(
        dpy, root,
        0, 0,
        (unsigned int)screen_w, (unsigned int)LX_TOP_BAR_H,
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWOverrideRedirect | CWBackPixel | CWEventMask, &swa
    );

    swa.background_pixel = 0x141821UL;
    swa.event_mask       = ExposureMask | ButtonPressMask;
    ui->overlay_win = XCreateWindow(
        dpy, root,
        0, LX_TOP_BAR_H,
        (unsigned int)screen_w, (unsigned int)(screen_h - LX_TOP_BAR_H),
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWOverrideRedirect | CWBackPixel | CWEventMask, &swa
    );

    ui->gc = XCreateGC(dpy, ui->bar_win, 0, NULL);

    lx_wm_ignore_window(wm, ui->bg_win);
    lx_wm_ignore_window(wm, ui->bar_win);
    lx_wm_ignore_window(wm, ui->overlay_win);
    lx_wm_ignore_window(wm, osk->win);

    XMapWindow(dpy, ui->bg_win);
    XLowerWindow(dpy, ui->bg_win);
    XMapRaised(dpy, ui->bar_win);
    lx_ui_draw_bg(ui);
    lx_ui_draw_bar(ui);
    XFlush(dpy);
}

void lx_ui_destroy(LxUI *ui) {
    if (!ui || !ui->dpy) return;
    if (ui->gc) XFreeGC(ui->dpy, ui->gc);
    if (ui->font_bold && ui->font_bold != ui->font) XFreeFont(ui->dpy, ui->font_bold);
    if (ui->font) XFreeFont(ui->dpy, ui->font);
    if (ui->overlay_win) XDestroyWindow(ui->dpy, ui->overlay_win);
    if (ui->bar_win) XDestroyWindow(ui->dpy, ui->bar_win);
    if (ui->bg_win) XDestroyWindow(ui->dpy, ui->bg_win);
}

static void show_toast(LxUI *ui, const char *msg) {
    lx_strlcpy(ui->status_toast, msg, sizeof(ui->status_toast));
    ui->toast_until_ms = lx_now_ms() + 2600ULL;
    if (ui->overlay != OVERLAY_NONE) {
        lx_ui_draw_overlay(ui);
    } else {
        lx_ui_draw_bg(ui);
    }
}

void lx_ui_set_overlay(LxUI *ui, LxOverlayState state) {
    ui->overlay = state;
    if (state != OVERLAY_DRAWER) {
        ui->drawer_edit_defaults = 0;
    }
    if (state == OVERLAY_NONE) {
        XUnmapWindow(ui->dpy, ui->overlay_win);
        lx_wm_focus_active(ui->wm);
        XRaiseWindow(ui->dpy, ui->bar_win);
        if (ui->osk->visible) XRaiseWindow(ui->dpy, ui->osk->win);
    } else {
        XMapRaised(ui->dpy, ui->overlay_win);
        XRaiseWindow(ui->dpy, ui->bar_win);
        lx_ui_draw_overlay(ui);
    }
    lx_ui_draw_bar(ui);
    XFlush(ui->dpy);
}

void lx_ui_draw_bg(LxUI *ui) {
    Display *dpy = ui->dpy;
    GC gc = ui->gc;
    int w = ui->screen_w;
    int h = ui->screen_h - LX_TOP_BAR_H;

    XSetForeground(dpy, gc, 0x11151dUL);
    XFillRectangle(dpy, ui->bg_win, gc, 0, 0, (unsigned int)w, (unsigned int)h);

    int cw = 480, ch = 186;
    int cx = (w - cw) / 2;
    int cy = (h - ch) / 2 - 20;

    XSetForeground(dpy, gc, 0x191f2bUL);
    XFillRectangle(dpy, ui->bg_win, gc, cx, cy, (unsigned int)cw, (unsigned int)ch);
    XSetForeground(dpy, gc, 0x2c3548UL);
    XDrawRectangle(dpy, ui->bg_win, gc, cx, cy, (unsigned int)(cw - 1), (unsigned int)(ch - 1));
    XSetForeground(dpy, gc, 0x3b82f6UL);
    XFillRectangle(dpy, ui->bg_win, gc, cx, cy, (unsigned int)cw, 4);

    Rect r_title = { cx, cy + 24, cw, 28 };
    Rect r_sub   = { cx, cy + 60, cw, 24 };
    Rect r_hint  = { cx, cy + 100, cw, 24 };
    Rect r_hint2 = { cx, cy + 130, cw, 24 };

    draw_text_centered(dpy, ui->bg_win, gc, ui->font_bold, r_title, "lanix-shell v0.1.2", 0xf8fafcUL);
    draw_text_centered(dpy, ui->bg_win, gc, ui->font,      r_sub,   "Debian 12 Xorg 2D (modesetting + libinput)  |  1024x600", 0x94a3b8UL);
    draw_text_centered(dpy, ui->bg_win, gc, ui->font,      r_hint,  "[Apps] cajon y predeterminadas  |  [KB] teclado tactil", 0xcbd5e1UL);
    draw_text_centered(dpy, ui->bg_win, gc, ui->font,      r_hint2, "Ventanas flotantes: arrastra barra, redimensiona esquina, [M] max", 0x64748bUL);

    if (ui->status_toast[0] != '\0' && lx_now_ms() < ui->toast_until_ms) {
        Rect rt = { (w - 500) / 2, h - 54, 500, 34 };
        draw_button(dpy, ui->bg_win, gc, ui->font, rt, ui->status_toast, 0x1e293bUL, 0x3b82f6UL, 0xf8fafcUL);
    }
    XFlush(dpy);
}

void lx_ui_draw_bar(LxUI *ui) {
    Display *dpy = ui->dpy;
    GC gc = ui->gc;
    int w = ui->screen_w;

    XSetForeground(dpy, gc, 0x1c222eUL);
    XFillRectangle(dpy, ui->bar_win, gc, 0, 0, (unsigned int)w, LX_TOP_BAR_H);
    XSetForeground(dpy, gc, 0x2e3748UL);
    XDrawLine(dpy, ui->bar_win, gc, 0, LX_TOP_BAR_H - 1, w, LX_TOP_BAR_H - 1);

    unsigned long apps_bg = (ui->overlay == OVERLAY_DRAWER) ? 0x2563ebUL : 0x283142UL;
    unsigned long kb_bg   = ui->osk->visible ? 0x2563ebUL : 0x283142UL;
    draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_apps(), "Apps", apps_bg, 0x3e4b63UL, 0xf8fafcUL);
    draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_kb(),   "KB",   kb_bg,   0x3e4b63UL, 0xf8fafcUL);

    /* Universal scroll up/down buttons (always visible, even with OSK closed) */
    {
        Rect su = bar_rect_scroll_up();
        Rect sd = bar_rect_scroll_down();
        draw_button(dpy, ui->bar_win, gc, ui->font_bold, su, "",
                    ui->scroll_held == 4 ? 0x3b82f6UL : 0x283142UL, 0x3e4b63UL, 0xf8fafcUL);
        draw_button(dpy, ui->bar_win, gc, ui->font_bold, sd, "",
                    ui->scroll_held == 5 ? 0x3b82f6UL : 0x283142UL, 0x3e4b63UL, 0xf8fafcUL);
        XSetForeground(dpy, gc, 0xf8fafcUL);
        int cx = su.x + su.w / 2, cy = su.y + su.h / 2;
        XPoint up[3] = { {(short)cx, (short)(cy - 8)}, {(short)(cx - 10), (short)(cy + 6)}, {(short)(cx + 10), (short)(cy + 6)} };
        XFillPolygon(dpy, ui->bar_win, gc, up, 3, Convex, CoordModeOrigin);
        cx = sd.x + sd.w / 2; cy = sd.y + sd.h / 2;
        XPoint dn[3] = { {(short)cx, (short)(cy + 8)}, {(short)(cx - 10), (short)(cy - 6)}, {(short)(cx + 10), (short)(cy - 6)} };
        XFillPolygon(dpy, ui->bar_win, gc, dn, 3, Convex, CoordModeOrigin);
    }

    const char *wtitle = lx_wm_active_title(ui->wm);
    if (wtitle) {
        char label[48];
        if (ui->wm->count > 1) {
            snprintf(label, sizeof(label), "[%d/%d] %.9s", ui->wm->active + 1, ui->wm->count, wtitle);
        } else {
            snprintf(label, sizeof(label), "%.13s", wtitle);
        }
        draw_button(dpy, ui->bar_win, gc, ui->font, bar_rect_win(), label, 0x232b3aUL, 0x384459UL, 0xe2e8f0UL);
        draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_close(), "X", 0x991b1bUL, 0xef4444UL, 0xfef2f2UL);
    }

    /* Center: Clock HH:MM */
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char clk[16] = "00:00";
    if (tm) {
        snprintf(clk, sizeof(clk), "%02d:%02d", tm->tm_hour, tm->tm_min);
    }
    Rect r_clk = { w / 2 - 44, 5, 88, 30 };
    draw_text_centered(dpy, ui->bar_win, gc, ui->font_bold, r_clk, clk, 0xf8fafcUL);

    /* Right: Brightness - / + */
    draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_bminus(w), "-", 0x252e3fUL, 0x3a465cUL, 0xe2e8f0UL);
    char btxt[16];
    if (ui->sysinfo->backlight_pct >= 0) {
        snprintf(btxt, sizeof(btxt), "%d%%", ui->sysinfo->backlight_pct);
    } else {
        lx_strlcpy(btxt, "Bri", sizeof(btxt));
    }
    Rect r_bri = { w - 324, 5, 42, 30 };
    draw_text_centered(dpy, ui->bar_win, gc, ui->font, r_bri, btxt, 0xcbd5e1UL);
    draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_bplus(w), "+", 0x252e3fUL, 0x3a465cUL, 0xe2e8f0UL);

    /* Wi-Fi */
    Rect r_wifi = { w - 242, 5, 68, 30 };
    unsigned long wifi_fg = ui->sysinfo->wifi_up ? 0x4ade80UL : 0x64748bUL;
    const char *wifi_lbl = ui->sysinfo->wifi_up ? "WiFi ON" : "WiFi --";
    draw_text_centered(dpy, ui->bar_win, gc, ui->font, r_wifi, wifi_lbl, wifi_fg);

    /* Battery */
    Rect r_bat = { w - 168, 5, 80, 30 };
    char battxt[24];
    unsigned long bat_fg = 0x94a3b8UL;
    if (ui->sysinfo->battery_pct >= 0) {
        snprintf(battxt, sizeof(battxt), "BAT %d%%%s",
                 ui->sysinfo->battery_pct, ui->sysinfo->battery_charging ? "+" : "");
        if (ui->sysinfo->battery_charging || ui->sysinfo->battery_pct >= 40) bat_fg = 0x4ade80UL;
        else if (ui->sysinfo->battery_pct >= 20) bat_fg = 0xfbbf24UL;
        else bat_fg = 0xf87171UL;
    } else {
        lx_strlcpy(battxt, "BAT --", sizeof(battxt));
    }
    draw_text_centered(dpy, ui->bar_win, gc, ui->font, r_bat, battxt, bat_fg);

    /* Power button */
    unsigned long pwr_bg = (ui->overlay == OVERLAY_MODES || ui->overlay == OVERLAY_CONFIRM)
                           ? 0xdc2626UL : 0x7f1d1dUL;
    draw_button(dpy, ui->bar_win, gc, ui->font_bold, bar_rect_power(w), "Power", pwr_bg, 0xef4444UL, 0xfef2f2UL);

    XFlush(dpy);
}

/* App Drawer geometry */
static Rect drawer_defaults_btn(int w) { Rect r = { w - 284, 14, 148, 34 }; return r; }
static Rect drawer_close_rect(int w)   { Rect r = { w - 124, 14, 90, 34 }; return r; }

static Rect drawer_primary_rect(int idx) {
    int pad_x = 34, gap_x = 12;
    int tw = 182, th = 86;
    Rect r = { pad_x + idx * (tw + gap_x), 88, tw, th };
    return r;
}

static Rect drawer_extra_rect(int idx) {
    int cols = 4;
    int col = idx % cols;
    int row = idx / cols;
    int pad_x = 34, gap_x = 18, gap_y = 16;
    int tw = 225, th = 82;
    Rect r = { pad_x + col * (tw + gap_x), 224 + row * (th + gap_y), tw, th };
    return r;
}

/* Modes modal layout */
static Rect mode_item_rect(int w, int idx) {
    int mw = 540;
    int mx = (w - mw) / 2;
    Rect r = { mx + 24, 118 + idx * 72, mw - 48, 58 };
    return r;
}

static Rect modes_close_rect(int w) {
    int mw = 540;
    int mx = (w - mw) / 2;
    Rect r = { mx + mw - 124, 58, 100, 36 };
    return r;
}

static Rect confirm_checkbox_rect(int w) {
    int mw = 560;
    int mx = (w - mw) / 2;
    Rect r = { mx + 28, 266, mw - 56, 36 };
    return r;
}

static Rect confirm_cancel_rect(int w) {
    int mw = 560;
    int mx = (w - mw) / 2;
    Rect r = { mx + 28, 326, 240, 48 };
    return r;
}

static Rect confirm_ok_rect(int w) {
    int mw = 560;
    int mx = (w - mw) / 2;
    Rect r = { mx + mw - 268, 326, 240, 48 };
    return r;
}

void lx_ui_draw_overlay(LxUI *ui) {
    if (ui->overlay == OVERLAY_NONE) return;
    Display *dpy = ui->dpy;
    GC gc = ui->gc;
    int w = ui->screen_w;
    int h = ui->screen_h - LX_TOP_BAR_H;

    XSetForeground(dpy, gc, 0x131720UL);
    XFillRectangle(dpy, ui->overlay_win, gc, 0, 0, (unsigned int)w, (unsigned int)h);

    if (ui->overlay == OVERLAY_DRAWER) {
        draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, 34, 14, 34, "Aplicaciones", 0xf8fafcUL);

        unsigned long def_bg = ui->drawer_edit_defaults ? 0x2563ebUL : 0x262f40UL;
        unsigned long def_bd = ui->drawer_edit_defaults ? 0x60a5faUL : 0x475569UL;
        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, drawer_defaults_btn(w),
                    ui->drawer_edit_defaults ? "Listo" : "Predeterminadas", def_bg, def_bd, 0xf8fafcUL);
        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, drawer_close_rect(w),
                    "Cerrar", 0x262f40UL, 0x475569UL, 0xf1f5f9UL);

        const char *sec1 = ui->drawer_edit_defaults
            ? "Apps principales - Toca un rol para cambiar entre apps instaladas en $PATH:"
            : "Apps principales";
        draw_text_left(dpy, ui->overlay_win, gc, ui->font, 34, 58, 24, sec1,
                       ui->drawer_edit_defaults ? 0x60a5faUL : 0x94a3b8UL);

        for (int i = 0; i < LX_PRIMARY_ROLES; i++) {
            const PrimaryRole *pr = &PRIMARY_ROLES[i];
            const char *app = get_role_app(ui, i);
            int inst = util_cmd_installed(app);
            Rect r = drawer_primary_rect(i);

            unsigned long bg = inst ? 0x1e2533UL : 0x171b24UL;
            unsigned long bd = ui->drawer_edit_defaults ? 0x3b82f6UL : (inst ? 0x334155UL : 0x252b38UL);
            XSetForeground(dpy, gc, bg);
            XFillRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)r.w, (unsigned int)r.h);
            XSetForeground(dpy, gc, bd);
            XDrawRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)(r.w - 1), (unsigned int)(r.h - 1));
            XSetForeground(dpy, gc, inst ? pr->accent_rgb : 0x475569UL);
            XFillRectangle(dpy, ui->overlay_win, gc, r.x, r.y, 6, (unsigned int)r.h);

            draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, r.x + 14, r.y + 12, 24,
                           pr->label, inst ? 0xf8fafcUL : 0x94a3b8UL);

            char sub[40];
            if (ui->drawer_edit_defaults) {
                snprintf(sub, sizeof(sub), "%.14s [Cambiar]", app);
            } else if (inst) {
                lx_strlcpy(sub, app, sizeof(sub));
            } else {
                snprintf(sub, sizeof(sub), "%.10s (no inst.)", app);
            }
            draw_text_left(dpy, ui->overlay_win, gc, ui->font, r.x + 14, r.y + 46, 22,
                           sub, inst ? 0x93c5fdUL : 0x64748bUL);
        }

        draw_text_left(dpy, ui->overlay_win, gc, ui->font, 34, 192, 24,
                       "Mas aplicaciones (apps.conf)", 0x94a3b8UL);

        for (size_t i = 0; i < ui->apps->count && i < 12; i++) {
            const LxAppEntry *a = &ui->apps->items[i];
            int inst = util_cmd_installed(a->cmd);
            Rect r = drawer_extra_rect((int)i);

            XSetForeground(dpy, gc, inst ? 0x1e2533UL : 0x161a23UL);
            XFillRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)r.w, (unsigned int)r.h);
            XSetForeground(dpy, gc, inst ? 0x334155UL : 0x242a36UL);
            XDrawRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)(r.w - 1), (unsigned int)(r.h - 1));
            XSetForeground(dpy, gc, inst ? a->accent_rgb : 0x475569UL);
            XFillRectangle(dpy, ui->overlay_win, gc, r.x, r.y, 6, (unsigned int)r.h);

            draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, r.x + 16, r.y + 14, 24,
                           a->name, inst ? 0xf8fafcUL : 0x64748bUL);
            char sub[32];
            if (inst) {
                lx_strlcpy(sub, a->cmd, sizeof(sub));
            } else {
                lx_strlcpy(sub, "(no inst.)", sizeof(sub));
            }
            draw_text_left(dpy, ui->overlay_win, gc, ui->font, r.x + 16, r.y + 44, 22,
                           sub, inst ? 0x94a3b8UL : 0x475569UL);
        }

        if (ui->status_toast[0] != '\0' && lx_now_ms() < ui->toast_until_ms) {
            Rect rt = { (w - 540) / 2, h - 46, 540, 32 };
            draw_button(dpy, ui->overlay_win, gc, ui->font, rt, ui->status_toast, 0x1e293bUL, 0x3b82f6UL, 0xf8fafcUL);
        }
    } else if (ui->overlay == OVERLAY_MODES) {
        int mw = 540;
        int mh = 136 + (int)ui->modes->count * 72;
        if (mh > h - 60) mh = h - 60;
        int mx = (w - mw) / 2;
        int my = 42;

        XSetForeground(dpy, gc, 0x1b212eUL);
        XFillRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)mw, (unsigned int)mh);
        XSetForeground(dpy, gc, 0x334155UL);
        XDrawRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)(mw - 1), (unsigned int)(mh - 1));
        XSetForeground(dpy, gc, 0xef4444UL);
        XFillRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)mw, 4);

        draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, mx + 24, my + 16, 36, "Energia y Modos de Arranque", 0xf8fafcUL);
        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, modes_close_rect(w), "Cerrar", 0x262f40UL, 0x475569UL, 0xf1f5f9UL);

        for (size_t i = 0; i < ui->modes->count && i < 6; i++) {
            const LxMode *m = &ui->modes->items[i];
            Rect r = mode_item_rect(w, (int)i);
            XSetForeground(dpy, gc, 0x252e40UL);
            XFillRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)r.w, (unsigned int)r.h);
            XSetForeground(dpy, gc, 0x475569UL);
            XDrawRectangle(dpy, ui->overlay_win, gc, r.x, r.y, (unsigned int)(r.w - 1), (unsigned int)(r.h - 1));

            draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, r.x + 16, r.y + 8, 22, m->label, 0xf8fafcUL);
            draw_text_left(dpy, ui->overlay_win, gc, ui->font,      r.x + 16, r.y + 32, 20,
                           m->desc[0] ? m->desc : m->cmd, 0x94a3b8UL);
        }
    } else if (ui->overlay == OVERLAY_CONFIRM && ui->confirm_mode_idx >= 0 &&
               (size_t)ui->confirm_mode_idx < ui->modes->count) {
        const LxMode *m = &ui->modes->items[ui->confirm_mode_idx];
        int mw = 560, mh = 310;
        int mx = (w - mw) / 2;
        int my = 96;

        XSetForeground(dpy, gc, 0x1b212eUL);
        XFillRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)mw, (unsigned int)mh);
        XSetForeground(dpy, gc, 0xef4444UL);
        XDrawRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)(mw - 1), (unsigned int)(mh - 1));
        XFillRectangle(dpy, ui->overlay_win, gc, mx, my, (unsigned int)mw, 5);

        char title[96];
        snprintf(title, sizeof(title), "Confirmar accion: %s", m->label);
        draw_text_left(dpy, ui->overlay_win, gc, ui->font_bold, mx + 28, my + 24, 28, title, 0xf8fafcUL);

        draw_text_left(dpy, ui->overlay_win, gc, ui->font, mx + 28, my + 66, 24,
                       "Se ejecutara sync() antes de lanzar el comando validado:", 0xcbd5e1UL);

        Rect cmdbox = { mx + 28, my + 102, mw - 56, 44 };
        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, cmdbox, m->cmd, 0x11151dUL, 0x334155UL, 0x93c5fdUL);

        Rect cb = confirm_checkbox_rect(w);
        XSetForeground(dpy, gc, 0x11151dUL);
        XFillRectangle(dpy, ui->overlay_win, gc, cb.x, cb.y + 6, 24, 24);
        XSetForeground(dpy, gc, ui->confirm_dont_ask ? 0x3b82f6UL : 0x64748bUL);
        XDrawRectangle(dpy, ui->overlay_win, gc, cb.x, cb.y + 6, 23, 23);
        if (ui->confirm_dont_ask) {
            XSetForeground(dpy, gc, 0x3b82f6UL);
            XFillRectangle(dpy, ui->overlay_win, gc, cb.x + 5, cb.y + 11, 14, 14);
        }
        draw_text_left(dpy, ui->overlay_win, gc, ui->font, cb.x + 36, cb.y, 36,
                       "No volver a mostrar para este modo", 0xe2e8f0UL);

        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, confirm_cancel_rect(w),
                    "Cancelar", 0x262f40UL, 0x475569UL, 0xf1f5f9UL);
        draw_button(dpy, ui->overlay_win, gc, ui->font_bold, confirm_ok_rect(w),
                    "Confirmar y Ejecutar", 0xb91c1cUL, 0xef4444UL, 0xfef2f2UL);
    }

    XFlush(dpy);
}

static void launch_cmd_string(LxUI *ui, const char *cmd) {
    if (!util_cmd_installed(cmd)) {
        show_toast(ui, "App no instalada en $PATH");
        return;
    }
    char argbuf[300];
    char *argv[LX_MAX_ARGV];
    if (lx_parse_safe_argv(cmd, argbuf, sizeof(argbuf), argv, LX_MAX_ARGV) <= 0) {
        show_toast(ui, "Comando rechazado por validador");
        return;
    }
    lx_ui_set_overlay(ui, OVERLAY_NONE);
    if (lx_spawn_argv(argv) < 0) {
        show_toast(ui, "Error al lanzar aplicacion");
    }
}

static void launch_primary_role(LxUI *ui, int role_idx) {
    const char *app = get_role_app(ui, role_idx);
    if (!util_cmd_installed(app)) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s no esta instalado (usa Predeterminadas)", app);
        show_toast(ui, msg);
        return;
    }
    if (is_cli_app(app)) {
        const char *term = get_role_app(ui, 0);
        char wrapped[256];
        if (strcmp(term, "xterm") == 0) {
            snprintf(wrapped, sizeof(wrapped), "xterm -bg #12151c -fg #e2e8f0 -e %s", app);
        } else {
            snprintf(wrapped, sizeof(wrapped), "%s -e %s", term, app);
        }
        launch_cmd_string(ui, wrapped);
    } else if (role_idx == 0 && strcmp(app, "xterm") == 0) {
        launch_cmd_string(ui, "xterm -bg #12151c -fg #e2e8f0 -fa Monospace -fs 11");
    } else {
        launch_cmd_string(ui, app);
    }
}

static void cycle_primary_role_default(LxUI *ui, int role_idx) {
    const PrimaryRole *pr = &PRIMARY_ROLES[role_idx];
    const char *installed[10];
    int n_inst = 0;
    for (int i = 0; pr->candidates[i] != NULL && n_inst < 10; i++) {
        if (util_cmd_installed(pr->candidates[i])) {
            installed[n_inst++] = pr->candidates[i];
        }
    }
    if (n_inst == 0) {
        char msg[96];
        snprintf(msg, sizeof(msg), "No hay opciones instaladas para %s", pr->label);
        show_toast(ui, msg);
        return;
    }
    const char *cur = get_role_app(ui, role_idx);
    int next_idx = 0;
    for (int i = 0; i < n_inst; i++) {
        if (strcmp(installed[i], cur) == 0) {
            next_idx = (i + 1) % n_inst;
            break;
        }
    }
    lx_config_set(ui->cfg, pr->cfg_key, installed[next_idx]);
    if (ui->cfg_path[0] != '\0') {
        (void)lx_config_save_atomic(ui->cfg, ui->cfg_path);
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "%s predeterminado -> %s", pr->label, installed[next_idx]);
    show_toast(ui, msg);
}

static void report_mode_rc(LxUI *ui, int rc) {
    if (rc == -2) {
        show_toast(ui, "Espera un momento (proteccion antirebote)");
    } else if (rc == -3) {
        show_toast(ui, "Se requiere root (EPERM) para reiniciar");
    } else if (rc != 0) {
        show_toast(ui, "Error al ejecutar modo");
    }
}

static void trigger_mode(LxUI *ui, int idx) {
    if (idx < 0 || (size_t)idx >= ui->modes->count) return;
    const LxMode *m = &ui->modes->items[idx];
    if (m->confirm && !lx_mode_is_confirm_suppressed(ui->cfg, m->id)) {
        ui->confirm_mode_idx = idx;
        ui->confirm_dont_ask = 0;
        lx_ui_set_overlay(ui, OVERLAY_CONFIRM);
        return;
    }
    lx_ui_set_overlay(ui, OVERLAY_NONE);
    report_mode_rc(ui, lx_mode_execute(ui->modes, m, 0));
}

/* ---------- Universal scroll (XTest wheel on the active client) ---------- */

static void scroll_stop(LxUI *ui);

static int is_shell_window(const LxUI *ui, Window w) {
    return (w == ui->bar_win || w == ui->bg_win || w == ui->overlay_win ||
            w == ui->osk->win || w == ui->root);
}

static Window scroll_target(LxUI *ui) {
    Window w = lx_wm_active_window(ui->wm);
    if (w != None) return w;
    /* Not WM (or nothing managed): fall back to the focused window */
    Window focus = None;
    int revert;
    XGetInputFocus(ui->dpy, &focus, &revert);
    if (focus == None || focus == PointerRoot) return None;
    /* Walk up to the top-level child of root */
    for (int depth = 0; depth < 16; depth++) {
        Window r, parent, *children = NULL;
        unsigned int n = 0;
        if (!XQueryTree(ui->dpy, focus, &r, &parent, &children, &n)) return None;
        if (children) XFree(children);
        if (parent == ui->root || parent == None) break;
        focus = parent;
    }
    if (is_shell_window(ui, focus)) return None;
    return focus;
}

static void inject_scroll(LxUI *ui, int button) {
    if (!ui->xtest_avail) return;
    Display *dpy = ui->dpy;
    Window target = scroll_target(ui);
    if (target == None) return;

    Window rr, cr;
    int rx, ry, wx, wy;
    unsigned int mask;
    if (!XQueryPointer(dpy, ui->root, &rr, &cr, &rx, &ry, &wx, &wy, &mask)) return;

    XWindowAttributes attr;
    if (!XGetWindowAttributes(dpy, target, &attr) || attr.map_state != IsViewable) return;
    int tx, ty;
    Window child;
    if (!XTranslateCoordinates(dpy, target, ui->root, 0, 0, &tx, &ty, &child)) return;

    int cx = tx + attr.width / 2;
    int cy = ty + attr.height / 2;
    /* Keep the target point inside the visible screen area between bar and OSK */
    int top = LX_TOP_BAR_H;
    int bottom = ui->screen_h - (ui->osk->visible ? LX_OSK_HEIGHT : 0);
    if (cy < top) cy = top;
    if (cy >= bottom) cy = bottom - 1;
    if (cx < 0) cx = 0;
    if (cx >= ui->screen_w) cx = ui->screen_w - 1;

    int moved = (rx != cx || ry != cy);
    /* While held, the pointer is grabbed by the bar, which would also receive the
     * fake wheel events. Release the grab during injection and re-grab after. */
    if (ui->scroll_held) XUngrabPointer(dpy, CurrentTime);
    if (moved) XWarpPointer(dpy, None, ui->root, 0, 0, 0, 0, cx, cy);
    XSync(dpy, False);
    XTestFakeButtonEvent(dpy, (unsigned int)button, True, CurrentTime);
    XTestFakeButtonEvent(dpy, (unsigned int)button, False, CurrentTime);
    XSync(dpy, False);
    if (moved) XWarpPointer(dpy, None, ui->root, 0, 0, 0, 0, rx, ry);
    if (ui->scroll_held) {
        XGrabPointer(dpy, ui->bar_win, False,
                     ButtonReleaseMask | PointerMotionMask,
                     GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
    }
    XFlush(dpy);

    /* A release that happened while ungrabbed is not delivered to the bar: check state */
    if (ui->scroll_held &&
        XQueryPointer(dpy, ui->root, &rr, &cr, &rx, &ry, &wx, &wy, &mask) &&
        !(mask & Button1Mask)) {
        scroll_stop(ui);
    }
}

static void scroll_stop(LxUI *ui) {
    if (ui->scroll_held) {
        ui->scroll_held = 0;
        XUngrabPointer(ui->dpy, CurrentTime);
        lx_ui_draw_bar(ui);
    }
}

static void scroll_start(LxUI *ui, int button) {
    ui->scroll_held = button;
    /* Grab so the release is delivered to the bar even if the pointer is warped */
    XGrabPointer(ui->dpy, ui->bar_win, False,
                 ButtonReleaseMask | PointerMotionMask,
                 GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
    inject_scroll(ui, button);
    ui->scroll_next_ms = lx_now_ms() + LX_SCROLL_REPEAT_DELAY_MS;
    lx_ui_draw_bar(ui);
}

/* ---------- Brightness persistence ---------- */

static void mark_brightness_dirty(LxUI *ui) {
    ui->bright_dirty = 1;
    ui->bright_save_at_ms = lx_now_ms() + LX_BRIGHTNESS_SAVE_DELAY_MS;
}

void lx_ui_flush_brightness(LxUI *ui) {
    if (!ui || !ui->bright_dirty) return;
    ui->bright_dirty = 0;
    if (ui->sysinfo->backlight_pct < 0 || ui->cfg_path[0] == '\0') return;
    int pct = ui->sysinfo->backlight_pct;
    if (pct < 1) pct = 1;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", pct);
    lx_config_set(ui->cfg, "brightness", buf);
    (void)lx_config_save_atomic(ui->cfg, ui->cfg_path);
}

int lx_ui_next_timeout_ms(const LxUI *ui, uint64_t now) {
    int best = -1;
    if (ui->scroll_held) {
        best = (now >= ui->scroll_next_ms) ? 0 : (int)(ui->scroll_next_ms - now);
    }
    if (ui->bright_dirty) {
        int t = (now >= ui->bright_save_at_ms) ? 0 : (int)(ui->bright_save_at_ms - now);
        if (best < 0 || t < best) best = t;
    }
    return best;
}

void lx_ui_tick(LxUI *ui, uint64_t now) {
    if (ui->scroll_held && now >= ui->scroll_next_ms) {
        inject_scroll(ui, ui->scroll_held);
        ui->scroll_next_ms = now + LX_SCROLL_REPEAT_INTERVAL_MS;
    }
    if (ui->bright_dirty && now >= ui->bright_save_at_ms) {
        lx_ui_flush_brightness(ui);
    }
}

static void handle_bar_click(LxUI *ui, int x, int y) {
    int w = ui->screen_w;
    if (pt_in(bar_rect_apps(), x, y)) {
        lx_ui_set_overlay(ui, (ui->overlay == OVERLAY_DRAWER) ? OVERLAY_NONE : OVERLAY_DRAWER);
    } else if (pt_in(bar_rect_scroll_up(), x, y)) {
        scroll_start(ui, 4);
    } else if (pt_in(bar_rect_scroll_down(), x, y)) {
        scroll_start(ui, 5);
    } else if (pt_in(bar_rect_kb(), x, y)) {
        int next_vis = !ui->osk->visible;
        lx_osk_set_visible(ui->osk, next_vis);
        lx_wm_set_osk_height(ui->wm, next_vis ? LX_OSK_HEIGHT : 0);
        if (next_vis) XRaiseWindow(ui->dpy, ui->osk->win);
        XRaiseWindow(ui->dpy, ui->bar_win);
        lx_ui_draw_bar(ui);
    } else if (lx_wm_active_title(ui->wm) && pt_in(bar_rect_win(), x, y)) {
        lx_wm_cycle_next(ui->wm);
        XRaiseWindow(ui->dpy, ui->bar_win);
        if (ui->osk->visible) XRaiseWindow(ui->dpy, ui->osk->win);
        lx_ui_draw_bar(ui);
    } else if (lx_wm_active_title(ui->wm) && pt_in(bar_rect_close(), x, y)) {
        lx_wm_close_active(ui->wm);
        lx_ui_draw_bar(ui);
    } else if (pt_in(bar_rect_bminus(w), x, y)) {
        if (lx_sysinfo_adjust_brightness(ui->sysinfo, -10) != 0) {
            show_toast(ui, "Brillo no disponible en este equipo");
        } else {
            mark_brightness_dirty(ui);
        }
        lx_ui_draw_bar(ui);
    } else if (pt_in(bar_rect_bplus(w), x, y)) {
        if (lx_sysinfo_adjust_brightness(ui->sysinfo, +10) != 0) {
            show_toast(ui, "Brillo no disponible en este equipo");
        } else {
            mark_brightness_dirty(ui);
        }
        lx_ui_draw_bar(ui);
    } else if (pt_in(bar_rect_power(w), x, y)) {
        lx_ui_set_overlay(ui, (ui->overlay == OVERLAY_MODES || ui->overlay == OVERLAY_CONFIRM)
                              ? OVERLAY_NONE : OVERLAY_MODES);
    }
}

static void handle_overlay_click(LxUI *ui, int x, int y) {
    int w = ui->screen_w;
    if (ui->overlay == OVERLAY_DRAWER) {
        if (pt_in(drawer_close_rect(w), x, y)) {
            lx_ui_set_overlay(ui, OVERLAY_NONE);
            return;
        }
        if (pt_in(drawer_defaults_btn(w), x, y)) {
            ui->drawer_edit_defaults = !ui->drawer_edit_defaults;
            lx_ui_draw_overlay(ui);
            return;
        }
        for (int i = 0; i < LX_PRIMARY_ROLES; i++) {
            if (pt_in(drawer_primary_rect(i), x, y)) {
                if (ui->drawer_edit_defaults) {
                    cycle_primary_role_default(ui, i);
                } else {
                    launch_primary_role(ui, i);
                }
                return;
            }
        }
        for (size_t i = 0; i < ui->apps->count && i < 12; i++) {
            if (pt_in(drawer_extra_rect((int)i), x, y)) {
                launch_cmd_string(ui, ui->apps->items[i].cmd);
                return;
            }
        }
    } else if (ui->overlay == OVERLAY_MODES) {
        if (pt_in(modes_close_rect(w), x, y)) {
            lx_ui_set_overlay(ui, OVERLAY_NONE);
            return;
        }
        for (size_t i = 0; i < ui->modes->count && i < 6; i++) {
            if (pt_in(mode_item_rect(w, (int)i), x, y)) {
                trigger_mode(ui, (int)i);
                return;
            }
        }
    } else if (ui->overlay == OVERLAY_CONFIRM) {
        if (pt_in(confirm_checkbox_rect(w), x, y)) {
            ui->confirm_dont_ask = !ui->confirm_dont_ask;
            lx_ui_draw_overlay(ui);
        } else if (pt_in(confirm_cancel_rect(w), x, y)) {
            lx_ui_set_overlay(ui, OVERLAY_MODES);
        } else if (pt_in(confirm_ok_rect(w), x, y)) {
            int idx = ui->confirm_mode_idx;
            if (idx >= 0 && (size_t)idx < ui->modes->count) {
                const LxMode *m = &ui->modes->items[idx];
                if (ui->confirm_dont_ask) {
                    (void)lx_mode_set_confirm_suppressed(ui->cfg, ui->cfg_path, m->id, 1);
                }
                lx_ui_set_overlay(ui, OVERLAY_NONE);
                report_mode_rc(ui, lx_mode_execute(ui->modes, m, 0));
            }
        }
    }
}

void lx_ui_handle_event(LxUI *ui, const XEvent *ev) {
    if (ev->xany.window == ui->bar_win) {
        if (ev->type == Expose && ev->xexpose.count == 0) {
            lx_ui_draw_bar(ui);
        } else if (ev->type == ButtonPress && ev->xbutton.button == Button1) {
            handle_bar_click(ui, ev->xbutton.x, ev->xbutton.y);
        } else if (ev->type == ButtonRelease && ev->xbutton.button == Button1) {
            scroll_stop(ui);
        } else if (ev->type == MotionNotify) {
            if (ui->scroll_held) {
                Rect r = (ui->scroll_held == 4) ? bar_rect_scroll_up() : bar_rect_scroll_down();
                if (!pt_in(r, ev->xmotion.x, ev->xmotion.y)) scroll_stop(ui);
            }
        } else if (ev->type == LeaveNotify) {
            /* Ignore LeaveNotify caused by our own pointer warp while scrolling */
            if (ui->scroll_held && ev->xcrossing.mode == NotifyNormal &&
                !(ev->xcrossing.state & Button1Mask)) {
                scroll_stop(ui);
            }
        }
    } else if (ev->xany.window == ui->bg_win) {
        if (ev->type == Expose && ev->xexpose.count == 0) {
            lx_ui_draw_bg(ui);
        }
    } else if (ev->xany.window == ui->overlay_win) {
        if (ev->type == Expose && ev->xexpose.count == 0) {
            lx_ui_draw_overlay(ui);
        } else if (ev->type == ButtonPress && ev->xbutton.button == Button1) {
            handle_overlay_click(ui, ev->xbutton.x, ev->xbutton.y);
        }
    }
}
