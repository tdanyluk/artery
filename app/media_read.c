// The reader: opens the file, fills the tracks with packets, and seeks.
#include <stdlib.h>
#include "media_player.h"
#include "media_source.h"

#define AHEAD 15.0              // Seconds to read ahead
#define FED_AHEAD 2.0           // The same when the page hands the media over: what waits here can't be replaced any more
#define VIDEO_THREADS 3
#define MOST (16 << 20)         // Bytes to read ahead
#define MOST_BADLY_MIXED (64 << 20)

// FFmpeg reads hundreds of formats. Any page can send any of them, so only what the web uses gets that far.
#define FORMATS "mov,matroska,webm,ogg,mp3,aac,flac,wav,hls,mpegts"
#define CODECS "h264,hevc,vp8,vp9,av1,libdav1d,theora,aac,mp3,mp3float,opus,libopus,vorbis,flac,pcm_u8,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s32le,pcm_f32le,pcm_alaw,pcm_mulaw"

static int io_open(AVFormatContext *f, AVIOContext **io, const char *url, int flags, AVDictionary **options) {
    if (flags & AVIO_FLAG_WRITE) return AVERROR(EACCES);
    return source_io_open(io, url, options, &((Player *)f->opaque)->who);
}
static int io_close(AVFormatContext *f, AVIOContext *io) { (void)f; source_io_close(&io); return 0; }
static int should_stop(void *p) { return ((Player *)p)->quit; }

static int open_format(Player *p) {
    AVDictionary *options = NULL;
    int e = source_io_open(&p->io, p->url, NULL, &p->who);
    if (e < 0) return e;
    if (!(p->format = ff.avformat_alloc_context())) return AVERROR(ENOMEM);
    p->format->pb = p->io;
    p->format->opaque = p;
    p->format->io_open = io_open;
    p->format->io_close2 = io_close;
    p->format->interrupt_callback = (AVIOInterruptCB){ should_stop, p };
    ff.av_dict_set(&options, "format_whitelist", FORMATS, 0);
    ff.av_dict_set(&options, "codec_whitelist", CODECS, 0);
    // HLS would otherwise go around io_open to use a connection again.
    ff.av_dict_set(&options, "http_persistent", "0", 0);
    ff.av_dict_set(&options, "http_multiple", "0", 0);
    e = ff.avformat_open_input(&p->format, p->url, NULL, &options);
    ff.av_dict_free(&options);
    return e < 0 ? e : ff.avformat_find_stream_info(p->format, NULL);
}

static int open_codec(Track *t, AVStream *s, const AVCodec *codec) {
    AVCodecContext *c = ff.avcodec_alloc_context3(codec);
    if (!c) return 0;
    AVDictionary *options = NULL;
    ff.av_dict_set(&options, "codec_whitelist", CODECS, 0);
    // Each thread holds pictures of its own: one for every core took 600 MB for GitHub's two videos.
    c->thread_count = s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO ? VIDEO_THREADS : 1;
    c->pkt_timebase = s->time_base;
    int e = ff.avcodec_parameters_to_context(c, s->codecpar);
    if (e >= 0) e = ff.avcodec_open2(c, codec, &options);
    ff.av_dict_free(&options);
    if (e < 0) { ff.avcodec_free_context(&c); return 0; }
    t->stream = s;
    t->codec = c;
    return 1;
}

static int open_track(Player *p, Track *t, enum AVMediaType type) {
    const AVCodec *codec = NULL;
    int i = ff.av_find_best_stream(p->format, type, -1, -1, &codec, 0);
    if (i < 0 || !codec) return 0;
    AVStream *s = p->format->streams[i];
    // A song's cover isn't a video.
    return !(s->disposition & AV_DISPOSITION_ATTACHED_PIC) && open_codec(t, s, codec);
}

static int open_feeds(Player *p) {
    if (!feed_wait(p)) return 0;
    Track *all[2] = { &p->video, &p->sound };
    int good = 0;
    for (int i = 0; i < 2; i++) {
        const AVCodec *codec = all[i]->stream ? ff.avcodec_find_decoder(all[i]->stream->codecpar->codec_id) : NULL;
        if (codec && open_codec(all[i], all[i]->stream, codec)) good = 1;
    }
    return good;
}

static int open_media(Player *p) {
    if (p->feeding) return open_feeds(p);
    int e = open_format(p);
    if (e < 0) return 0;
    int video = open_track(p, &p->video, AVMEDIA_TYPE_VIDEO), sound = open_track(p, &p->sound, AVMEDIA_TYPE_AUDIO);
    if (!video && !sound) return 0;
    for (unsigned i = 0; i < p->format->nb_streams; i++) {
        AVStream *s = p->format->streams[i];
        if (s != p->video.stream && s != p->sound.stream) s->discard = AVDISCARD_ALL;
    }
    int64_t begin = p->format->start_time, d = p->format->duration;
    p->begin = begin == AV_NOPTS_VALUE ? 0 : (double)begin / AV_TIME_BASE;
    p->duration = d == AV_NOPTS_VALUE || d <= 0 ? -2 : (double)d / AV_TIME_BASE;
    return 1;
}

