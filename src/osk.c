#include "osk.h"
#include "util.h"

#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <string.h>

#include "osk_font.h"

#define OSK_ROWS 4
#define OSK_MAX_COLS 12
#define OSK_TAP_DEBOUNCE_MS 45ULL

typedef enum {
    KEY_NORMAL = 0,
    KEY_SHIFT,
    KEY_CTRL,
    KEY_LAYER,
    KEY_HIDE
} KeyKind;

typedef struct {
    const char *label;
    const char *shift_label;
    KeySym      sym;
    KeySym      shift_sym;
    int         weight; /* relative width in units */
    KeyKind     kind;
} OskKey;

typedef struct {
    int    count;
    OskKey keys[OSK_MAX_COLS];
} OskRow;

static const OskRow LAYER_ALPHA[OSK_ROWS] = {
    { 11, {
        {"q","Q",XK_q,XK_Q,10,KEY_NORMAL}, {"w","W",XK_w,XK_W,10,KEY_NORMAL},
        {"e","E",XK_e,XK_E,10,KEY_NORMAL}, {"r","R",XK_r,XK_R,10,KEY_NORMAL},
        {"t","T",XK_t,XK_T,10,KEY_NORMAL}, {"y","Y",XK_y,XK_Y,10,KEY_NORMAL},
        {"u","U",XK_u,XK_U,10,KEY_NORMAL}, {"i","I",XK_i,XK_I,10,KEY_NORMAL},
        {"o","O",XK_o,XK_O,10,KEY_NORMAL}, {"p","P",XK_p,XK_P,10,KEY_NORMAL},
        {"Bksp","Bksp",XK_BackSpace,XK_BackSpace,16,KEY_NORMAL}
    }},
    { 11, {
        {"Tab","Tab",XK_Tab,XK_Tab,13,KEY_NORMAL},
        {"a","A",XK_a,XK_A,10,KEY_NORMAL}, {"s","S",XK_s,XK_S,10,KEY_NORMAL},
        {"d","D",XK_d,XK_D,10,KEY_NORMAL}, {"f","F",XK_f,XK_F,10,KEY_NORMAL},
        {"g","G",XK_g,XK_G,10,KEY_NORMAL}, {"h","H",XK_h,XK_H,10,KEY_NORMAL},
        {"j","J",XK_j,XK_J,10,KEY_NORMAL}, {"k","K",XK_k,XK_K,10,KEY_NORMAL},
        {"l","L",XK_l,XK_L,10,KEY_NORMAL},
        {"Enter","Enter",XK_Return,XK_Return,17,KEY_NORMAL}
    }},
    { 11, {
        {"Shift","SHIFT",NoSymbol,NoSymbol,16,KEY_SHIFT},
        {"z","Z",XK_z,XK_Z,10,KEY_NORMAL}, {"x","X",XK_x,XK_X,10,KEY_NORMAL},
        {"c","C",XK_c,XK_C,10,KEY_NORMAL}, {"v","V",XK_v,XK_V,10,KEY_NORMAL},
        {"b","B",XK_b,XK_B,10,KEY_NORMAL}, {"n","N",XK_n,XK_N,10,KEY_NORMAL},
        {"m","M",XK_m,XK_M,10,KEY_NORMAL}, {",","<",XK_comma,XK_less,10,KEY_NORMAL},
        {".",">",XK_period,XK_greater,10,KEY_NORMAL}, {"/","?",XK_slash,XK_question,10,KEY_NORMAL}
    }},
    { 10, {
        {"123","123",NoSymbol,NoSymbol,14,KEY_LAYER},
        {"Ctrl","CTRL",NoSymbol,NoSymbol,13,KEY_CTRL},
        {"Esc","Esc",XK_Escape,XK_Escape,12,KEY_NORMAL},
        {"Space","Space",XK_space,XK_space,32,KEY_NORMAL},
        {"-","_",XK_minus,XK_underscore,10,KEY_NORMAL},
        {"<","<",XK_Left,XK_Left,10,KEY_NORMAL},
        {"v","v",XK_Down,XK_Down,10,KEY_NORMAL},
        {"^","^",XK_Up,XK_Up,10,KEY_NORMAL},
        {">",">",XK_Right,XK_Right,10,KEY_NORMAL},
        {"Hide","Hide",NoSymbol,NoSymbol,13,KEY_HIDE}
    }}
};

