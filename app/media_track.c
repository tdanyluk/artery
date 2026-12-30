// The decoders: packets in, pictures or sound out.
#include <stdlib.h>
#include "media_player.h"

enum { QUIT, FLUSH, END, PACKET };

void track_drop(Track *t) {
    while (t->first) {
        Packet *k = t->first;
        t->first = k->next;
        ff.av_packet_free(&k->data);
        free(k);
    }
    t->last = NULL;
    t->bytes = 0;
}

void frames_drop(Player *p) {
    while (p->frame_count) ff.av_frame_free(&p->frames[--p->frame_count]);
}

static int take(Track *t, AVPacket **to) {
    Player *p = t->player;
    int what;
    sys_lock(&p->lock);
    for (;; sys_wait(&p->changed, &p->lock, 100)) {
        if (p->quit) { what = QUIT; break; }
        if (t->turn != p->read_turn) { t->turn = p->read_turn; what = FLUSH; break; }
        if (t->first) { what = PACKET; break; }
        if (p->all_read && !t->done) { what = END; break; }
    }
    if (what == PACKET) {
        Packet *k = t->first;
        t->first = k->next;
        if (!t->first) t->last = NULL;
        t->bytes -= k->data->size;
        *to = k->data;
        free(k);
    }
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
    return what;
}

static int stale(const Track *t) { return t->player->quit || t->turn != t->player->read_turn; }

static double moment(const Track *t, const AVFrame *f, double unknown) {
    if (f->best_effort_timestamp == AV_NOPTS_VALUE) return unknown;
    return (double)f->best_effort_timestamp * av_q2d(t->stream->time_base) - t->player->begin;
}

static void push_picture(Track *t, AVFrame *f) {
    Player *p = t->player;
    double at = moment(t, f, t->next);
    double length = (double)f->duration * av_q2d(t->stream->time_base);
    // After a change of quality some pictures come a second time.
    if (p->feeding && p->reached && at < t->next - 0.01) { ff.av_frame_free(&f); return; }
    t->next = at + (length > 0 ? length : 0.04);
    sys_lock(&p->lock);
    while (p->frame_count == FRAMES && !stale(t)) sys_wait(&p->changed, &p->lock, 100);
    if (stale(t)) { sys_unlock(&p->lock); ff.av_frame_free(&f); return; }
    // On the way to a place that was sought only the newest picture counts.
    if (!p->reached) frames_drop(p);
    if (t->next > p->target) p->reached = 1;
    p->frame_at[p->frame_count] = at;
    p->frames[p->frame_count++] = f;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

static int new_converter(Player *p, const AVFrame *f) {
    AVChannelLayout stereo;
    ff.av_channel_layout_default(&stereo, SOUND_CHANNELS);
    ff.swr_free(&p->swr);
    int e = ff.swr_alloc_set_opts2(&p->swr, &stereo, AV_SAMPLE_FMT_FLT, SOUND_RATE, &f->ch_layout, f->format, f->sample_rate, 0, NULL);
    if (e >= 0) e = ff.swr_init(p->swr);
    if (e < 0) { ff.swr_free(&p->swr); return 0; }
    p->heard->sample_rate = f->sample_rate;
    p->heard->format = f->format;
    p->heard->ch_layout.nb_channels = f->ch_layout.nb_channels;
    return 1;
}

// Every format becomes 48000 stereo frames a second. Files may change theirs on the way.
static int convert(Player *p, const AVFrame *f) {
    AVFrame *h = p->heard;
    int same = h->sample_rate == f->sample_rate && h->format == f->format && h->ch_layout.nb_channels == f->ch_layout.nb_channels;
    if (!(p->swr && same) && !new_converter(p, f)) return 0;
    int room = (int)((int64_t)f->nb_samples * SOUND_RATE / f->sample_rate) + 1024;
    if (room > p->samples_room) {
        float *more = realloc(p->samples, (size_t)room * SOUND_CHANNELS * sizeof *more);
        if (!more) return 0;
        p->samples = more;
        p->samples_room = room;
    }
    uint8_t *to = (uint8_t *)p->samples;
    return ff.swr_convert(p->swr, &to, p->samples_room, (const uint8_t *const *)f->extended_data, f->nb_samples);
}

static void push_sound(Track *t, AVFrame *f) {
    Player *p = t->player;
    double late = p->swr ? (double)ff.swr_get_delay(p->swr, SOUND_RATE) / SOUND_RATE : 0;
    int n = f->sample_rate > 0 ? convert(p, f) : 0;
    const float *from = p->samples;
    sys_lock(&p->lock);
    double at = moment(t, f, p->queue.end + late) - late;
    while (n > 0 && !stale(t)) {
        int k = queue_write(&p->queue, from, n, at);
        from += (size_t)k * SOUND_CHANNELS;
        at += (double)k / SOUND_RATE;
        n -= k;
        if (n > 0) sys_wait(&p->changed, &p->lock, 100);
    }
    sys_unlock(&p->lock);
    ff.av_frame_free(&f);
}

static void receive_all(Track *t, int video) {
    for (;;) {
        AVFrame *f = ff.av_frame_alloc();
        if (!f) return;
        if (ff.avcodec_receive_frame(t->codec, f) < 0) { ff.av_frame_free(&f); return; }
        if (video) push_picture(t, f); else push_sound(t, f);
    }
}

// Behind by a lot: leave out the pictures that no other one needs.
static void hurry(Track *t) {
    Player *p = t->player;
    sys_lock(&p->lock);
    int late = p->running && p->reached && t->next < player_clock(p) - 0.2;
    sys_unlock(&p->lock);
    t->codec->skip_frame = late ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
}

static void finish(Track *t) {
    Player *p = t->player;
    sys_lock(&p->lock);
    if (!stale(t)) t->done = 1;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

void track_run(void *arg) {
    Track *t = arg;
    int what, video = t == &t->player->video;
    for (AVPacket *k = NULL; (what = take(t, &k)) != QUIT; ff.av_packet_free(&k)) {
        if (what == FLUSH) { ff.avcodec_flush_buffers(t->codec); if (!video) ff.swr_free(&t->player->swr); continue; }
        if (video) hurry(t);
        ff.avcodec_send_packet(t->codec, k);    // NULL at the end: hand out what is still inside
        receive_all(t, video);
        if (what == END) finish(t);
    }
}
