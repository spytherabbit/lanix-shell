#include "wm.h"
#include "util.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>

static int g_wm_access_err = 0;

static int wm_error_handler(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    if (ev->error_code == BadAccess) {
        g_wm_access_err = 1;
    }
    return 0;
}

static int ignore_x_errors(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    return 0;
}

static int is_ignored(const LxWM *wm, Window w) {
    if (w == None || w == wm->root) return 1;
    for (int i = 0; i < wm->ignore_count; i++) {
        if (wm->ignore_wins[i] == w) return 1;
    }
    for (int i = 0; i < wm->count; i++) {
        if (wm->clients[i].frame == w || wm->clients[i].grip == w) return 1;
    }
    return 0;
}

static int find_by_win(const LxWM *wm, Window w) {
    for (int i = 0; i < wm->count; i++) {
        if (wm->clients[i].win == w) return i;
    }
    return -1;
}

static int find_by_frame(const LxWM *wm, Window f) {
    for (int i = 0; i < wm->count; i++) {
        if (wm->clients[i].frame == f) return i;
    }
    return -1;
}

static int find_by_grip(const LxWM *wm, Window g) {
    for (int i = 0; i < wm->count; i++) {
        if (wm->clients[i].grip == g) return i;
    }
    return -1;
}

static void fetch_title(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    Window w = wm->clients[idx].win;
    char *out = wm->clients[idx].title;
    size_t out_sz = sizeof(wm->clients[idx].title);

    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *prop = NULL;

    if (wm->net_wm_name != None &&
        XGetWindowProperty(wm->dpy, w, wm->net_wm_name, 0, 64, False,
                           wm->utf8_string, &actual_type, &actual_fmt,
                           &nitems, &bytes_after, &prop) == Success &&
        prop && nitems > 0) {
        lx_strlcpy(out, (const char *)prop, out_sz);
        XFree(prop);
        return;
    }
    if (prop) XFree(prop);

    char *wm_name = NULL;
    if (XFetchName(wm->dpy, w, &wm_name) && wm_name) {
        lx_strlcpy(out, wm_name, out_sz);
        XFree(wm_name);
        return;
    }
    lx_strlcpy(out, "App", out_sz);
}

static void draw_grip(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    LxClient *c = &wm->clients[idx];
    if (c->grip == None) return;

    int is_act = (idx == wm->active);
    XSetForeground(wm->dpy, wm->gc, is_act ? 0x2563ebUL : 0x334155UL);
    XFillRectangle(wm->dpy, c->grip, wm->gc, 0, 0, LX_GRIP_SIZE, LX_GRIP_SIZE);
    XSetForeground(wm->dpy, wm->gc, 0xe2e8f0UL);
    /* Three crisp diagonal resize lines */
    XDrawLine(wm->dpy, c->grip, wm->gc, 4, LX_GRIP_SIZE - 2, LX_GRIP_SIZE - 2, 4);
    XDrawLine(wm->dpy, c->grip, wm->gc, 8, LX_GRIP_SIZE - 2, LX_GRIP_SIZE - 2, 8);
    XDrawLine(wm->dpy, c->grip, wm->gc, 12, LX_GRIP_SIZE - 2, LX_GRIP_SIZE - 2, 12);
}

