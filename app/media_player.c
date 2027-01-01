// A player's life, its clock, and what is known about its supplies.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "media_player.h"
#include "media_source.h"

double player_clock(const Player *p) {
    double at = p->media;
    if (p->running && !p->held) at = fmax(p->least, at + (sys_now() - p->wall) * p->rate);
    if (p->duration > 0 && at > p->duration) at = p->duration;
    return at > 0 ? at : 0;
}

// The system wants sound. What it gets is the sound that sets the clock.
static void pull(void *arg, float *out, int frames, double delay) {
    Player *p = arg;
    sys_lock(&p->lock);
    double from = queue_start(&p->queue) - p->queue.hop_left * p->rate / SOUND_RATE;
    int got = p->running ? queue_read(&p->queue, out, frames, p->rate, p->sound.done) : 0;
    if (got) p->media = from;
    if (got || p->held) p->wall = sys_now() + delay;
    if (p->running) p->held = 0;
    float gain = p->gain;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
    for (int i = 0; i < got * SOUND_CHANNELS; i++) out[i] *= gain;
    memset(out + (size_t)got * SOUND_CHANNELS, 0, (size_t)(frames - got) * SOUND_CHANNELS * sizeof *out);
}

void player_run(Player *p, int on) {
    sys_lock(&p->lock);
    p->media = p->least = player_clock(p);
    p->wall = sys_now();
    p->running = on;
    p->held = on && p->sound.codec;
    sys_unlock(&p->lock);
    if (on && p->sound.codec && !p->out && !(p->out = sys_sound_start(pull, p))) {
        sys_lock(&p->lock);
        p->held = 0;
        p->wall = sys_now();
        sys_unlock(&p->lock);
    }
    // While it only waits for data the sound stays open. A pause closes it, so that the PC may go to sleep.
    if (!on && !p->playing) { sys_sound_stop(p->out); p->out = NULL; }
}

void player_seek(Player *p, double to) {
    sys_lock(&p->lock);
    p->turn++;
    p->target = p->media = to > 0 ? to : 0;
    p->running = 0;
    p->reached = 0;
    sys_unlock(&p->lock);
    sys_wake(&p->changed);
}

// One track may be shorter than the other: with this much of the other nothing more is waited for.
// Media in pieces may always go on.
static int far_ahead(const Player *p) { return !p->feeding && fmax(p->video.end, p->sound.end) > player_clock(p) + 10; }
static int empty(const Track *t) { return t->codec && !t->done && !t->first; }

int player_full(const Player *p) {
    if (!p->opened || p->read_turn != p->turn) return 0;
    int sound = !p->sound.codec || p->sound.done || p->queue.count >= SOUND_RATE / 5;
    int video = !p->video.codec || p->video.done || p->reached;
    // After a break wait for a second of supplies, or it would stop again at once.
    double ahead = player_buffered(p) - player_clock(p);
    return p->all_read || far_ahead(p) ? video && (sound || empty(&p->sound)) : sound && video && ahead > 1;
}

static int no_picture(const Player *p) { return !p->frame_count && !p->painting && !p->painted; }

int player_starved(const Player *p) {
    if (p->all_read || far_ahead(p)) return 0;
    return (empty(&p->sound) && p->queue.count < SOUND_RATE / 50) || (empty(&p->video) && no_picture(p));
}

int player_finished(const Player *p) {
    if (!p->all_read || p->read_turn != p->turn) return 0;
    int video = !p->video.codec || (p->video.done && no_picture(p));
    int sound = !p->sound.codec || (p->sound.done && p->queue.count < HOP);
    return video && sound && player_clock(p) >= player_buffered(p) - 0.05;
}

double player_buffered(const Player *p) {
    double v = p->video.end, s = p->sound.end;
    double end = !p->video.codec ? s : !p->sound.codec ? v : p->all_read ? fmax(v, s) : fmin(v, s);
    return p->duration > 0 && end > p->duration ? p->duration : end;
}

static void free_ffmpeg(Player *p) {
    track_drop(&p->video);
    track_drop(&p->sound);
    frames_drop(p);
    ff.avcodec_free_context(&p->video.codec);
    ff.avcodec_free_context(&p->sound.codec);
    ff.avformat_close_input(&p->format);
    source_io_close(&p->io);
    ff.swr_free(&p->swr);
    ff.sws_free_context(&p->sws);
    ff.av_frame_free(&p->heard);
    AVFrame **all[] = { &p->shown.source, &p->shown.picture, &p->next.source, &p->next.picture, &p->other, &p->spare };
    for (int i = 0; i < 6; i++) ff.av_frame_free(all[i]);
    canvas_leave(p->canvas);
}

void player_free(Player *p) {
    feed_free(p);
    if (p->has_ffmpeg) free_ffmpeg(p);
    queue_close(&p->queue);
    free(p->samples);
    free(p->url);
    free(p);
}

// The end of a line becomes the end of a text; what comes after it is the rest.
static char *cut_line(char *s) {
    char *end = strchr(s, '\n');
    if (!end) return s + strlen(s);
    *end = 0;
    return end + 1;
}

// `lines`: the address, the browser's name, the address it came from, and then one cookie on each line.
Player *player_open(unsigned id, const char *lines) {
    Player *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->id = id;
    p->video.player = p->sound.player = p;
    p->duration = -1;
    p->volume = p->gain = 1;
    p->rate = 1;
    size_t n = strlen(lines) + 1;
    p->url = malloc(n);
    int good = p->url && queue_open(&p->queue);
    if (good) {
        memcpy(p->url, lines, n);
        char *agent = cut_line(p->url), *referer = cut_line(agent);
        p->who = (Asker){ agent, referer, cut_line(referer), &p->quit };
        p->feeding = !strcmp(p->url, "feed:");
    }
    if (good && sys_thread(reader_run, p, NULL)) return p;
    player_free(p);
    return NULL;
}

void player_close(Player *p) {
    sys_sound_stop(p->out);
    p->out = NULL;
    // The reader may be waiting for the network for a while. It frees the player when it's back.
    sys_lock(&p->lock);
    p->quit = 1;
    sys_wake(&p->changed);
    sys_unlock(&p->lock);
}
