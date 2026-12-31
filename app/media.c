// Plays sound and video with FFmpeg. These eight functions are all the window knows; call them from one thread.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "media_player.h"
#include "media_source.h"

#define PLAYERS 16
#define EVENTS 256

// HTML's media events, numbered like the list in media_script.blood.
enum { PROGRESS = 2, FAILED = 5, METADATA = 10, DATA = 11, WAITING = 12, PLAYING = 13, CAN_PLAY = 14, CAN_PLAY_THROUGH = 15, SEEKED = 17, TIME = 18, ENDED = 19, DURATION = 21 };
enum { DO_PLAY = 1, DO_PAUSE, DO_SEEK, DO_VOLUME, DO_MUTED, DO_RATE, DO_LOOP, DO_LAST, DO_ADD, DO_END };

#define FED 40              // Plus the feed's number: what the page handed over has been taken apart

typedef struct { unsigned id, event; } Event;

static Player *players[PLAYERS];
static unsigned last_id;
static Event events[EVENTS];
static unsigned first, count;

static Player **find(unsigned id) {
    if (id) for (int i = 0; i < PLAYERS; i++) if (players[i] && players[i]->id == id) return &players[i];
    return NULL;
}

static void tell(const Player *p, unsigned event) {
    if (count < EVENTS) events[(first + count++) % EVENTS] = (Event){ p->id, event };
}

// Start loading an address. Returns the player's number, or 0 when that is not possible.
unsigned artery_media_open(const unsigned char *url, size_t n) {
    Player **slot = NULL;
    for (int i = 0; i < PLAYERS && !slot; i++) if (!players[i]) slot = &players[i];
    char *text = n < 1 << 20 ? malloc(n + 1) : NULL;
    if (text) { memcpy(text, url, n); text[n] = 0; }
    if (slot && text && (!strncmp(text, "feed:\n", 6) || source_allowed(text))) *slot = player_open(++last_id, text);
    free(text);
    return slot && *slot ? (*slot)->id : 0;
}

void artery_media_close(unsigned id) {
    Player **p = find(id);
    if (!p) return;
    player_close(*p);
    *p = NULL;
}

static void seek(Player *p, double to) {
    p->ended = 0;
    p->seeking = 1;
    if (p->ready > 1) p->ready = 1;
    p->told_time = 0;
    player_seek(p, to);
}

static void set_gain(Player *p) {
    sys_lock(&p->lock);
    p->gain = p->muted ? 0 : (float)p->volume;
    sys_unlock(&p->lock);
}

static void set_rate(Player *p, double rate) {
    sys_lock(&p->lock);
    p->media = player_clock(p);
    p->wall = sys_now();
    p->rate = rate < 0.1 ? 0.1 : rate > 16 ? 16 : rate;
    sys_unlock(&p->lock);
}

int artery_media_do(unsigned id, unsigned what, double value) {
    Player **found = find(id);
    if (!found || !isfinite(value)) return -1;
    Player *p = *found;
    switch (what) {
        case DO_PLAY: if (p->ended) seek(p, 0); p->playing = 1; break;
        case DO_PAUSE: p->playing = 0; player_run(p, 0); break;
        case DO_SEEK: seek(p, value); break;
        case DO_VOLUME: p->volume = value < 0 ? 0 : value > 1 ? 1 : value; set_gain(p); break;
        case DO_MUTED: p->muted = value != 0; set_gain(p); break;
        case DO_RATE: set_rate(p, value); break;
        case DO_LOOP: p->loop = value != 0; break;
        case DO_LAST: sys_lock(&p->lock); p->duration = value; sys_unlock(&p->lock); tell(p, DURATION); break;
        case DO_ADD: return p->feeding ? feed_add(p, (unsigned)value) : -1;
        case DO_END: feed_end(p); break;
        default: return -1;
    }
    return 0;
}

typedef struct { int opened, error, full, starved, finished, lost, running, held; double at, buffered; } Look;

static Look look(Player *p) {
    sys_lock(&p->lock);
    Look l = { p->opened, p->error, player_full(p), player_starved(p), player_finished(p), p->lost, p->running, p->held, player_clock(p), player_buffered(p) };
    sys_unlock(&p->lock);
    return l;
}

static void fail(Player *p, int code) {
    p->failed = code;
    p->playing = 0;
    player_run(p, 0);
    tell(p, FAILED);
}

static void data_came(Player *p) {
    p->ready = 4;
    if (!p->told_data) { p->told_data = 1; tell(p, DATA); }
    if (p->seeking) { p->seeking = 0; tell(p, SEEKED); }
    tell(p, CAN_PLAY);
    tell(p, CAN_PLAY_THROUGH);
}

static void end(Player *p, const Look *l) {
    if (l->lost) { fail(p, 2); return; }
    if (p->loop) { seek(p, 0); p->seeking = 0; return; }
    p->ended = 1;
    p->playing = 0;
    player_run(p, 0);
    sys_lock(&p->lock);
    if (p->duration > 0) p->media = p->duration;
    sys_unlock(&p->lock);
    tell(p, ENDED);
}

