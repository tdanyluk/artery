// The painter: makes RGBA of the decoded pictures, in the size they are shown in and a moment before their time. It paints
// into memory that the window reads (media_canvas.h), so a picture is never copied on its way.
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

// Locked. A place to paint a picture of that size. The window is asked for memory when there is none so large (media_desk.c).
static int have_place(Player *p, int w, int h) {
    p->want = canvas_fits(p->canvas, w, h) ? 0 : row_bytes((unsigned)w) * (size_t)h;
    return !p->want && (p->spare = canvas_frame(p->canvas, w, h));
}

// Locked. What there is to paint now. 0 for nothing yet.
static int choose(Player *p) {
    int w, h;
    p->want = 0;
    if (p->painted && p->next.turn != p->read_turn) p->painted = 0;
    if (p->shown.source && !p->again && fit(p, p->shown.source, &w, &h)) {
        const AVFrame *f = p->shown.picture;
        if ((p->old || !f || f->width != w || f->height != h) && have_place(p, w, h)) { p->repainting = 1; return AGAIN; }
    }
    if (p->painted || !pictures_ready(p)) return 0;
    double now = player_clock(p);
    if (!p->room_w && !is_first(p) && p->frame_at[0] > now) return 0;
    // It stays where it is until there is a place for it.
    if (p->canvas && !canvas_free(p->canvas)) return 0;
    take_next(p, now);
    sys_wake(&p->changed);
    if (fit(p, p->next.source, &w, &h) && have_place(p, w, h)) { p->painting = 1; return NEXT; }
    pass_by(p);
    return 0;
}

static int paint(Player *p, const AVFrame *from) {
    if (!p->sws) {
        if (!(p->sws = ff.sws_alloc_context())) return 0;
        p->sws->flags = SWS_BILINEAR;
        p->sws->threads = 2;    // At 1800x1012: 7 ms. One takes 9 ms; all of them 4 ms, but half again the CPU time.
    }
    const uint8_t *at = p->spare->data[0];
    return ff.sws_scale_frame(p->sws, p->spare, from) >= 0 && p->spare->data[0] == at;
}

// Locked. Hand over what was painted. What it replaces leaves its place.
static void finish(Player *p, int job, int good) {
    p->painting = p->repainting = 0;
    if (job == AGAIN) { p->old = 0; p->again = good; if (good) swap(&p->spare, &p->other); }
    else { if (good) swap(&p->spare, &p->next.picture); p->painted = good; }
    ff.av_frame_free(&p->spare);
}

void painter_run(void *arg) {
    Player *p = arg;
    sys_lock(&p->lock);
    while (!p->quit) {
        size_t wanted = p->want;
        int job = choose(p);
        if (!job) {
            if (p->want != wanted) desk_wake();
            sys_wait(&p->changed, &p->lock, p->room_w ? 100 : 20);
            continue;
        }
        sys_unlock(&p->lock);
        // Neither of the two is touched by another thread as long as `painting` or `repainting` is set.
        int good = paint(p, job == NEXT ? p->next.source : p->shown.source);
        sys_lock(&p->lock);
        finish(p, job, good);
        desk_wake();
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

// The newest picture whose time has come. True when the window hasn't got it yet.
int player_fresh(Player *p, Note *out) {
    sys_lock(&p->lock);
    int due = p->painted && p->next.turn == p->read_turn && (is_first(p) || p->next.at <= player_clock(p));
    int again = p->again && !p->repainting;
    if (again) { swap(&p->shown.picture, &p->other); ff.av_frame_free(&p->other); p->again = 0; }
    if (due && !p->repainting) {
        swap(&p->shown.source, &p->next.source);
        swap(&p->shown.picture, &p->next.picture);
        ff.av_frame_free(&p->next.picture);
        p->shown.turn = p->next.turn;
        p->painted = p->old = 0;
        again = 1;
    }
    if (again && p->shown.picture) canvas_lend(p->shown.picture, out);
    sys_unlock(&p->lock);
    if (again) sys_wake(&p->changed);
    return again && p->shown.picture;
}

// Seconds until the next one's time comes, or a large number.
double player_next(Player *p) {
    sys_lock(&p->lock);
    double left = p->painted && p->running ? (p->next.at - player_clock(p)) / p->rate : 1e9;
    sys_unlock(&p->lock);
    return left;
}

void player_canvas(Player *p, const Note *block) {
    Canvas *c = canvas_open(block), *old;
    sys_lock(&p->lock);
    old = p->canvas;
    if (c) p->canvas = c;
    sys_unlock(&p->lock);
    if (c) canvas_leave(old);
    sys_wake(&p->changed);
}

void player_give_back(Player *p, unsigned number, unsigned place) {
    sys_lock(&p->lock);
    canvas_back(p->canvas, number, place);
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}
