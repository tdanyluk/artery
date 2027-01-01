#include <stdatomic.h>
#include <stdlib.h>
#include "media_box.h"
#include "media_canvas.h"

struct Canvas {
    unsigned char *at;
    size_t size, each;
    unsigned number;
    atomic_int users;           // Frames, and the player's own use
    atomic_int taken[PICTURES], lent[PICTURES];
};

Canvas *canvas_open(const Note *block) {
    Canvas *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->size = (size_t)block->bytes;
    c->each = c->size / PICTURES;
    c->number = block->a;
    c->users = 1;
    if ((c->at = block_open(block->handle, c->size))) return c;
    free(c);
    return NULL;
}

void canvas_leave(Canvas *c) {
    if (!c || atomic_fetch_sub(&c->users, 1) > 1) return;
    block_close(c->at, c->size);
    free(c);
}

static void leave_place(void *canvas, uint8_t *data) {
    Canvas *c = canvas;
    c->taken[(size_t)(data - c->at) / c->each] = 0;
    canvas_leave(c);
}

static int free_place(const Canvas *c) {
    for (int i = 0; i < PICTURES; i++) if (!c->taken[i] && !c->lent[i]) return i;
    return -1;
}

int canvas_free(const Canvas *c) { return free_place(c) >= 0; }
int canvas_fits(const Canvas *c, int w, int h) { return c && row_bytes((unsigned)w) * (size_t)h <= c->each; }

AVFrame *canvas_frame(Canvas *c, int w, int h) {
    int i = canvas_fits(c, w, h) ? free_place(c) : -1;
    AVFrame *f = i >= 0 ? ff.av_frame_alloc() : NULL;
    if (!f) return NULL;
    uint8_t *at = c->at + c->each * (size_t)i;
    if (!(f->buf[0] = ff.av_buffer_create(at, c->each, leave_place, c, 0))) { ff.av_frame_free(&f); return NULL; }
    c->users++;
    c->taken[i] = 1;
    f->data[0] = at;
    f->linesize[0] = (int)row_bytes((unsigned)w);
    f->width = w;
    f->height = h;
    f->format = AV_PIX_FMT_RGBA;
    f->opaque = c;
    return f;
}

void canvas_lend(const AVFrame *f, Note *picture) {
    Canvas *c = f->opaque;
    unsigned place = (unsigned)((size_t)(f->data[0] - c->at) / c->each);
    c->lent[place] = 1;
    picture->a = c->number;
    picture->b = place;
    picture->c = (uint32_t)f->width;
    picture->d = (uint32_t)f->height;
}

void canvas_back(Canvas *c, unsigned number, unsigned place) { if (c && c->number == number && place < PICTURES) c->lent[place] = 0; }
