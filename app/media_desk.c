// The desk of the media process: does what the window orders, sees what the players' threads have done, and tells the
// window. All of it on one thread, media_serve.c.
#include <math.h>
#include <string.h>
#include "media_desk.h"
#include "media_player.h"

#define PLAYERS 16
#define ASK_AGAIN 1.0       // Seconds until the window is asked once more for memory

// HTML's media events, numbered like the list in media_script.blood.
enum { PROGRESS = 2, FAILED = 5, METADATA = 10, DATA = 11, WAITING = 12, PLAYING = 13, CAN_PLAY = 14, CAN_PLAY_THROUGH = 15, SEEKED = 17, TIME = 18, ENDED = 19, DURATION = 21 };
enum { DO_PLAY = 1, DO_PAUSE, DO_SEEK, DO_VOLUME, DO_MUTED, DO_RATE, DO_LOOP, DO_LAST, DO_ADD, DO_END };

static Player *players[PLAYERS];

static Player *find(unsigned id) {
    for (int i = 0; i < PLAYERS; i++) if (players[i] && players[i]->id == id) return players[i];
    return NULL;
}

typedef struct { int opened, error, full, starved, finished, lost, running, held; double at, buffered; } Look;

static Look look(Player *p) {
    sys_lock(&p->lock);
    Look l = { p->opened, p->error, player_full(p), player_starved(p), player_finished(p), p->lost, p->running, p->held, player_clock(p), player_buffered(p) };
    sys_unlock(&p->lock);
    return l;
}

static void picture_size(Player *p, double *w, double *h) {
    if (!p->told_open || !p->video.codec) return;
    // The page changes the quality on the way.
    sys_lock(&p->lock);
    const AVFrame *f = p->feeding ? p->shown.source : NULL;
    if (f) { *w = f->width; *h = f->height; }
    sys_unlock(&p->lock);
    if (f) return;
    const AVCodecParameters *c = p->video.stream->codecpar;
    AVRational a = c->sample_aspect_ratio;
    *w = round(c->width * (a.num > 0 && a.den > 0 ? av_q2d(a) : 1));
    *h = c->height;
}

// The numbers that go with every event: time, duration (-1 unknown, -2 endless), picture width and height, HTML ready state,
// end of the buffered part, error code, paused
static void state_of(Player *p, double *out) {
    Look l = look(p);
    // The clock may step back by the sound that is still on its way.
    if (l.at < p->told_time && l.at > p->told_time - 0.1) l.at = p->told_time;
    p->told_time = l.at;
    double all[STATES] = { l.at, p->told_open ? p->duration : -1, 0, 0, p->ready, l.buffered, p->failed, !p->playing };
    picture_size(p, &all[2], &all[3]);
    memcpy(out, all, sizeof all);
}

static void tell(Player *p, unsigned event) {
    double state[STATES];
    state_of(p, state);
    serve_tell((Note){ .kind = HAPPENED, .id = p->id, .size = sizeof state, .a = event }, state);
}

static void tell_fed(Player *p, unsigned number) {
    double all[FED_NUMBERS] = { 0 };
    int pairs = feed_look(p, number, all, FED_NUMBERS);
    if (pairs >= 0) serve_tell((Note){ .kind = FED, .id = p->id, .size = sizeof all, .a = number, .b = (uint32_t)pairs }, all);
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

static void act(Player *p, unsigned what, double value) {
    switch (what) {
        case DO_PLAY: if (p->ended) seek(p, 0); p->playing = 1; break;
        case DO_PAUSE: p->playing = 0; player_run(p, 0); break;
        case DO_SEEK: seek(p, value); break;
        case DO_VOLUME: p->volume = value < 0 ? 0 : value > 1 ? 1 : value; set_gain(p); break;
        case DO_MUTED: p->muted = value != 0; set_gain(p); break;
        case DO_RATE: set_rate(p, value); break;
        case DO_LOOP: p->loop = value != 0; break;
        case DO_LAST: sys_lock(&p->lock); p->duration = value; sys_unlock(&p->lock); tell(p, DURATION); break;
        case DO_ADD: if (p->feeding) feed_add(p, (unsigned)value); break;
        case DO_END: feed_end(p); break;
        default: break;
    }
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
    for (int i; (i = feed_news(p)) >= 0;) tell_fed(p, (unsigned)i);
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

static void open_one(const Note *n, const char *text) {
    double none[STATES] = { 0, -1, 0, 0, 0, 0, 4, 1 };
    for (int i = 0; i < PLAYERS; i++) if (!players[i] && (players[i] = player_open(n->id, text))) return;
    serve_tell((Note){ .kind = HAPPENED, .id = n->id, .size = sizeof none, .a = FAILED }, none);
}

static void close_one(const Player *p) {
    for (int i = 0; i < PLAYERS; i++) if (players[i] == p) { player_close(players[i]); players[i] = NULL; }
}

void desk_obey(const Note *n, const void *data) {
    Player *p = find(n->id);
    if (n->kind == OPEN && !p) { open_one(n, data); return; }
    if (p) switch (n->kind) {
        case CLOSE: close_one(p); break;
        case DO: act(p, n->a, n->x); break;
        case ROOM: player_room(p, (int)n->a, (int)n->b); break;
        case FEED: if (p->feeding) feed_give(p, n->a, n->b, n->c != 0, n->x, data, n->size); break;
        case CUT: if (p->feeding) feed_cut(p, n->a, n->b, n->x, n->y); break;
        case BLOCK: player_canvas(p, n); break;
        case GIVE_BACK: player_give_back(p, n->a, n->b); break;
        default: break;
    }
}

// The painter needs more memory than there is.
static void ask_memory(Player *p) {
    sys_lock(&p->lock);
    size_t want = p->want;
    sys_unlock(&p->lock);
    double now = sys_now();
    if (!want || (want == p->asked && now < p->asked_at + ASK_AGAIN)) return;
    p->asked = want;
    p->asked_at = now;
    serve_tell((Note){ .kind = WANT, .id = p->id, .bytes = want }, NULL);
}

// One turn for the players. Returns after how many ms the next one is due.
int desk_turn(void) {
    double wait = 1;
    int running = 0;
    for (int i = 0; i < PLAYERS; i++) {
        Player *p = players[i];
        if (!p) continue;
        Note picture = { .kind = PICTURE, .id = p->id };
        tick(p);
        ask_memory(p);
        if (player_fresh(p, &picture)) serve_tell(picture, NULL);
        running |= p->running;
        wait = fmin(wait, fmin(player_next(p), p->failed ? 0.1 : p->running || p->ready < 3 ? 0.01 : 0.03));
    }
    sys_sharp(running);
    return wait > 0.001 ? (int)(wait * 1000) : 1;
}