static void draw_frame(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    LxClient *c = &wm->clients[idx];
    if (c->frame == None) return;

    int is_act = (idx == wm->active);
    unsigned long bar_bg = is_act ? 0x232d40UL : 0x1a202cUL;
    unsigned long border = is_act ? 0x3b82f6UL : 0x334155UL;

    /* Outer border */
    XSetForeground(wm->dpy, wm->gc, border);
    XFillRectangle(wm->dpy, c->frame, wm->gc, 0, 0, (unsigned int)c->w, (unsigned int)c->h);

    /* Title bar background */
    XSetForeground(wm->dpy, wm->gc, bar_bg);
    XFillRectangle(wm->dpy, c->frame, wm->gc, LX_FRAME_BORDER, LX_FRAME_BORDER,
                   (unsigned int)(c->w - 2 * LX_FRAME_BORDER),
                   (unsigned int)(LX_FRAME_TITLE_H - LX_FRAME_BORDER));

    /* Title bar bottom separator */
    XSetForeground(wm->dpy, wm->gc, 0x334155UL);
    XDrawLine(wm->dpy, c->frame, wm->gc, 0, LX_FRAME_TITLE_H - 1, c->w, LX_FRAME_TITLE_H - 1);

    /* Window title */
    if (wm->font) XSetFont(wm->dpy, wm->gc, wm->font->fid);
    int max_chars = (c->w - 104) / 8;
    if (max_chars < 4) max_chars = 4;
    char tbuf[96];
    lx_strlcpy(tbuf, c->title, (size_t)max_chars + 1 < sizeof(tbuf) ? (size_t)max_chars + 1 : sizeof(tbuf));
    int asc = wm->font ? wm->font->ascent : 10;
    int desc = wm->font ? wm->font->descent : 3;
    int ty = (LX_FRAME_TITLE_H + asc - desc) / 2;
    XSetForeground(wm->dpy, wm->gc, is_act ? 0xf8fafcUL : 0x94a3b8UL);
    XDrawString(wm->dpy, c->frame, wm->gc, 10, ty, tbuf, (int)strlen(tbuf));

    /* [M] Maximize/Restore button */
    int mx = c->w - 76;
    XSetForeground(wm->dpy, wm->gc, c->maximized ? 0x2563ebUL : 0x2d3748UL);
    XFillRectangle(wm->dpy, c->frame, wm->gc, mx, 3, 34, 22);
    XSetForeground(wm->dpy, wm->gc, 0x475569UL);
    XDrawRectangle(wm->dpy, c->frame, wm->gc, mx, 3, 33, 21);
    const char *mlbl = c->maximized ? "F" : "M";
    XSetForeground(wm->dpy, wm->gc, 0xf8fafcUL);
    XDrawString(wm->dpy, c->frame, wm->gc, mx + 13, 19, mlbl, 1);

    /* [X] Close button */
    int xx = c->w - 38;
    XSetForeground(wm->dpy, wm->gc, 0x991b1bUL);
    XFillRectangle(wm->dpy, c->frame, wm->gc, xx, 3, 34, 22);
    XSetForeground(wm->dpy, wm->gc, 0xef4444UL);
    XDrawRectangle(wm->dpy, c->frame, wm->gc, xx, 3, 33, 21);
    XSetForeground(wm->dpy, wm->gc, 0xfef2f2UL);
    XDrawString(wm->dpy, c->frame, wm->gc, xx + 13, 19, "X", 1);

    draw_grip(wm, idx);
}

static void apply_geometry(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    LxClient *c = &wm->clients[idx];

    int max_h = wm->screen_h - wm->top_bar_h - wm->osk_h;
    if (max_h < 120) max_h = 120;

    if (c->maximized) {
        c->x = 0;
        c->y = wm->top_bar_h;
        c->w = wm->screen_w;
        c->h = max_h;
    } else {
        if (c->w < 260) c->w = 260;
        if (c->h < 160) c->h = 160;
        if (c->w > wm->screen_w) c->w = wm->screen_w;
        if (c->h > max_h) c->h = max_h;
        if (c->y < wm->top_bar_h) c->y = wm->top_bar_h;
        if (c->y + c->h > wm->top_bar_h + max_h) {
            c->y = wm->top_bar_h + max_h - c->h;
            if (c->y < wm->top_bar_h) c->y = wm->top_bar_h;
        }
        if (c->x + c->w < 80) c->x = 80 - c->w;
        if (c->x > wm->screen_w - 80) c->x = wm->screen_w - 80;
    }

    int cw = c->w - 2 * LX_FRAME_BORDER;
    int ch = c->h - LX_FRAME_TITLE_H - LX_FRAME_BORDER;
    if (cw < 80) cw = 80;
    if (ch < 60) ch = 60;

    XMoveResizeWindow(wm->dpy, c->frame, c->x, c->y, (unsigned int)c->w, (unsigned int)c->h);
    XMoveResizeWindow(wm->dpy, c->win, LX_FRAME_BORDER, LX_FRAME_TITLE_H, (unsigned int)cw, (unsigned int)ch);

    if (c->maximized) {
        XUnmapWindow(wm->dpy, c->grip);
    } else {
        XMoveResizeWindow(wm->dpy, c->grip, c->w - LX_GRIP_SIZE, c->h - LX_GRIP_SIZE, LX_GRIP_SIZE, LX_GRIP_SIZE);
        XMapRaised(wm->dpy, c->grip);
    }
    draw_frame(wm, idx);
}

