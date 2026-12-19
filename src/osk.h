#ifndef LANIX_OSK_H
#define LANIX_OSK_H

#include <X11/Xlib.h>
#include <stdint.h>

#define LX_OSK_HEIGHT 224

typedef struct {
    Display      *dpy;
    int           screen;
    Window        win;
    GC            gc;
    XFontStruct  *font;
    int           screen_w;
    int           screen_h;
    int           visible;
    int           layer;      /* 0 = alpha (QWERTY), 1 = 123/symbols/arrows */
    int           shift;      /* 1 = sticky shift active */
    int           ctrl;       /* 1 = sticky ctrl active */
    int           pressed_row;
    int           pressed_col;
    uint64_t      last_tap_ms;
    int           xtest_avail;
} LxOSK;

void lx_osk_init(LxOSK *osk, Display *dpy, int screen, Window root,
                 int screen_w, int screen_h, XFontStruct *font);
void lx_osk_destroy(LxOSK *osk);

void lx_osk_set_visible(LxOSK *osk, int visible);
void lx_osk_draw(LxOSK *osk);

/* Returns 1 if event belonged to OSK window, 2 if Hide key was pressed */
int lx_osk_handle_event(LxOSK *osk, const XEvent *ev);

#endif /* LANIX_OSK_H */
