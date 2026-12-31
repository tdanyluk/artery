// Drawing: the picture that belongs to this moment, in the size it is shown in, and the browser's own controls.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "media_player.h"

static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }

// Take the newest picture whose time has come. True when it hasn't been drawn yet.
int player_fresh(Player *p) {
    int woken = 0;
    sys_lock(&p->lock);
    double now = player_clock(p);
    int first = p->shown_turn != p->read_turn && (p->reached || p->video.done);
    while (p->frame_count && (first || (p->shown_turn == p->read_turn && p->frame_at[0] <= now))) {
        ff.av_frame_free(&p->shown);
        p->shown = p->frames[0];
        p->shown_turn = p->read_turn;
        p->frame_count--;
        memmove(p->frames, p->frames + 1, (size_t)p->frame_count * sizeof *p->frames);
        memmove(p->frame_at, p->frame_at + 1, (size_t)p->frame_count * sizeof *p->frame_at);
        p->drawn = first = 0;
        woken = 1;
    }
    sys_unlock(&p->lock);
    if (woken) sys_wake(&p->changed);
    return p->shown && !p->drawn;
}

// The size the picture gets in a place of w by h.
static void fit(const AVFrame *f, int w, int h, int *pw, int *ph) {
    AVRational a = f->sample_aspect_ratio;
    double wide = (double)f->width * (a.num > 0 && a.den > 0 ? av_q2d(a) : 1), k = (double)w / wide;
    if (k * f->height > h) k = (double)h / f->height;
    // A row of a pixel more or less is no border.
    *pw = most(1, least(w, (int)(wide * k + 0.5)));
    *ph = most(1, least(h, (int)(f->height * k + 0.5)));
    if (w - *pw < 3) *pw = w;
    if (h - *ph < 3) *ph = h;
}

static int scale(Player *p, int w, int h) {
    int pw, ph;
    if (p->drawn && p->w == w && p->h == h) return 1;
    fit(p->shown, w, h, &pw, &ph);
    if (!p->sws) {
        if (!(p->sws = ff.sws_alloc_context())) return 0;
        p->sws->flags = SWS_BILINEAR;
        p->sws->threads = 2;    // At 1800x1012: 7 ms. One takes 9 ms; all of them 4 ms, but half again the CPU time.
    }
    if (!p->picture || p->picture->width != pw || p->picture->height != ph) {
        ff.av_frame_free(&p->picture);
        if (!(p->picture = ff.av_frame_alloc())) return 0;
        p->picture->width = pw;
        p->picture->height = ph;
        p->picture->format = AV_PIX_FMT_RGBA;
        if (ff.av_frame_get_buffer(p->picture, 0) < 0) { ff.av_frame_free(&p->picture); return 0; }
    }
    if (ff.sws_scale_frame(p->sws, p->picture, p->shown) < 0) return 0;
    p->w = w;
    p->h = h;
    p->drawn = 1;
    return 1;
}

typedef struct { int x, y, w, h, sound, paused; double part; } Place;

// Pixels c to end of row r of the controls. Colours are 0xAABBGGRR.
static void controls_row(uint32_t *to, int c, int end, int r, const Place *a) {
    const uint32_t red = 0xFF3A1FDCu, grey = 0xFF808080u, ink = a->sound ? 0xFF303030u : 0xFFFFFFFFu;
    // A sound's line lies in the middle, beside its button; a picture's lies along its lower edge.
    int left = a->x + (a->sound ? a->h : 0), right = a->x + a->w - (a->sound ? a->h / 3 : 0), thick = a->sound ? 4 : most(3, a->h / 60);
    int top = a->sound ? a->y + a->h / 2 - thick / 2 : a->y + a->h - thick;
    int big = a->sound ? a->h / 6 : least(a->w, a->h) / 6, mid = a->x + (a->sound ? a->h / 2 : a->w / 2), up = abs(r - a->y - a->h / 2);
    for (int k = c; k < end; k++) {
        uint32_t *q = &to[k - c];
        if (r >= top && r < top + thick && k >= left && k < right) *q = k - left < a->part * (right - left) ? red : grey;
        else if (up < big && a->paused && k >= mid - big / 2 && k < mid + big + big / 2 - 2 * up) *q = ink;
        else if (up < big && !a->paused && a->sound && abs(k - mid) >= big / 3 && abs(k - mid) < big) *q = ink;
    }
}