static void close_client_idx(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    Window w = wm->clients[idx].win;

    Atom *protos = NULL;
    int n = 0;
    int supports_delete = 0;
    if (XGetWMProtocols(wm->dpy, w, &protos, &n) && protos) {
        for (int i = 0; i < n; i++) {
            if (protos[i] == wm->wm_delete_window) {
                supports_delete = 1;
                break;
            }
        }
        XFree(protos);
    }

    if (supports_delete) {
        XEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = ClientMessage;
        ev.xclient.window = w;
        ev.xclient.message_type = wm->wm_protocols;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = (long)wm->wm_delete_window;
        ev.xclient.data.l[1] = CurrentTime;
        XSendEvent(wm->dpy, w, False, NoEventMask, &ev);
    } else {
        XKillClient(wm->dpy, w);
    }
    XFlush(wm->dpy);
}

void lx_wm_init(LxWM *wm, Display *dpy, Window root, int screen_w, int screen_h,
                int top_bar_h, XFontStruct *font) {
    memset(wm, 0, sizeof(*wm));
    wm->dpy = dpy;
    wm->root = root;
    wm->screen_w = screen_w;
    wm->screen_h = screen_h;
    wm->top_bar_h = top_bar_h;
    wm->font = font;
    wm->active = -1;
    wm->drag_idx = -1;

    wm->gc = XCreateGC(dpy, root, 0, NULL);
    if (font) XSetFont(dpy, wm->gc, font->fid);

    wm->wm_protocols     = XInternAtom(dpy, "WM_PROTOCOLS", False);
    wm->wm_delete_window = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    wm->net_wm_name      = XInternAtom(dpy, "_NET_WM_NAME", False);
    wm->utf8_string      = XInternAtom(dpy, "UTF8_STRING", False);

    g_wm_access_err = 0;
    XSetErrorHandler(wm_error_handler);
    XSelectInput(dpy, root, SubstructureRedirectMask | SubstructureNotifyMask | PropertyChangeMask);
    XSync(dpy, False);
    XSetErrorHandler(ignore_x_errors);

    wm->is_wm = (g_wm_access_err == 0);
}

void lx_wm_destroy(LxWM *wm) {
    if (!wm || !wm->dpy) return;
    if (wm->gc) XFreeGC(wm->dpy, wm->gc);
}

void lx_wm_ignore_window(LxWM *wm, Window w) {
    if (wm->ignore_count < 8 && w != None) {
        wm->ignore_wins[wm->ignore_count++] = w;
    }
}

void lx_wm_focus_active(LxWM *wm) {
    if (wm->active < 0 || wm->active >= wm->count) return;
    LxClient *c = &wm->clients[wm->active];
    XRaiseWindow(wm->dpy, c->frame);
    XSetInputFocus(wm->dpy, c->win, RevertToPointerRoot, CurrentTime);
    for (int i = 0; i < wm->count; i++) {
        draw_frame(wm, i);
    }
    XFlush(wm->dpy);
}

void lx_wm_set_osk_height(LxWM *wm, int osk_h) {
    wm->osk_h = osk_h;
    for (int i = 0; i < wm->count; i++) {
        apply_geometry(wm, i);
    }
    XFlush(wm->dpy);
}

void lx_wm_cycle_next(LxWM *wm) {
    if (wm->count <= 1) return;
    wm->active = (wm->active + 1) % wm->count;
    lx_wm_focus_active(wm);
}