static const OskRow LAYER_SYM[OSK_ROWS] = {
    { 11, {
        {"1","!",XK_1,XK_exclam,10,KEY_NORMAL}, {"2","@",XK_2,XK_at,10,KEY_NORMAL},
        {"3","#",XK_3,XK_numbersign,10,KEY_NORMAL}, {"4","$",XK_4,XK_dollar,10,KEY_NORMAL},
        {"5","%",XK_5,XK_percent,10,KEY_NORMAL}, {"6","^",XK_6,XK_asciicircum,10,KEY_NORMAL},
        {"7","&",XK_7,XK_ampersand,10,KEY_NORMAL}, {"8","*",XK_8,XK_asterisk,10,KEY_NORMAL},
        {"9","(",XK_9,XK_parenleft,10,KEY_NORMAL}, {"0",")",XK_0,XK_parenright,10,KEY_NORMAL},
        {"Bksp","Bksp",XK_BackSpace,XK_BackSpace,16,KEY_NORMAL}
    }},
    { 11, {
        {"Tab","Tab",XK_Tab,XK_Tab,13,KEY_NORMAL},
        {"!","!",XK_exclam,XK_exclam,10,KEY_NORMAL}, {"@","@",XK_at,XK_at,10,KEY_NORMAL},
        {"#","#",XK_numbersign,XK_numbersign,10,KEY_NORMAL}, {"$","$",XK_dollar,XK_dollar,10,KEY_NORMAL},
        {"%","%",XK_percent,XK_percent,10,KEY_NORMAL}, {"^","^",XK_asciicircum,XK_asciicircum,10,KEY_NORMAL},
        {"&","&",XK_ampersand,XK_ampersand,10,KEY_NORMAL}, {"*","*",XK_asterisk,XK_asterisk,10,KEY_NORMAL},
        {"(","(",XK_parenleft,XK_parenleft,10,KEY_NORMAL}, {")",")",XK_parenright,XK_parenright,10,KEY_NORMAL}
    }},
    { 11, {
        {"~","`",XK_asciitilde,XK_grave,12,KEY_NORMAL},
        {"-","_",XK_minus,XK_underscore,10,KEY_NORMAL}, {"_","_",XK_underscore,XK_underscore,10,KEY_NORMAL},
        {"=","+",XK_equal,XK_plus,10,KEY_NORMAL}, {"+","+",XK_plus,XK_plus,10,KEY_NORMAL},
        {"[","{",XK_bracketleft,XK_braceleft,10,KEY_NORMAL}, {"]","}",XK_bracketright,XK_braceright,10,KEY_NORMAL},
        {";",":",XK_semicolon,XK_colon,10,KEY_NORMAL}, {"|","|",XK_bar,XK_bar,10,KEY_NORMAL},
        {"'","\"",XK_apostrophe,XK_quotedbl,10,KEY_NORMAL}, {"\\","|",XK_backslash,XK_bar,12,KEY_NORMAL}
    }},
    { 9, {
        {"ABC","ABC",NoSymbol,NoSymbol,14,KEY_LAYER},
        {"Ctrl","CTRL",NoSymbol,NoSymbol,12,KEY_CTRL},
        {"Esc","Esc",XK_Escape,XK_Escape,11,KEY_NORMAL},
        {"Space","Space",XK_space,XK_space,30,KEY_NORMAL},
        {"<","<",XK_Left,XK_Left,10,KEY_NORMAL},
        {"v","v",XK_Down,XK_Down,10,KEY_NORMAL},
        {"^","^",XK_Up,XK_Up,10,KEY_NORMAL},
        {">",">",XK_Right,XK_Right,10,KEY_NORMAL},
        {"Hide","Hide",NoSymbol,NoSymbol,13,KEY_HIDE}
    }}
};

static const OskRow *active_layout(const LxOSK *osk) {
    return (osk->layer == 0) ? LAYER_ALPHA : LAYER_SYM;
}

