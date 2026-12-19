#ifndef LANIX_UI_H
#define LANIX_UI_H

#include "config.h"
#include "modes.h"
#include "osk.h"
#include "sysinfo.h"
#include "wm.h"

#include <X11/Xlib.h>

#define LX_TOP_BAR_H 40

typedef enum {
    OVERLAY_NONE = 0,
    OVERLAY_DRAWER,
    OVERLAY_MODES,
    OVERLAY_CONFIRM
} LxOverlayState;

typedef struct {
    Display       *dpy;
    int            screen;
    Window         root;
    Window         bar_win;
    Window         bg_win;
    Window         overlay_win;
    GC             gc;
    XFontStruct   *font;
    XFontStruct   *font_bold;

    int            screen_w;
    int            screen_h;

    LxConfig      *cfg;
    char           cfg_path[LX_MAX_PATH_LEN];
    LxSysInfo     *sysinfo;
    LxModeList    *modes;
    LxAppList     *apps;
    LxWM          *wm;
    LxOSK         *osk;

    LxOverlayState overlay;
    int            drawer_edit_defaults; /* 1 = "Predeterminadas" picker mode */
    int            confirm_mode_idx;
    int            confirm_dont_ask;
    char           status_toast[112];
    uint64_t       toast_until_ms;
} LxUI;

void lx_ui_init(LxUI *ui, Display *dpy, int screen, Window root,
                int screen_w, int screen_h,
                LxConfig *cfg, const char *cfg_path,
                LxSysInfo *sysinfo, LxModeList *modes, LxAppList *apps,
                LxWM *wm, LxOSK *osk);
void lx_ui_destroy(LxUI *ui);

void lx_ui_draw_bar(LxUI *ui);
void lx_ui_draw_bg(LxUI *ui);
void lx_ui_draw_overlay(LxUI *ui);
void lx_ui_set_overlay(LxUI *ui, LxOverlayState state);

void lx_ui_handle_event(LxUI *ui, const XEvent *ev);

#endif /* LANIX_UI_H */
