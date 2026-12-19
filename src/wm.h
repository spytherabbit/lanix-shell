#ifndef LANIX_WM_H
#define LANIX_WM_H

#include <X11/Xlib.h>

#define LX_WM_MAX_CLIENTS 32
#define LX_FRAME_TITLE_H  28
#define LX_FRAME_BORDER   2
#define LX_GRIP_SIZE      16

typedef enum {
    LX_DRAG_NONE = 0,
    LX_DRAG_MOVE,
    LX_DRAG_RESIZE
} LxDragMode;

typedef struct {
    Window win;
    Window frame;
    Window grip;
    char   title[128];

    int    x, y, w, h;             /* Current frame geometry */
    int    float_x, float_y;       /* Saved floating geometry when maximized */
    int    float_w, float_h;
    int    maximized;              /* 1 = maximized, 0 = floating */
} LxClient;

typedef struct {
    Display     *dpy;
    Window       root;
    GC           gc;
    XFontStruct *font;
    int          screen_w;
    int          screen_h;
    int          top_bar_h;
    int          osk_h;
    int          is_wm; /* 1 if we acquired SubstructureRedirect on root */

    Atom         wm_protocols;
    Atom         wm_delete_window;
    Atom         net_wm_name;
    Atom         utf8_string;

    LxClient     clients[LX_WM_MAX_CLIENTS];
    int          count;
    int          active; /* index in clients[], or -1 */

    LxDragMode   drag_mode;
    int          drag_idx;
    int          drag_start_x;
    int          drag_start_y;
    int          drag_orig_x;
    int          drag_orig_y;
    int          drag_orig_w;
    int          drag_orig_h;

    /* Shell windows we must NOT manage as app clients */
    Window       ignore_wins[8];
    int          ignore_count;
} LxWM;

void lx_wm_init(LxWM *wm, Display *dpy, Window root, int screen_w, int screen_h,
                int top_bar_h, XFontStruct *font);
void lx_wm_destroy(LxWM *wm);
void lx_wm_ignore_window(LxWM *wm, Window w);

/* Handle X11 WM events; returns 1 if client list/title/focus changed (redraw top bar) */
int lx_wm_handle_event(LxWM *wm, const XEvent *ev);

/* Relayout windows when OSK opens or closes */
void lx_wm_set_osk_height(LxWM *wm, int osk_h);

/* Focus active client window */
void lx_wm_focus_active(LxWM *wm);

/* Cycle to next managed client window */
void lx_wm_cycle_next(LxWM *wm);

/* Toggle maximize/float on active window */
void lx_wm_toggle_maximize_active(LxWM *wm);

/* Close active client cleanly (WM_DELETE_WINDOW, fallback XKillClient) */
void lx_wm_close_active(LxWM *wm);

/* Get active client window (None if no client is open) */
Window lx_wm_active_window(const LxWM *wm);

/* Get active window title (or NULL if no client is open) */
const char *lx_wm_active_title(const LxWM *wm);

#endif /* LANIX_WM_H */