static void picture_row(const Player *p, uint32_t *to, int c, int end, int r, const Place *a) {
    if (a->sound) { for (int k = 0; k < end - c; k++) to[k] = 0xFFF4F2F0u; return; }
    const AVFrame *f = p->picture;
    int x = a->x + (a->w - f->width) / 2, y = r - a->y - (a->h - f->height) / 2;
    int from = y < 0 || y >= f->height ? end : least(end, most(c, x)), stop = least(end, x + f->width);
    for (int k = c; k < end; k++) if (k < from || k >= stop) to[k - c] = 0xFF000000u;
    if (from < stop) memcpy(to + (from - c), f->data[0] + (size_t)y * f->linesize[0] + (size_t)(from - x) * 4, (size_t)(stop - from) * 4);
}

// Row r of the picture of what shows through, from pixel x on, or 0 when it has none there.
static const unsigned char *open_at(const unsigned char *open, const int *at, int x, int r) {
    if (!open || r < at[1] || r >= at[1] + at[3] || x < at[0] || x >= at[0] + at[2]) return 0;
    return open + ((size_t)(r - at[1]) * at[2] + (x - at[0])) * 4;
}

// Put n pixels of the video under the page, which has black where the video goes: page + video * open.
static void lay_under(unsigned char *page, const unsigned char *video, const unsigned char *open, int n) {
    for (int i = 0; i < n * 4; i += 4) {
        // The packed picture is a little off, so nearly open is open and nearly closed is closed.
        int t = open[i];
        if (t > 247) memcpy(page + i, video + i, 4);
        else if (t > 7) for (int k = 0; k < 3; k++) page[i + k] = (unsigned char)least(255, page[i + k] + video[i + k] * t / 255);
    }
}

// `rects`: the place, the part of it that may be touched, and where `open` lies.
int player_draw(Player *p, unsigned char *out, int ow, int oh, const int *rects, const unsigned char *open, int controls) {
    uint32_t line[8192];
    Place a = { rects[0], rects[1], rects[2], rects[3], !p->video.codec, !p->playing, 0 };
    if (a.w < 1 || a.h < 1 || a.w > 8192 || a.h > 8192 || (a.sound && !controls) || (!a.sound && !p->shown)) return -1;
    int x0 = most(most(a.x, rects[4]), 0), y0 = most(most(a.y, rects[5]), 0);
    int x1 = least(least(a.x + a.w, rects[4] + rects[6]), ow), y1 = least(least(a.y + a.h, rects[5] + rects[7]), oh);
    if (x0 >= x1 || y0 >= y1) return 0;
    if (!a.sound && !scale(p, a.w, a.h)) return -1;
    sys_lock(&p->lock);
    if (p->duration > 0) a.part = player_clock(p) / p->duration;
    sys_unlock(&p->lock);
    for (int r = y0; r < y1; r++) {
        uint32_t *page = (uint32_t *)out + (size_t)r * ow;
        int from = most(x0, rects[8]), end = least(x1, rects[8] + rects[10]);
        const unsigned char *through = from < end ? open_at(open, rects + 8, from, r) : 0;
        if (!through) from = end = x1;
        picture_row(p, line, x0, x1, r, &a);
        memcpy(page + x0, line, (size_t)(from - x0) * 4);
        if (through) lay_under((unsigned char *)(page + from), (unsigned char *)(line + (from - x0)), through, end - from);
        memcpy(page + end, line + (end - x0), (size_t)(x1 - end) * 4);
        if (controls) controls_row(page + x0, x0, x1, r, &a);
    }
    return 1;
}