static int sym_needs_shift(KeySym sym) {
    if (sym >= XK_A && sym <= XK_Z) return 1;
    switch (sym) {
        case XK_exclam: case XK_at: case XK_numbersign: case XK_dollar:
        case XK_percent: case XK_asciicircum: case XK_ampersand: case XK_asterisk:
        case XK_parenleft: case XK_parenright: case XK_underscore: case XK_plus:
        case XK_braceleft: case XK_braceright: case XK_bar: case XK_colon:
        case XK_quotedbl: case XK_less: case XK_greater: case XK_question:
        case XK_asciitilde:
            return 1;
        default:
            return 0;
    }
}

static void inject_keysym(LxOSK *osk, KeySym sym) {
    if (!osk->xtest_avail || sym == NoSymbol) return;
    KeyCode kc = XKeysymToKeycode(osk->dpy, sym);
    if (kc == 0) return;

    int need_shift = osk->shift || sym_needs_shift(sym);
    KeyCode shift_kc = XKeysymToKeycode(osk->dpy, XK_Shift_L);
    KeyCode ctrl_kc  = XKeysymToKeycode(osk->dpy, XK_Control_L);

    if (osk->ctrl && ctrl_kc) {
        XTestFakeKeyEvent(osk->dpy, ctrl_kc, True, CurrentTime);
    }
    if (need_shift && shift_kc) {
        XTestFakeKeyEvent(osk->dpy, shift_kc, True, CurrentTime);
    }

    XTestFakeKeyEvent(osk->dpy, kc, True, CurrentTime);
    XTestFakeKeyEvent(osk->dpy, kc, False, CurrentTime);

    if (need_shift && shift_kc) {
        XTestFakeKeyEvent(osk->dpy, shift_kc, False, CurrentTime);
    }
    if (osk->ctrl && ctrl_kc) {
        XTestFakeKeyEvent(osk->dpy, ctrl_kc, False, CurrentTime);
    }
    XFlush(osk->dpy);
}

void lx_osk_init(LxOSK *osk, Display *dpy, int screen, Window root,
                 int screen_w, int screen_h, XFontStruct *font) {
    memset(osk, 0, sizeof(*osk));
    osk->dpy = dpy;
    osk->screen = screen;
    osk->screen_w = screen_w;
    osk->screen_h = screen_h;
    osk->font = font;
    osk->pressed_row = -1;
    osk->pressed_col = -1;
    osk->repeat_row = -1;
    osk->repeat_col = -1;

    int ev_b, err_b, maj, min;
    osk->xtest_avail = XTestQueryExtension(dpy, &ev_b, &err_b, &maj, &min) ? 1 : 0;

    XSetWindowAttributes swa;
    memset(&swa, 0, sizeof(swa));
    swa.override_redirect = True; /* Never steals input focus from active app */
    swa.background_pixel  = 0x161a23UL;
    swa.event_mask        = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                            PointerMotionMask | LeaveWindowMask;

    osk->win = XCreateWindow(
        dpy, root,
        0, screen_h - LX_OSK_HEIGHT,
        (unsigned int)screen_w, (unsigned int)LX_OSK_HEIGHT,
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWOverrideRedirect | CWBackPixel | CWEventMask, &swa
    );

    osk->gc = XCreateGC(dpy, osk->win, 0, NULL);
    if (font) {
        XSetFont(dpy, osk->gc, font->fid);
    }
}

void lx_osk_destroy(LxOSK *osk) {
    if (!osk || !osk->dpy) return;
    if (osk->gc) XFreeGC(osk->dpy, osk->gc);
    if (osk->win) XDestroyWindow(osk->dpy, osk->win);
}

void lx_osk_set_visible(LxOSK *osk, int visible) {
    if (!osk) return;
    osk->visible = visible ? 1 : 0;
    if (osk->visible) {
        XMapRaised(osk->dpy, osk->win);
        lx_osk_draw(osk);
    } else {
        XUnmapWindow(osk->dpy, osk->win);
    }
    XFlush(osk->dpy);
}