static int enough(const Player *p) {
    int64_t bytes = p->video.bytes + p->sound.bytes;
    if (bytes > MOST_BADLY_MIXED) return 1;
    if ((p->video.codec && !p->video.first) || (p->sound.codec && !p->sound.first)) return 0;
    return bytes > MOST || player_buffered(p) > player_clock(p) + (p->feeding ? FED_AHEAD : AHEAD);
}

static void seek(Player *p, int turn, double to) {
    int64_t at = (int64_t)((to + p->begin) * AV_TIME_BASE);
    int e = p->feeding ? 0 : ff.avformat_seek_file(p->format, -1, INT64_MIN, at, at, 0);
    if (e < 0) e = ff.avformat_seek_file(p->format, -1, INT64_MIN, at, INT64_MAX, 0);
    sys_lock(&p->lock);
    // What can't seek goes on where it is.
    if (e < 0) to = player_buffered(p);
    if (p->feeding) feed_seek(p, to);
    track_drop(&p->video);
    track_drop(&p->sound);
    frames_drop(p);
    queue_reset(&p->queue, to);
    p->video.next = p->video.end = p->sound.end = to;
    p->video.done = p->sound.done = p->reached = p->all_read = p->lost = 0;
    p->read_turn = turn;
    if (p->turn == turn) p->target = p->media = to;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

static Track *whose(Player *p, const AVPacket *k) {
    return p->video.stream && k->stream_index == p->video.stream->index ? &p->video
        : p->sound.stream && k->stream_index == p->sound.stream->index ? &p->sound : NULL;
}

static void queue_packet(Player *p, Track *t, AVPacket *from) {
    Packet *k = t ? calloc(1, sizeof *k) : NULL;
    if (!k || !(k->data = ff.av_packet_alloc())) { free(k); ff.av_packet_unref(from); return; }
    int64_t at = from->pts == AV_NOPTS_VALUE ? from->dts : from->pts;
    double end = at == AV_NOPTS_VALUE ? 0 : (double)(at + from->duration) * av_q2d(t->stream->time_base) - p->begin;
    ff.av_packet_move_ref(k->data, from);
    sys_lock(&p->lock);
    if (t->last) t->last->next = k; else t->first = k;
    t->last = k;
    t->bytes += k->data->size;
    if (end > t->end) t->end = end;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

// Wait until there is something to do. 0 to end, 1 to read, 2 to seek.
static int next_job(Player *p, int *turn, double *to) {
    sys_lock(&p->lock);
    while (!p->quit && p->read_turn == p->turn && (p->all_read || enough(p))) sys_wait(&p->changed, &p->lock, 100);
    int job = p->quit ? 0 : p->read_turn != p->turn ? 2 : 1;
    *turn = p->turn;
    *to = p->target;
    sys_unlock(&p->lock);
    return job;
}

static int next_packet(Player *p, AVPacket *packet, Track **t) {
    if (!p->feeding) {
        int e = ff.av_read_frame(p->format, packet);
        if (e >= 0) *t = whose(p, packet);
        return e;
    }
    int sound = 0;
    sys_lock(&p->lock);
    int e = feed_packet(p, packet, &sound);
    if (!e) sys_wait(&p->changed, &p->lock, 100);
    sys_unlock(&p->lock);
    *t = sound ? &p->sound : &p->video;
    return e ? e : AVERROR(EAGAIN);
}

static void read_all(Player *p, AVPacket *packet) {
    Track *t = NULL;
    int job, turn;
    double to;
    while ((job = next_job(p, &turn, &to))) {
        if (job == 2) { seek(p, turn, to); continue; }
        int e = next_packet(p, packet, &t);
        if (e >= 0) { queue_packet(p, t, packet); continue; }
        if (e == AVERROR(EAGAIN)) continue;
        sys_lock(&p->lock);
        p->all_read = 1;
        p->lost = e != AVERROR_EOF;
        sys_unlock(&p->lock);
        sys_wake(&p->changed);
    }
}

void reader_run(void *arg) {
    Player *p = arg;
    p->has_ffmpeg = ff_load();
    AVPacket *packet = p->has_ffmpeg ? ff.av_packet_alloc() : NULL;
    int good = packet && (p->heard = ff.av_frame_alloc()) && open_media(p);
    if (good && p->video.codec) good = sys_thread(track_run, &p->video, &p->video.thread);
    if (good && p->video.codec) good = sys_thread(painter_run, p, &p->painter);
    if (good && p->sound.codec) good = sys_thread(track_run, &p->sound, &p->sound.thread);
    sys_lock(&p->lock);
    p->opened = good;
    p->error = good ? 0 : 4;
    // Without a file there is nothing to do but wait for the end.
    while (!good && !p->quit) sys_wait(&p->changed, &p->lock, 1000);
    sys_unlock(&p->lock);
    if (good) read_all(p, packet);
    sys_wake(&p->changed);
    sys_join(p->video.thread);
    sys_join(p->sound.thread);
    sys_join(p->painter);
    if (packet) ff.av_packet_free(&packet);
    player_free(p);
}
