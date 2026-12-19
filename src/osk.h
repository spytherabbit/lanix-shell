#ifndef LANIX_OSK_H
#define LANIX_OSK_H

#include <X11/Xlib.h>
#include <X11/keysym.h>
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

    /* Hold-to-repeat state (Bksp and arrow keys) */
    int           repeat_active;
    int           repeat_row;
    int           repeat_col;
    int           repeat_layer;
    KeySym        repeat_sym;
    uint64_t      repeat_next_ms;
} LxOSK;

#define LX_OSK_REPEAT_DELAY_MS    350ULL
#define LX_OSK_REPEAT_INTERVAL_MS 70ULL

void lx_osk_init(LxOSK *osk, Display *dpy, int screen, Window root,
                 int screen_w, int screen_h, XFontStruct *font);
void lx_osk_destroy(LxOSK *osk);

void lx_osk_set_visible(LxOSK *osk, int visible);
void lx_osk_draw(LxOSK *osk);

/* Returns 1 if event belonged to OSK window, 2 if Hide key was pressed */
int lx_osk_handle_event(LxOSK *osk, const XEvent *ev);

/* Hold-to-repeat: ms until the next repeat is due (-1 = none pending) */
int lx_osk_next_timeout_ms(const LxOSK *osk, uint64_t now);
void lx_osk_tick(LxOSK *osk, uint64_t now);

/* Count keys on a layer (0 = letters, 1 = symbols) matching keysym (0 = any)
 * and/or label (NULL = any). Used by unit tests. */
int lx_osk_layout_count(int layer, unsigned long sym, const char *label);

#endif /* LANIX_OSK_H */