static void compute_key_rect(const LxOSK *osk, int row, int col, int *x, int *y, int *w, int *h) {
    const OskRow *rows = active_layout(osk);
    int pad_x = 6;
    int pad_y = 6;
    int gap = 5;
    int row_h = (LX_OSK_HEIGHT - pad_y * 2 - gap * (OSK_ROWS - 1)) / OSK_ROWS;

    int total_w_units = 0;
    for (int c = 0; c < rows[row].count; c++) {
        total_w_units += rows[row].keys[c].weight;
    }

    int usable_w = osk->screen_w - pad_x * 2 - gap * (rows[row].count - 1);
    int cur_x = pad_x;
    for (int c = 0; c < col; c++) {
        cur_x += (usable_w * rows[row].keys[c].weight) / total_w_units + gap;
    }
    int kw = (usable_w * rows[row].keys[col].weight) / total_w_units;
    if (col == rows[row].count - 1) {
        kw = (osk->screen_w - pad_x) - cur_x;
    }

    *x = cur_x;
    *y = pad_y + row * (row_h + gap);
    *w = kw;
    *h = row_h;
}

/* Draw one glyph from the embedded large bold bitmap font (top-left x,y). */
static void draw_glyph(LxOSK *osk, int x, int y, unsigned char ch) {
    if (ch < OSK_FONT_FIRST || ch > OSK_FONT_LAST) return;
    const uint16_t *rows = osk_font_bits[ch - OSK_FONT_FIRST];
    XPoint pts[OSK_FONT_W * OSK_FONT_H];
    int n = 0;
    for (int gy = 0; gy < OSK_FONT_H; gy++) {
        uint16_t bits = rows[gy];
        if (!bits) continue;
        for (int gx = 0; gx < OSK_FONT_W; gx++) {
            if (bits & (uint16_t)(1u << (OSK_FONT_W - 1 - gx))) {
                pts[n].x = (short)(x + gx);
                pts[n].y = (short)(y + gy);
                n++;
            }
        }
    }
    if (n > 0) XDrawPoints(osk->dpy, osk->win, osk->gc, pts, n, CoordModeOrigin);
}

static void draw_big_text_centered(LxOSK *osk, int kx, int ky, int kw, int kh, const char *txt) {
    int len = (int)strlen(txt);
    int tw = len * OSK_FONT_W;
    int tx = kx + (kw - tw) / 2;
    int ty = ky + (kh - OSK_FONT_H) / 2;
    for (int i = 0; i < len; i++) {
        draw_glyph(osk, tx + i * OSK_FONT_W, ty, (unsigned char)txt[i]);
    }
}

/* Filled triangle arrows: dir 0=left, 1=down, 2=up, 3=right */
static void draw_arrow(LxOSK *osk, int kx, int ky, int kw, int kh, int dir) {
    int cx = kx + kw / 2;
    int cy = ky + kh / 2;
    int a = 13; /* half size */
    XPoint p[3];
    if (dir == 0) {
        p[0].x = (short)(cx - a); p[0].y = (short)cy;
        p[1].x = (short)(cx + a); p[1].y = (short)(cy - a);
        p[2].x = (short)(cx + a); p[2].y = (short)(cy + a);
    } else if (dir == 3) {
        p[0].x = (short)(cx + a); p[0].y = (short)cy;
        p[1].x = (short)(cx - a); p[1].y = (short)(cy - a);
        p[2].x = (short)(cx - a); p[2].y = (short)(cy + a);
    } else if (dir == 2) {
        p[0].x = (short)cx;       p[0].y = (short)(cy - a);
        p[1].x = (short)(cx - a); p[1].y = (short)(cy + a);
        p[2].x = (short)(cx + a); p[2].y = (short)(cy + a);
    } else {
        p[0].x = (short)cx;       p[0].y = (short)(cy + a);
        p[1].x = (short)(cx - a); p[1].y = (short)(cy - a);
        p[2].x = (short)(cx + a); p[2].y = (short)(cy - a);
    }
    XFillPolygon(osk->dpy, osk->win, osk->gc, p, 3, Convex, CoordModeOrigin);
}