static void tell_time(Player *p, const Look *l) {
    double now = sys_now();
    if (now < p->told_at + 0.25) return;
    p->told_at = now;
    if (l->running) tell(p, TIME);
    if (l->buffered != p->told_buffer) { p->told_buffer = l->buffered; tell(p, PROGRESS); }
}

// See what the threads have done since the last time, and tell the page.
static void tick(Player *p) {
    if (p->failed) return;
    for (int i; (i = feed_news(p)) >= 0;) tell(p, FED + i);
    Look l = look(p);
    if (l.error) { fail(p, l.error); return; }
    if (!l.opened) return;
    if (!p->told_open) { p->told_open = 1; p->ready = 1; tell(p, DURATION); tell(p, METADATA); }
    if (p->ready < 3 && l.full) data_came(p);
    else if (p->ready > 2 && l.starved) { p->ready = 2; if (l.running) { player_run(p, 0); tell(p, WAITING); } }
    if (p->playing && p->ready > 2 && !l.running) { player_run(p, 1); p->told_play = 0; }
    else if (l.running && !l.held && !p->told_play) { p->told_play = 1; tell(p, PLAYING); }
    if (p->playing && p->ready > 2 && l.running && l.finished) end(p, &l);
    tell_time(p, &l);
}

// The next thing that happened. 0 when there is nothing.
unsigned artery_media_event(unsigned *id) {
    if (!count) for (int i = 0; i < PLAYERS; i++) if (players[i]) tick(players[i]);
    while (count) {
        Event e = events[first];
        first = (first + 1) % EVENTS;
        count--;
        if (find(e.id)) { *id = e.id; return e.event; }
    }
    return *id = 0;
}

static void picture_size(const Player *p, double *w, double *h) {
    if (!p->told_open || !p->video.codec) return;
    // The page changes the quality on the way.
    if (p->feeding && p->shown && p->shown->width) { *w = p->shown->width; *h = p->shown->height; return; }
    const AVCodecParameters *c = p->video.stream->codecpar;
    AVRational a = c->sample_aspect_ratio;
    *w = round(c->width * (a.num > 0 && a.den > 0 ? av_q2d(a) : 1));
    *h = c->height;
}

// time, duration (-1 unknown, -2 endless), picture width and height, HTML ready state, end of the buffered part, error code, paused
int artery_media_state(unsigned id, double *out, size_t n) {
    Player **found = find(id);
    if (!found || n < 8) return -1;
    Player *p = *found;
    Look l = look(p);
    // The clock may step back by the sound that is still on its way.
    if (l.at < p->told_time && l.at > p->told_time - 0.1) l.at = p->told_time;
    p->told_time = l.at;
    double all[8] = { l.at, p->told_open ? p->duration : -1, 0, 0, p->ready, l.buffered, p->failed, !p->playing };
    picture_size(p, &all[2], &all[3]);
    memcpy(out, all, sizeof all);
    return 0;
}

// Media in pieces: feed.h says what the numbers mean.
int artery_media_feed(unsigned id, unsigned number, unsigned ticket, unsigned fresh, double offset, const unsigned char *data, size_t n) {
    Player **p = find(id);
    return p && (*p)->feeding ? feed_give(*p, number, ticket, fresh != 0, offset, data, n) : -1;
}

int artery_media_cut(unsigned id, unsigned number, unsigned ticket, double from, double to) {
    Player **p = find(id);
    return p && (*p)->feeding ? feed_cut(*p, number, ticket, from, to) : -1;
}

int artery_media_fed(unsigned id, unsigned number, double *out, size_t n) {
    Player **p = find(id);
    return p ? feed_look(*p, number, out, (int)n) : -1;
}

// Whether there is a picture that hasn't been drawn yet.
int artery_media_fresh(unsigned id) {
    Player **p = find(id);
    return p && player_fresh(*p);
}

// Draw a player into `out`, an RGBA picture of w by h pixels.
// `rects` holds groups of four numbers, x y w h: where the player goes, the part of the page it may touch, then
// where `open` lies. That is a picture whose first colour says how much of a video shows through what the page has over
// it. Without it, and beside it, nothing lies over the player.
int artery_media_draw(unsigned id, unsigned char *out, size_t size, unsigned w, unsigned h, const int *rects, size_t n,
                         const unsigned char *open, size_t open_size, unsigned controls) {
    Player **p = find(id);
    if (!p || n < 12 || w > 32768 || h > 32768 || size < (size_t)w * h * 4) return -1;
    if (rects[10] < 1 || rects[11] < 1 || open_size < (size_t)rects[10] * (size_t)rects[11] * 4) open = 0;
    return player_draw(*p, out, (int)w, (int)h, rects, open, controls != 0);
}

// The window closes.
void artery_media_quit(void) {
    for (int i = 0; i < PLAYERS; i++) if (players[i]) artery_media_close(players[i]->id);
}
