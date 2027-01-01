// The painter: makes RGBA of the decoded pictures, in the size they are shown in and a moment before their time, so that
// the window's thread only takes them.
#include <stdint.h>
#include <string.h>
#include "media_player.h"

enum { QUIT, NEXT, AGAIN };

static void swap(AVFrame **a, AVFrame **b) { AVFrame *c = *a; *a = *b; *b = c; }

// The size for a picture: no larger than it is, nor than its place. 0 when the window doesn't show it.
static int fit(const Player *p, const AVFrame *f, int *w, int *h) {
    *w = f->width < p->room_w ? f->width : p->room_w;
    *h = f->height < p->room_h ? f->height : p->room_h;
    return *w > 0 && *h > 0;
}

static int pictures_ready(const Player *p) { return p->frame_count && (p->reached || p->video.done); }
static int is_first(const Player *p) { return p->shown.turn != p->read_turn || !p->shown.source; }

// Take the next picture out of the queue, and leave out those that it's too late for.
static void take_next(Player *p, double now) {
    int i = 0;
    while (i + 1 < p->frame_count && p->frame_at[i + 1] <= now) i++;
    ff.av_frame_free(&p->next.source);
    for (int k = 0; k < i; k++) ff.av_frame_free(&p->frames[k]);
    p->next.source = p->frames[i];
    p->next.at = p->frame_at[i];
    p->next.turn = p->read_turn;
    p->frame_count -= ++i;
    memmove(p->frames, p->frames + i, (size_t)p->frame_count * sizeof *p->frames);
    memmove(p->frame_at, p->frame_at + i, (size_t)p->frame_count * sizeof *p->frame_at);
}

// One that nobody sees: remember it in case its place comes back.
static void pass_by(Player *p) {
    swap(&p->shown.source, &p->next.source);
    ff.av_frame_free(&p->next.source);
    p->shown.turn = p->next.turn;
    p->old = 1;
}

// Locked. What there is to paint now, and how large. 0 for nothing yet.
static int choose(Player *p, int *w, int *h) {
    if (p->painted && p->next.turn != p->read_turn) p->painted = 0;
    if (p->shown.source && !p->again && fit(p, p->shown.source, w, h)) {
        const AVFrame *f = p->shown.picture;
        if (p->old || !f || f->width != *w || f->height != *h) { p->repainting = 1; return AGAIN; }
    }
    if (p->painted || !pictures_ready(p)) return 0;
    double now = player_clock(p);
    if (!p->room_w && !is_first(p) && p->frame_at[0] > now) return 0;
    take_next(p, now);
    sys_wake(&p->changed);
    if (fit(p, p->next.source, w, h)) { p->painting = 1; return NEXT; }
    pass_by(p);
    return 0;
}

static int room_for(AVFrame **to, int w, int h) {
    if (*to && (*to)->width == w && (*to)->height == h) return 1;
    ff.av_frame_free(to);
    if (!(*to = ff.av_frame_alloc())) return 0;
    (*to)->width = w;
    (*to)->height = h;
    (*to)->format = AV_PIX_FMT_RGBA;
    if (ff.av_frame_get_buffer(*to, 0) >= 0) return 1;
    ff.av_frame_free(to);
    return 0;
}

static int paint(Player *p, const AVFrame *from, int w, int h) {
    if (!p->sws) {
        if (!(p->sws = ff.sws_alloc_context())) return 0;
        p->sws->flags = SWS_BILINEAR;
        p->sws->threads = 2;    // At 1800x1012: 7 ms. One takes 9 ms; all of them 4 ms, but half again the CPU time.
    }
    return room_for(&p->spare, w, h) && ff.sws_scale_frame(p->sws, p->spare, from) >= 0;
}

// Locked. Hand over what was painted.
static void finish(Player *p, int job, int good) {
    p->painting = p->repainting = 0;
    if (job == AGAIN) { p->old = 0; p->again = good; if (good) swap(&p->spare, &p->other); return; }
    if (good) swap(&p->spare, &p->next.picture);
    p->painted = good;
}

void painter_run(void *arg) {
    Player *p = arg;
    sys_lock(&p->lock);
    while (!p->quit) {
        int w, h, job = choose(p, &w, &h);
        if (!job) { sys_wait(&p->changed, &p->lock, p->room_w ? 100 : 20); continue; }
        sys_unlock(&p->lock);
        // Neither of the two is touched by another thread as long as `painting` or `repainting` is set.
        int good = paint(p, job == NEXT ? p->next.source : p->shown.source, w, h);
        sys_lock(&p->lock);
        finish(p, job, good);
        if (!good) sys_wait(&p->changed, &p->lock, 100);
    }
    sys_unlock(&p->lock);
}

void player_room(Player *p, int w, int h) {
    sys_lock(&p->lock);
    int other = p->room_w != w || p->room_h != h;
    p->room_w = w;
    p->room_h = h;
    sys_unlock(&p->lock);
    if (other) sys_wake(&p->changed);
}

// Take the newest picture whose time has come. True when it hasn't been drawn yet.
int player_fresh(Player *p) {
    sys_lock(&p->lock);
    int due = p->painted && p->next.turn == p->read_turn && (is_first(p) || p->next.at <= player_clock(p));
    int again = p->again && !p->repainting;
    if (again) { swap(&p->shown.picture, &p->other); p->again = 0; }
    if (due && !p->repainting) {
        swap(&p->shown.source, &p->next.source);
        swap(&p->shown.picture, &p->next.picture);
        p->shown.turn = p->next.turn;
        p->painted = p->old = 0;
        again = 1;
    }
    sys_unlock(&p->lock);
    if (again) { p->drawn = 0; sys_wake(&p->changed); }
    return p->shown.picture && !p->drawn;
}

int player_size(const Player *p, unsigned *out) {
    const AVFrame *f = p->shown.picture;
    if (!f) return 0;
    out[0] = (unsigned)f->width;
    out[1] = (unsigned)f->height;
    return 1;
}

// Write the newest picture to `out` as RGBA. w by h is what player_size says.
int player_picture(Player *p, unsigned char *out, int w, int h) {
    const AVFrame *f = p->shown.picture;
    if (!f || f->width != w || f->height != h) return -1;
    const unsigned char *from = f->data[0];
    size_t line = (size_t)w * 4, step = (size_t)f->linesize[0];
    if (step == line) memcpy(out, from, line * (size_t)h);
    else for (int y = 0; y < h; y++) memcpy(out + (size_t)y * line, from + (size_t)y * step, line);
    p->drawn = 1;
    return 1;
}