static int arrow_dir(KeySym sym) {
    if (sym == XK_Left)  return 0;
    if (sym == XK_Down)  return 1;
    if (sym == XK_Up)    return 2;
    if (sym == XK_Right) return 3;
    return -1;
}

void lx_osk_draw(LxOSK *osk) {
    if (!osk || !osk->visible) return;
    Display *dpy = osk->dpy;
    GC gc = osk->gc;

    /* Background + top accent line */
    XSetForeground(dpy, gc, 0x151922UL);
    XFillRectangle(dpy, osk->win, gc, 0, 0, (unsigned int)osk->screen_w, (unsigned int)LX_OSK_HEIGHT);
    XSetForeground(dpy, gc, 0x334155UL);
    XDrawLine(dpy, osk->win, gc, 0, 0, osk->screen_w, 0);

    const OskRow *rows = active_layout(osk);
    for (int r = 0; r < OSK_ROWS; r++) {
        for (int c = 0; c < rows[r].count; c++) {
            const OskKey *k = &rows[r].keys[c];
            int kx, ky, kw, kh;
            compute_key_rect(osk, r, c, &kx, &ky, &kw, &kh);

            unsigned long bg = 0x262d3dUL;
            unsigned long border = 0x3b4559UL;
            unsigned long fg = 0xf8fafcUL;

            if (k->kind == KEY_SHIFT && osk->shift) {
                bg = 0x2563ebUL; border = 0x60a5faUL;
            } else if (k->kind == KEY_CTRL && osk->ctrl) {
                bg = 0x2563ebUL; border = 0x60a5faUL;
            } else if (k->kind == KEY_LAYER || k->kind == KEY_HIDE ||
                       k->sym == XK_Return || k->sym == XK_BackSpace ||
                       k->sym == XK_Tab || k->sym == XK_Escape) {
                bg = 0x1e2432UL;
            }
            if (r == osk->pressed_row && c == osk->pressed_col) {
                bg = 0x3b82f6UL;
                border = 0x93c5fdUL;
            }

            XSetForeground(dpy, gc, bg);
            XFillRectangle(dpy, osk->win, gc, kx, ky, (unsigned int)kw, (unsigned int)kh);
            XSetForeground(dpy, gc, border);
            XDrawRectangle(dpy, osk->win, gc, kx, ky, (unsigned int)(kw - 1), (unsigned int)(kh - 1));

            XSetForeground(dpy, gc, fg);
            int ad = arrow_dir(k->sym);
            if (ad >= 0) {
                draw_arrow(osk, kx, ky, kw, kh, ad);
            } else {
                const char *txt = (osk->shift && k->shift_label) ? k->shift_label : k->label;
                draw_big_text_centered(osk, kx, ky, kw, kh, txt);
            }
        }
    }
    XFlush(dpy);
}

static int hit_test(const LxOSK *osk, int mx, int my, int *out_r, int *out_c) {
    const OskRow *rows = active_layout(osk);
    for (int r = 0; r < OSK_ROWS; r++) {
        for (int c = 0; c < rows[r].count; c++) {
            int kx, ky, kw, kh;
            compute_key_rect(osk, r, c, &kx, &ky, &kw, &kh);
            if (mx >= kx && mx < kx + kw && my >= ky && my < ky + kh) {
                *out_r = r;
                *out_c = c;
                return 1;
            }
        }
    }
    return 0;
}

static int key_is_repeatable(const OskKey *k) {
    if (k->kind != KEY_NORMAL) return 0;
    return (k->sym == XK_BackSpace || arrow_dir(k->sym) >= 0);
}

static void stop_repeat(LxOSK *osk) {
    osk->repeat_active = 0;
    osk->repeat_row = -1;
    osk->repeat_col = -1;
}

static void clear_pressed(LxOSK *osk) {
    stop_repeat(osk);
    if (osk->pressed_row >= 0) {
        osk->pressed_row = -1;
        osk->pressed_col = -1;
        lx_osk_draw(osk);
    }
}