static void toggle_maximize_idx(LxWM *wm, int idx) {
    if (idx < 0 || idx >= wm->count) return;
    LxClient *c = &wm->clients[idx];
    if (!c->maximized) {
        c->float_x = c->x;
        c->float_y = c->y;
        c->float_w = c->w;
        c->float_h = c->h;
        c->maximized = 1;
    } else {
        c->maximized = 0;
        c->x = c->float_x;
        c->y = c->float_y;
        c->w = c->float_w;
        c->h = c->float_h;
    }
    wm->active = idx;
    apply_geometry(wm, idx);
    lx_wm_focus_active(wm);
}

void lx_wm_toggle_maximize_active(LxWM *wm) {
    toggle_maximize_idx(wm, wm->active);
}

void lx_wm_close_active(LxWM *wm) {
    close_client_idx(wm, wm->active);
}

const char *lx_wm_active_title(const LxWM *wm) {
    if (wm->active < 0 || wm->active >= wm->count) return NULL;
    return wm->clients[wm->active].title;
}

static int add_client(LxWM *wm, Window w) {
    if (is_ignored(wm, w)) return 0;
    int idx = find_by_win(wm, w);
    if (idx >= 0) {
        wm->active = idx;
        fetch_title(wm, idx);
        lx_wm_focus_active(wm);
        return 1;
    }
    if (wm->count >= LX_WM_MAX_CLIENTS) return 0;

    XWindowAttributes attr;
    if (!XGetWindowAttributes(wm->dpy, w, &attr) || attr.override_redirect) {
        return 0;
    }

    idx = wm->count++;
    LxClient *c = &wm->clients[idx];
    memset(c, 0, sizeof(*c));
    c->win = w;
    fetch_title(wm, idx);

    /* Default floating geometry with gentle cascade */
    int cascade = (idx % 5) * 28;
    int usable_h = wm->screen_h - wm->top_bar_h - wm->osk_h;
    c->w = 760;
    c->h = (usable_h > 460) ? 430 : (usable_h - 32);
    if (c->h < 220) c->h = 220;
    c->x = 40 + cascade;
    c->y = wm->top_bar_h + 24 + cascade;
    if (c->x + c->w > wm->screen_w - 16) c->x = 24;
    if (c->y + c->h > wm->screen_h - wm->osk_h - 8) c->y = wm->top_bar_h + 16;
    c->float_x = c->x; c->float_y = c->y;
    c->float_w = c->w; c->float_h = c->h;
    c->maximized = 0;

    XSetWindowAttributes swa;
    memset(&swa, 0, sizeof(swa));
    swa.background_pixel = 0x1e2533UL;
    swa.event_mask = SubstructureRedirectMask | SubstructureNotifyMask |
                     ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask;

    c->frame = XCreateWindow(
        wm->dpy, wm->root,
        c->x, c->y, (unsigned int)c->w, (unsigned int)c->h,
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWBackPixel | CWEventMask, &swa
    );

    swa.background_pixel = 0x2563ebUL;
    swa.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask;
    c->grip = XCreateWindow(
        wm->dpy, c->frame,
        c->w - LX_GRIP_SIZE, c->h - LX_GRIP_SIZE,
        LX_GRIP_SIZE, LX_GRIP_SIZE,
        0, CopyFromParent, InputOutput, CopyFromParent,
        CWBackPixel | CWEventMask, &swa
    );

    XSetWindowBorderWidth(wm->dpy, w, 0);
    XAddToSaveSet(wm->dpy, w);
    XSelectInput(wm->dpy, w, PropertyChangeMask | FocusChangeMask);
    XGrabButton(wm->dpy, Button1, AnyModifier, w, False,
                ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);

    XReparentWindow(wm->dpy, w, c->frame, LX_FRAME_BORDER, LX_FRAME_TITLE_H);
    wm->active = idx;
    apply_geometry(wm, idx);
    XMapWindow(wm->dpy, w);
    XMapRaised(wm->dpy, c->frame);
    XMapRaised(wm->dpy, c->grip);
    lx_wm_focus_active(wm);
    return 1;
}

