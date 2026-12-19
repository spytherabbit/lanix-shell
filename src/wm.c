#include "wm.h"
#include "util.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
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
    return 0;
}

static int find_client(const LxWM *wm, Window w) {
    for (int i = 0; i < wm->count; i++) {
        if (wm->clients[i].win == w) return i;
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

static void fit_window(LxWM *wm, Window w) {
    if (!wm->is_wm || w == None) return;
    int y = wm->top_bar_h;
    int h = wm->screen_h - wm->top_bar_h - wm->osk_h;
    if (h < 80) h = 80;
    XSetWindowBorderWidth(wm->dpy, w, 0);
    XMoveResizeWindow(wm->dpy, w, 0, y, (unsigned int)wm->screen_w, (unsigned int)h);
}

void lx_wm_init(LxWM *wm, Display *dpy, Window root, int screen_w, int screen_h, int top_bar_h) {
    memset(wm, 0, sizeof(*wm));
    wm->dpy = dpy;
    wm->root = root;
    wm->screen_w = screen_w;
    wm->screen_h = screen_h;
    wm->top_bar_h = top_bar_h;
    wm->active = -1;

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

void lx_wm_ignore_window(LxWM *wm, Window w) {
    if (wm->ignore_count < 8 && w != None) {
        wm->ignore_wins[wm->ignore_count++] = w;
    }
}

void lx_wm_focus_active(LxWM *wm) {
    if (wm->active < 0 || wm->active >= wm->count) return;
    Window w = wm->clients[wm->active].win;
    fit_window(wm, w);
    XRaiseWindow(wm->dpy, w);
    XSetInputFocus(wm->dpy, w, RevertToPointerRoot, CurrentTime);
    XFlush(wm->dpy);
}

void lx_wm_set_osk_height(LxWM *wm, int osk_h) {
    wm->osk_h = osk_h;
    if (wm->active >= 0 && wm->active < wm->count) {
        fit_window(wm, wm->clients[wm->active].win);
        XFlush(wm->dpy);
    }
}

void lx_wm_cycle_next(LxWM *wm) {
    if (wm->count <= 1) return;
    wm->active = (wm->active + 1) % wm->count;
    lx_wm_focus_active(wm);
}

void lx_wm_close_active(LxWM *wm) {
    if (wm->active < 0 || wm->active >= wm->count) return;
    Window w = wm->clients[wm->active].win;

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

const char *lx_wm_active_title(const LxWM *wm) {
    if (wm->active < 0 || wm->active >= wm->count) return NULL;
    return wm->clients[wm->active].title;
}

static int add_client(LxWM *wm, Window w) {
    if (is_ignored(wm, w)) return 0;
    int idx = find_client(wm, w);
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
    wm->clients[idx].win = w;
    fetch_title(wm, idx);
    XSelectInput(wm->dpy, w, PropertyChangeMask | FocusChangeMask);
    wm->active = idx;
    fit_window(wm, w);
    XMapWindow(wm->dpy, w);
    lx_wm_focus_active(wm);
    return 1;
}

static int remove_client(LxWM *wm, Window w) {
    int idx = find_client(wm, w);
    if (idx < 0) return 0;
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
            if (is_ignored(wm, cr->window)) {
                XWindowChanges wc;
                wc.x = cr->x; wc.y = cr->y;
                wc.width = cr->width; wc.height = cr->height;
                wc.border_width = cr->border_width;
                wc.sibling = cr->above; wc.stack_mode = cr->detail;
                XConfigureWindow(wm->dpy, cr->window, (unsigned int)cr->value_mask, &wc);
            } else {
                fit_window(wm, cr->window);
            }
            return 0;
        }
        case UnmapNotify:
            return remove_client(wm, ev->xunmap.window);
        case DestroyNotify:
            return remove_client(wm, ev->xdestroywindow.window);
        case PropertyNotify: {
            int idx = find_client(wm, ev->xproperty.window);
            if (idx >= 0 && (ev->xproperty.atom == XA_WM_NAME || ev->xproperty.atom == wm->net_wm_name)) {
                fetch_title(wm, idx);
                return 1;
            }
            return 0;
        }
        default:
            return 0;
    }
}
