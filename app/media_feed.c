#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "media_player.h"

#define BUFFER 32768
// What the page's script keeps to by itself is less. A page that gets around it must not fill the memory.
#define MOST_BYTES ((size_t)512 << 20)

typedef struct Chunk { struct Chunk *next; size_t n, used; unsigned ticket; int fresh; double offset; unsigned char data[]; } Chunk;

struct Feed {
    Player *player;
    void *thread;
    Chunk *first, *last;
    AVFormatContext *format, *named;    // `named`: the first one, whose streams the player's tracks go by
    double offset;
    unsigned ticket, told;  // The newest that was done, and the newest the window knows of
    int has[2];             // It has pictures, sound
    int known, broken;
    size_t queued;          // Bytes in the chunks
};

static Feed *feed_of(Player *p, unsigned number) { return number < FEEDS ? p->feeds[number] : NULL; }
static Track *track_of(Player *p, int sound) { return sound ? &p->sound : &p->video; }

static void used_up(Feed *f) {
    Chunk *c = f->first;
    if (c->ticket) f->ticket = c->ticket;
    f->first = c->next;
    if (!f->first) f->last = NULL;
    f->queued -= c->n;
    free(c);
}

// The demuxer asks for more. A chunk is only done when it comes back for the next one: by then its packets are stored.
static int feed_read(void *arg, uint8_t *to, int n) {
    Feed *f = arg;
    Player *p = f->player;
    int got = 0;
    sys_lock(&p->lock);
    while (!p->quit && !got) {
        Chunk *c = f->first;
        if (c && c->used == c->n) { used_up(f); continue; }
        if (!c) { sys_wait(&p->changed, &p->lock, 100); continue; }
        if (c->fresh) break;
        got = (int)(c->n - c->used < (size_t)n ? c->n - c->used : (size_t)n);
        memcpy(to, c->data + c->used, got);
        c->used += got;
        f->offset = c->offset;
    }
    sys_unlock(&p->lock);
    return got ? got : AVERROR_EOF;
}

// Wait for a file's head; what comes without one is thrown away. Returns the format's name, or NULL at the end.
static const char *feed_head(Feed *f) {
    Player *p = f->player;
    const char *name = NULL;
    sys_lock(&p->lock);
    while (!p->quit && !name) {
        Chunk *c = f->first;
        if (!c) { sys_wait(&p->changed, &p->lock, 100); continue; }
        if (!c->fresh) { used_up(f); continue; }
        c->fresh = 0;
        name = c->n > 3 && !memcmp(c->data, "\x1A\x45\xDF\xA3", 4) ? "matroska" : "mov";
    }
    sys_unlock(&p->lock);
    return name;
}

static int feed_open(Feed *f, const char *name) {
    unsigned char *buffer = ff.av_malloc(BUFFER);
    AVIOContext *io = buffer ? ff.avio_alloc_context(buffer, BUFFER, 0, f, feed_read, NULL, NULL) : NULL;
    AVFormatContext *c = io ? ff.avformat_alloc_context() : NULL;
    if (!c) { if (io) { ff.av_freep(&io->buffer); ff.avio_context_free(&io); } else ff.av_free(buffer); return 0; }
    c->pb = io;
    c->flags |= AVFMT_FLAG_CUSTOM_IO;
    // On an error it frees the context, but not our reader.
    if (ff.avformat_open_input(&c, "", ff.av_find_input_format(name), NULL) < 0) { ff.av_freep(&io->buffer); ff.avio_context_free(&io); return 0; }
    f->format = c;
    return 1;
}

static void feed_close(AVFormatContext **c) {
    if (!*c) return;
    AVIOContext *io = (*c)->pb;
    ff.avformat_close_input(c);
    ff.av_freep(&io->buffer);
    ff.avio_context_free(&io);
}

static int kind_of(const AVStream *s) { return s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO ? 0 : s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO ? 1 : -1; }

// Tell the player what there is. Later heads may only change the size and quality, not the codec.
static int feed_name(Feed *f) {
    Player *p = f->player;
    int good = 1;
    sys_lock(&p->lock);
    for (unsigned i = 0; i < f->format->nb_streams; i++) {
        AVStream *s = f->format->streams[i];
        int sound = kind_of(s);
        if (sound < 0) continue;
        Track *t = track_of(p, sound);
        if (!t->stream) { t->stream = s; f->named = f->format; }
        if (t->stream->codecpar->codec_id != s->codecpar->codec_id) good = 0;
        f->has[sound] = 1;
    }
    f->known = 1;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
    return good;
}