static void press_key(LxOSK *osk, int r, int c, uint64_t now) {
    const OskKey *k = &active_layout(osk)[r].keys[c];
    if (k->kind == KEY_SHIFT) {
        osk->shift = !osk->shift;
    } else if (k->kind == KEY_CTRL) {
        osk->ctrl = !osk->ctrl;
    } else if (k->kind == KEY_LAYER) {
        osk->layer = !osk->layer;
    } else {
        KeySym sym = (osk->shift && k->shift_sym != NoSymbol) ? k->shift_sym : k->sym;
        inject_keysym(osk, sym);
        /* Sticky modifiers are consumed by the first emitted key only */
        if (osk->shift) osk->shift = 0;
        if (osk->ctrl)  osk->ctrl  = 0;
        if (key_is_repeatable(k)) {
            osk->repeat_active = 1;
            osk->repeat_row = r;
            osk->repeat_col = c;
            osk->repeat_layer = osk->layer;
            osk->repeat_sym = sym;
            osk->repeat_next_ms = now + LX_OSK_REPEAT_DELAY_MS;
        }
    }
}

int lx_osk_handle_event(LxOSK *osk, const XEvent *ev) {
    if (!osk || !osk->visible || ev->xany.window != osk->win) return 0;

    if (ev->type == Expose && ev->xexpose.count == 0) {
        lx_osk_draw(osk);
        return 1;
    }
    if (ev->type == ButtonPress && ev->xbutton.button == Button1) {
        uint64_t now = lx_now_ms();
        if (now - osk->last_tap_ms < OSK_TAP_DEBOUNCE_MS) {
            return 1;
        }
        osk->last_tap_ms = now;
        stop_repeat(osk);

        int r = -1, c = -1;
        if (!hit_test(osk, ev->xbutton.x, ev->xbutton.y, &r, &c)) {
            clear_pressed(osk);
            return 1;
        }

        osk->pressed_row = r;
        osk->pressed_col = c;
        lx_osk_draw(osk);

        const OskKey *k = &active_layout(osk)[r].keys[c];
        if (k->kind == KEY_HIDE) {
            osk->pressed_row = -1;
            osk->pressed_col = -1;
            return 2;
        }
        press_key(osk, r, c, now);
        /* Modifier/layer toggles change labels: redraw */
        lx_osk_draw(osk);
        return 1;
    }
    if (ev->type == ButtonRelease && ev->xbutton.button == Button1) {
        clear_pressed(osk);
        return 1;
    }
    if (ev->type == MotionNotify) {
        if (osk->pressed_row >= 0) {
            int r = -1, c = -1;
            if (!hit_test(osk, ev->xmotion.x, ev->xmotion.y, &r, &c) ||
                r != osk->pressed_row || c != osk->pressed_col) {
                clear_pressed(osk);
            }
        }
        return 1;
    }
    if (ev->type == LeaveNotify) {
        clear_pressed(osk);
        return 1;
    }
    return 1;
}

int lx_osk_next_timeout_ms(const LxOSK *osk, uint64_t now) {
    if (!osk || !osk->visible || !osk->repeat_active) return -1;
    if (now >= osk->repeat_next_ms) return 0;
    return (int)(osk->repeat_next_ms - now);
}

void lx_osk_tick(LxOSK *osk, uint64_t now) {
    if (!osk || !osk->repeat_active) return;
    if (!osk->visible || osk->layer != osk->repeat_layer) {
        stop_repeat(osk);
        return;
    }
    if (now < osk->repeat_next_ms) return;
    inject_keysym(osk, osk->repeat_sym);
    osk->repeat_next_ms = now + LX_OSK_REPEAT_INTERVAL_MS;
}

/* Layout introspection (unit tests) */
int lx_osk_layout_count(int layer, unsigned long sym, const char *label) {
    const OskRow *rows = (layer == 0) ? LAYER_ALPHA : LAYER_SYM;
    int n = 0;
    for (int r = 0; r < OSK_ROWS; r++) {
        for (int c = 0; c < rows[r].count; c++) {
            const OskKey *k = &rows[r].keys[c];
            if (sym != 0 && k->sym != (KeySym)sym && k->shift_sym != (KeySym)sym) continue;
            if (label && strcmp(k->label, label) != 0 &&
                !(k->shift_label && strcmp(k->shift_label, label) == 0)) continue;
            n++;
        }
    }
    return n;
}
