// The picture that belongs to this moment, in the size it is shown in.
#include <stdint.h>
#include <string.h>
#include "media_player.h"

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

// The newest picture in `p->picture`, w by h pixels large.
static int scale(Player *p, int w, int h) {
    if (p->drawn && p->picture && p->picture->width == w && p->picture->height == h) return 1;
    if (!p->sws) {
        if (!(p->sws = ff.sws_alloc_context())) return 0;
        p->sws->flags = SWS_BILINEAR;
        p->sws->threads = 2;    // At 1800x1012: 7 ms. One takes 9 ms; all of them 4 ms, but half again the CPU time.
    }
    if (!p->picture || p->picture->width != w || p->picture->height != h) {
        ff.av_frame_free(&p->picture);
        if (!(p->picture = ff.av_frame_alloc())) return 0;
        p->picture->width = w;
        p->picture->height = h;
        p->picture->format = AV_PIX_FMT_RGBA;
        if (ff.av_frame_get_buffer(p->picture, 0) < 0) { ff.av_frame_free(&p->picture); return 0; }
    }
    return p->drawn = ff.sws_scale_frame(p->sws, p->picture, p->shown) >= 0;
}

// Write the newest picture to `out` as RGBA, stretched to w by h pixels.
int player_picture(Player *p, unsigned char *out, int w, int h) {
    if (!p->shown || !scale(p, w, h)) return -1;
    const unsigned char *from = p->picture->data[0];
    size_t line = (size_t)w * 4, step = (size_t)p->picture->linesize[0];
    if (step == line) memcpy(out, from, line * (size_t)h);
    else for (int y = 0; y < h; y++) memcpy(out + (size_t)y * line, from + (size_t)y * step, line);
    return 1;
}