// A decoder has to learn of a new quality with the first picture of it, and again after every jump.
static void add_head(AVPacket *k, const AVCodecParameters *c) {
    if (c->codec_type != AVMEDIA_TYPE_VIDEO || !(k->flags & AV_PKT_FLAG_KEY) || c->extradata_size <= 0) return;
    uint8_t *to = ff.av_packet_new_side_data(k, AV_PKT_DATA_NEW_EXTRADATA, c->extradata_size);
    if (to) memcpy(to, c->extradata, c->extradata_size);
}

static void feed_keep(Feed *f, AVPacket *from) {
    Player *p = f->player;
    const AVStream *s = f->format->streams[from->stream_index];
    int sound = kind_of(s);
    Kept *k = sound < 0 || from->pts == AV_NOPTS_VALUE ? NULL : calloc(1, sizeof *k);
    if (!k || !(k->data = ff.av_packet_alloc())) { free(k); ff.av_packet_unref(from); return; }
    add_head(from, s->codecpar);
    double unit = av_q2d(s->time_base), length = from->duration > 0 ? from->duration * unit : sound ? 0.02 : 0.04;
    k->at = from->pts * unit + f->offset;
    k->order = (from->dts == AV_NOPTS_VALUE ? from->pts : from->dts) * unit + f->offset;
    k->end = k->at + length;
    k->key = sound || from->flags & AV_PKT_FLAG_KEY;
    ff.av_packet_move_ref(k->data, from);
    sys_lock(&p->lock);
    double to = 1 / av_q2d(track_of(p, sound)->stream->time_base);
    k->data->pts = llround(k->at * to);
    k->data->dts = llround(k->order * to);
    k->data->duration = llround(length * to);
    store_put(&p->stores[sound], k);
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

static void feed_run(void *arg) {
    Feed *f = arg;
    AVPacket *packet = ff_load() ? ff.av_packet_alloc() : NULL;
    const char *name;
    while (packet && (name = feed_head(f))) {
        int good = feed_open(f, name) && feed_name(f);
        while (good && ff.av_read_frame(f->format, packet) >= 0) feed_keep(f, packet);
        if (f->format != f->named) feed_close(&f->format);
        f->format = NULL;
        sys_lock(&f->player->lock);
        // Its end is where the next head begins. Everything else is a fault.
        if (!f->player->quit && !(f->first && f->first->fresh)) f->broken = 1;
        sys_unlock(&f->player->lock);
    }
    if (packet) ff.av_packet_free(&packet);
}

int feed_add(Player *p, unsigned number) {
    if (number >= FEEDS || p->feeds[number]) return -1;
    Feed *f = calloc(1, sizeof *f);
    if (!f) return -1;
    f->player = p;
    sys_lock(&p->lock);
    p->feeds[number] = f;
    sys_unlock(&p->lock);
    return sys_thread(feed_run, f, &f->thread) ? 0 : -1;
}

int feed_give(Player *p, unsigned number, unsigned ticket, int fresh, double offset, const unsigned char *data, size_t n) {
    Feed *f = feed_of(p, number);
    Chunk *c = f ? malloc(sizeof *c + n) : NULL;
    if (!c) return -1;
    *c = (Chunk){ NULL, n, 0, ticket, fresh, offset };
    memcpy(c->data, data, n);
    sys_lock(&p->lock);
    size_t held = p->stores[0].bytes + p->stores[1].bytes;
    for (int i = 0; i < FEEDS; i++) if (p->feeds[i]) held += p->feeds[i]->queued;
    if (n > MOST_BYTES || held > MOST_BYTES - n) { sys_unlock(&p->lock); free(c); return -1; }
    f->queued += n;
    if (f->last) f->last->next = c; else f->first = c;
    f->last = c;
    p->fed_all = 0;
    int again = p->all_read;
    double at = player_clock(p);
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
    if (again) player_seek(p, at);      // The decoders thought that was the end
    return 0;
}

int feed_cut(Player *p, unsigned number, unsigned ticket, double from, double to) {
    Feed *f = feed_of(p, number);
    if (!f) return -1;
    sys_lock(&p->lock);
    for (int i = 0; i < 2; i++) if (f->has[i]) store_cut(&p->stores[i], from, to);
    f->ticket = ticket;
    sys_unlock(&p->lock);
    return 0;
}

void feed_end(Player *p) {
    sys_lock(&p->lock);
    p->fed_all = 1;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

int feed_news(Player *p) {
    int found = -1;
    sys_lock(&p->lock);
    for (int i = 0; i < FEEDS && found < 0; i++) {
        Feed *f = p->feeds[i];
        if (f && f->told != f->ticket) { f->told = f->ticket; found = i; }
    }
    sys_unlock(&p->lock);
    return found;
}

// Where both have something.
static int common(const double *a, int na, const double *b, int nb, double *out, int most) {
    int n = 0;
    for (int i = 0, j = 0; i < na && j < nb && n < most;) {
        double from = fmax(a[i * 2], b[j * 2]), to = fmin(a[i * 2 + 1], b[j * 2 + 1]);
        if (from < to) { out[n * 2] = from; out[n * 2 + 1] = to; n++; }
        if (a[i * 2 + 1] < b[j * 2 + 1]) i++; else j++;
    }
    return n;
}

int feed_look(Player *p, unsigned number, double *out, int n) {
    Feed *f = feed_of(p, number);
    if (!f || n < 5) return -1;
    double all[2][32];
    int count[2] = { 0, 0 }, most = (n - 3) / 2 < 16 ? (n - 3) / 2 : 16, pairs;
    sys_lock(&p->lock);
    out[0] = f->ticket;
    out[1] = (double)(f->has[0] * p->stores[0].bytes + f->has[1] * p->stores[1].bytes);
    out[2] = f->broken;
    for (int i = 0; i < 2; i++) if (f->has[i]) count[i] = store_ranges(&p->stores[i], all[i], most);
    sys_unlock(&p->lock);
    if (f->has[0] && f->has[1]) return common(all[0], count[0], all[1], count[1], out + 3, most);
    pairs = f->has[1] ? 1 : 0;
    memcpy(out + 3, all[pairs], (size_t)count[pairs] * 2 * sizeof *out);
    return count[pairs];
}

int feed_wait(Player *p) {
    int ready = 0;
    sys_lock(&p->lock);
    while (!p->quit && !ready) {
        int all = 0, known = 0;
        for (int i = 0; i < FEEDS; i++) if (p->feeds[i]) { all++; known += p->feeds[i]->known; }
        ready = all && known == all && (p->video.stream || p->sound.stream);
        if (!ready) sys_wait(&p->changed, &p->lock, 100);
    }
    ready = !p->quit;
    sys_unlock(&p->lock);
    return ready;
}

int feed_packet(Player *p, AVPacket *to, int *sound) {
    Kept *next[2] = { NULL, NULL };
    for (int i = 0; i < 2; i++) if (track_of(p, i)->codec) next[i] = store_next(&p->stores[i], i);
    if (!next[0] && !next[1]) return p->fed_all ? AVERROR_EOF : 0;
    *sound = !next[0] || (next[1] && next[1]->order < next[0]->order);
    if (ff.av_packet_ref(to, next[*sound]->data) < 0) return AVERROR_EOF;
    store_gave(&p->stores[*sound], next[*sound]);
    return 1;
}

void feed_seek(Player *p, double to) { for (int i = 0; i < 2; i++) store_seek(&p->stores[i], to); }

// The player is over, and its decoders are. Each thread may look at what another feed named, so all of them end first.
void feed_free(Player *p) {
    for (int i = 0; i < FEEDS; i++) if (p->feeds[i]) sys_join(p->feeds[i]->thread);
    for (int i = 0; i < FEEDS; i++) {
        Feed *f = p->feeds[i];
        if (!f) continue;
        while (f->first) used_up(f);
        feed_close(&f->named);
        free(f);
    }
    if (p->has_ffmpeg) for (int i = 0; i < 2; i++) store_cut(&p->stores[i], -1e9, 1e18);
}