static int remove_client(LxWM *wm, Window w) {
    int idx = find_by_win(wm, w);
    if (idx < 0) return 0;

    if (wm->drag_idx == idx) {
        wm->drag_mode = LX_DRAG_NONE;
        wm->drag_idx = -1;
        XUngrabPointer(wm->dpy, CurrentTime);
    } else if (wm->drag_idx > idx) {
        wm->drag_idx--;
    }

    LxClient *c = &wm->clients[idx];
    if (c->grip != None) XDestroyWindow(wm->dpy, c->grip);
    if (c->frame != None) XDestroyWindow(wm->dpy, c->frame);

    for (int i = idx; i + 1 < wm->count; i++) {
        wm->clients[i] = wm->clients[i + 1];
    }
    wm->count--;
    if (wm->count == 0) {
        wm->active = -1;
    } else {
        if (wm->active >= wm->count) wm->active = wm->count - 1;
        lx_wm_focus_active(wm);
    }
    XFlush(wm->dpy);
    return 1;
}

int lx_wm_handle_event(LxWM *wm, const XEvent *ev) {
    if (!wm->is_wm) return 0;

    switch (ev->type) {
        case MapRequest: {
            Window w = ev->xmaprequest.window;
            if (is_ignored(wm, w)) {
                XMapWindow(wm->dpy, w);
                return 0;
            }
            return add_client(wm, w);
        }
        case ConfigureRequest: {
            const XConfigureRequestEvent *cr = &ev->xconfigurerequest;
            int idx = find_by_win(wm, cr->window);
            if (idx >= 0) {
                apply_geometry(wm, idx);
            } else if (is_ignored(wm, cr->window)) {
                XWindowChanges wc;
                wc.x = cr->x; wc.y = cr->y;
                wc.width = cr->width; wc.height = cr->height;
                wc.border_width = cr->border_width;
                wc.sibling = cr->above; wc.stack_mode = cr->detail;
                XConfigureWindow(wm->dpy, cr->window, (unsigned int)cr->value_mask, &wc);
            }
            return 0;
        }
        case UnmapNotify:
            return remove_client(wm, ev->xunmap.window);
        case DestroyNotify:
            return remove_client(wm, ev->xdestroywindow.window);
        case Expose: {
            if (ev->xexpose.count != 0) return 0;
            int fidx = find_by_frame(wm, ev->xexpose.window);
            if (fidx >= 0) { draw_frame(wm, fidx); return 0; }
            int gidx = find_by_grip(wm, ev->xexpose.window);
            if (gidx >= 0) { draw_grip(wm, gidx); return 0; }
            return 0;
        }
        case ButtonPress: {
            if (ev->xbutton.button != Button1) return 0;

            /* Click inside client window: raise & focus, then replay click to app */
            int cidx = find_by_win(wm, ev->xbutton.window);
            if (cidx >= 0) {
                wm->active = cidx;
                lx_wm_focus_active(wm);
                XAllowEvents(wm->dpy, ReplayPointer, ev->xbutton.time);
                return 1;
            }

            /* Click on bottom-right resize grip */
            int gidx = find_by_grip(wm, ev->xbutton.window);
            if (gidx >= 0) {
                LxClient *c = &wm->clients[gidx];
                wm->active = gidx;
                lx_wm_focus_active(wm);
                wm->drag_mode = LX_DRAG_RESIZE;
                wm->drag_idx = gidx;
                wm->drag_start_x = ev->xbutton.x_root;
                wm->drag_start_y = ev->xbutton.y_root;
                wm->drag_orig_w = c->w;
                wm->drag_orig_h = c->h;
                XGrabPointer(wm->dpy, c->grip, False,
                             PointerMotionMask | ButtonReleaseMask,
                             GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
                return 1;
            }

            /* Click on frame title bar */
            int fidx = find_by_frame(wm, ev->xbutton.window);
            if (fidx >= 0) {
                LxClient *c = &wm->clients[fidx];
                wm->active = fidx;
                lx_wm_focus_active(wm);

                int lx = ev->xbutton.x;
                int ly = ev->xbutton.y;
                if (ly < LX_FRAME_TITLE_H) {
                    /* [X] close button */
                    if (lx >= c->w - 38 && lx <= c->w - 4) {
                        close_client_idx(wm, fidx);
                        return 1;
                    }
                    /* [M] maximize / restore button */
                    if (lx >= c->w - 76 && lx <= c->w - 42) {
                        toggle_maximize_idx(wm, fidx);
                        return 1;
                    }
                    /* Drag title bar to move (unmaximize if needed) */
                    if (c->maximized) {
                        c->maximized = 0;
                        c->w = (c->float_w >= 260) ? c->float_w : 760;
                        c->h = (c->float_h >= 160) ? c->float_h : 420;
                        c->x = ev->xbutton.x_root - c->w / 2;
                        c->y = wm->top_bar_h;
                        apply_geometry(wm, fidx);
                    }
                    wm->drag_mode = LX_DRAG_MOVE;
                    wm->drag_idx = fidx;
                    wm->drag_start_x = ev->xbutton.x_root;
                    wm->drag_start_y = ev->xbutton.y_root;
                    wm->drag_orig_x = c->x;
                    wm->drag_orig_y = c->y;
                    XGrabPointer(wm->dpy, c->frame, False,
                                 PointerMotionMask | ButtonReleaseMask,
                                 GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
                }
                return 1;
            }
            return 0;
        }
        case MotionNotify: {
            if (wm->drag_mode == LX_DRAG_NONE || wm->drag_idx < 0 || wm->drag_idx >= wm->count) {
                return 0;
            }
            LxClient *c = &wm->clients[wm->drag_idx];
            int dx = ev->xmotion.x_root - wm->drag_start_x;
            int dy = ev->xmotion.y_root - wm->drag_start_y;

            if (wm->drag_mode == LX_DRAG_MOVE) {
                int nx = wm->drag_orig_x + dx;
                int ny = wm->drag_orig_y + dy;
                if (ny < wm->top_bar_h) ny = wm->top_bar_h;
                if (ny > wm->screen_h - 40) ny = wm->screen_h - 40;
                if (nx + c->w < 80) nx = 80 - c->w;
                if (nx > wm->screen_w - 80) nx = wm->screen_w - 80;
                c->x = nx;
                c->y = ny;
                c->float_x = nx;
                c->float_y = ny;
                XMoveWindow(wm->dpy, c->frame, c->x, c->y);
                XFlush(wm->dpy);
            } else if (wm->drag_mode == LX_DRAG_RESIZE) {
                int nw = wm->drag_orig_w + dx;
                int nh = wm->drag_orig_h + dy;
                int max_w = wm->screen_w - c->x;
                int max_h = (wm->screen_h - wm->osk_h) - c->y;
                if (nw < 260) nw = 260;
                if (nh < 160) nh = 160;
                if (nw > max_w) nw = max_w;
                if (nh > max_h) nh = max_h;
                c->w = nw;
                c->h = nh;
                c->float_w = nw;
                c->float_h = nh;
                apply_geometry(wm, wm->drag_idx);
                XFlush(wm->dpy);
            }
            return 0;
        }
        case ButtonRelease: {
            if (wm->drag_mode != LX_DRAG_NONE) {
                wm->drag_mode = LX_DRAG_NONE;
                wm->drag_idx = -1;
                XUngrabPointer(wm->dpy, CurrentTime);
            }
            return 0;
        }
        case PropertyNotify: {
            int idx = find_by_win(wm, ev->xproperty.window);
            if (idx >= 0 && (ev->xproperty.atom == XA_WM_NAME || ev->xproperty.atom == wm->net_wm_name)) {
                fetch_title(wm, idx);
                draw_frame(wm, idx);
                return 1;
            }
            return 0;
        }
        default:
            return 0;
    }
}

Window lx_wm_active_window(const LxWM *wm) {
    if (!wm || wm->active < 0 || wm->active >= wm->count) return None;
    return wm->clients[wm->active].win;
}
