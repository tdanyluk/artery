// Where the window starts: about two thirds of the screen, in its middle. Another one comes up a bit lower and further right.
// Under Wayland a program can't say where its windows go, so there only the size is ours.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xcb/xcb.h>

enum { LEAST_W = 800, LEAST_H = 560, STEP = 28, STEPS = 6, DEEPEST = 4, TITLE_H = 24 };
typedef struct { int x, y, w, h; } Area;
typedef struct { int w, h, scale; } Output;

static int larger(int a, int b) { return a > b ? a : b; }
static int smaller(int a, int b) { return a < b ? a : b; }

static void out_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sub, const char *make, const char *model, int32_t turned) {
    (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sub; (void)make; (void)model; (void)turned;
}
static void out_mode(void *d, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t rate) {
    Output *out = d;
    (void)o; (void)rate;
    if (flags & WL_OUTPUT_MODE_CURRENT) { out->w = w; out->h = h; }
}
static void out_done(void *d, struct wl_output *o) { (void)d; (void)o; }
static void out_scale(void *d, struct wl_output *o, int32_t scale) { (void)o; if (scale > 0) ((Output *)d)->scale = scale; }
static const struct wl_output_listener output_says = { .geometry = out_geometry, .mode = out_mode, .done = out_done, .scale = out_scale };

static void offered(void *d, struct wl_registry *r, uint32_t name, const char *what, uint32_t version) {
    Output *out = d;
    if (out->scale || strcmp(what, wl_output_interface.name) || version < 2) return;
    out->scale = 1;
    wl_output_add_listener(wl_registry_bind(r, name, &wl_output_interface, 2), &output_says, out);
}
static void gone(void *d, struct wl_registry *r, uint32_t name) { (void)d; (void)r; (void)name; }
static const struct wl_registry_listener registry_says = { offered, gone };

// The first screen that Wayland names.
static Area wayland_room(void) {
    Output out = { 0, 0, 0 };
    struct wl_display *d = wl_display_connect(NULL);
    if (!d) return (Area){ 0, 0, 0, 0 };
    wl_registry_add_listener(wl_display_get_registry(d), &registry_says, &out);
    if (wl_display_roundtrip(d) >= 0) wl_display_roundtrip(d);
    wl_display_disconnect(d);
    return out.scale ? (Area){ 0, 0, out.w / out.scale, out.h / out.scale } : (Area){ 0, 0, 0, 0 };
}

static xcb_get_property_reply_t *prop(xcb_connection_t *c, xcb_window_t w, const char *name) {
    xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(c, xcb_intern_atom(c, 1, (uint16_t)strlen(name), name), NULL);
    if (!a || !a->atom) { free(a); return NULL; }
    xcb_get_property_reply_t *p = xcb_get_property_reply(c, xcb_get_property(c, 0, w, a->atom, XCB_GET_PROPERTY_TYPE_ANY, 0, 65536), NULL);
    free(a);
    if (p && xcb_get_property_value_length(p) > 0) return p;
    free(p);
    return NULL;
}

// How many dots a point has: the same place where Blood's window looks.
static float x11_scale(xcb_connection_t *c, xcb_window_t root) {
    xcb_get_property_reply_t *p = prop(c, root, "RESOURCE_MANAGER");
    if (!p) return 1;
    char *text = strndup(xcb_get_property_value(p), (size_t)xcb_get_property_value_length(p));
    const char *at = text ? strstr(text, "Xft.dpi:") : NULL;
    float scale = at ? strtof(at + 8, NULL) / 96 : 1;
    free(text); free(p);
    return scale >= 1 && scale <= 4 ? scale : 1;
}

// What panels leave free of the screen. Several screens side by side count as one there, so then only one of them is taken.
static Area x11_room(xcb_connection_t *c, xcb_screen_t *s) {
    Area a = { 0, 0, s->width_in_pixels, s->height_in_pixels };
    xcb_get_property_reply_t *p = prop(c, s->root, "_NET_WORKAREA");
    if (p && p->format == 32 && xcb_get_property_value_length(p) >= 16) {
        const uint32_t *v = xcb_get_property_value(p);
        if (v[2] && v[3] && v[2] <= (uint32_t)a.w && v[3] <= (uint32_t)a.h) a = (Area){ (int)v[0], (int)v[1], (int)v[2], (int)v[3] };
    }
    free(p);
    if (a.w > a.h * 5 / 2) a.w = smaller(a.w, s->height_in_pixels * 16 / 9);
    return a;
}

static Area room_in_points(void) {
    int n = 0;
    const char *wayland = getenv("WAYLAND_DISPLAY");
    if (wayland && wayland[0]) return wayland_room();
    Area a = { 0, 0, 0, 0 };
    xcb_connection_t *c = xcb_connect(NULL, &n);
    if (!xcb_connection_has_error(c)) {
        xcb_screen_t *s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
        float scale = x11_scale(c, s->root);
        a = x11_room(c, s);
        a.w = (int)((float)a.w / scale); a.h = (int)((float)a.h / scale);
    }
    xcb_disconnect(c);
    return a;
}

// The size to open with, in points: the width in the upper half, the height in the lower. 0 when there is none to say.
int artery_place_size(void) {
    if (getenv("ARTERY_ASIDE")) return 0;
    Area a = room_in_points();
    if (a.w < 320 || a.h < 240 || a.w > 30000 || a.h > 30000) return 0;
    int w = larger(a.w * 2 / 3, smaller(LEAST_W, a.w * 9 / 10)), h = larger(a.h * 2 / 3, smaller(LEAST_H, a.h * 9 / 10));
    return w << 16 | h;
}

typedef struct { xcb_window_t ours; int others; } Found;

// Looks through all windows for ours and counts the other ones of Artery.
static void look(xcb_connection_t *c, xcb_window_t w, int deep, Found *f) {
    xcb_get_property_reply_t *kind = prop(c, w, "WM_CLASS"), *pid = prop(c, w, "_NET_WM_PID");
    if (kind && pid && memmem(xcb_get_property_value(kind), (size_t)xcb_get_property_value_length(kind), "Artery", 6)) {
        if (*(uint32_t *)xcb_get_property_value(pid) == (uint32_t)getpid()) f->ours = w; else f->others++;
    }
    free(kind); free(pid);
    xcb_query_tree_reply_t *t = deep < DEEPEST ? xcb_query_tree_reply(c, xcb_query_tree(c, w), NULL) : NULL;
    for (int i = 0; t && i < xcb_query_tree_children_length(t); i++) look(c, xcb_query_tree_children(t)[i], deep + 1, f);
    free(t);
}

// The window manager places a window when it takes it over. Only after that does our wish count.
static void wait_for_manager(xcb_connection_t *c, xcb_window_t root, xcb_window_t w) {
    xcb_get_property_reply_t *manager = prop(c, root, "_NET_SUPPORTING_WM_CHECK"), *state = NULL;
    for (int i = 0; manager && !state && i < 60; i++) if (!(state = prop(c, w, "WM_STATE"))) usleep(5000);
    free(manager); free(state);
}

static void to_middle(xcb_connection_t *c, xcb_screen_t *s) {
    Found f = { 0, 0 };
    look(c, s->root, 0, &f);
    if (!f.ours) return;
    wait_for_manager(c, s->root, f.ours);
    xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(c, xcb_get_geometry(c, f.ours), NULL);
    if (!g) return;
    float scale = x11_scale(c, s->root);
    Area a = x11_room(c, s);
    int step = (int)(STEP * scale) * (f.others % STEPS);
    int y = larger(0, a.h - g->height - (int)(TITLE_H * scale)) / 2;
    uint32_t to[2] = { (uint32_t)(a.x + larger(0, a.w - g->width) / 2 + step), (uint32_t)(a.y + y + step) };
    // With an answer: a wish that is still on its way is lost when the connection closes.
    free(xcb_request_check(c, xcb_configure_window_checked(c, f.ours, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y, to)));
    free(g);
}

void artery_place_after(void) {
    const char *wayland = getenv("WAYLAND_DISPLAY");
    if (getenv("ARTERY_ASIDE") || (wayland && wayland[0])) return;
    xcb_connection_t *c = xcb_connect(NULL, NULL);
    if (!xcb_connection_has_error(c)) to_middle(c, xcb_setup_roots_iterator(xcb_get_setup(c)).data);
    xcb_disconnect(c);
}
