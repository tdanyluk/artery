// Sound and video for the window. These functions are all it knows; call them from one thread. Nothing is played here: a
// process with few rights does that (media_serve.c), as a broken file could take it over. What the window asks becomes an
// order to it, and what it answers from is the last news. So nothing here waits.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "media_address.h"
#include "media_link.h"

#define PLAYERS 16
#define FEEDS 4
#define MOST_PICTURE ((size_t)256 << 20)    // Bytes: more than one of 8K takes
#define MOST_EVENTS 4096        // A process that floods the window with news gets no further

enum { FAILED = 5, LAST_EVENT = 31, FEED_EVENT = 40 };      // FEED_EVENT plus the feed's number, as in media_feed.blood
enum { TIME, DURATION, WIDTH, HEIGHT, READY, BUFFERED, ERROR, PAUSED };     // The places in `state`

typedef struct Event { struct Event *next; unsigned id, event, pairs; double numbers[FED_NUMBERS]; } Event;

// Memory for pictures that this window made and lent to the media process. `users`: the pictures below that lie in it, and
// one for the newest block.
typedef struct { void *at; size_t size; unsigned number; int users; } Block;
typedef struct { Block *block; unsigned slot, w, h; } Picture;

typedef struct {
    unsigned id;
    int lost;                   // Its process is gone
    double state[STATES], fed[FEEDS][FED_NUMBERS];
    unsigned pairs[FEEDS];
    unsigned room_w, room_h;    // The place on the screen
    Block *block;               // The newest one
    Picture shown, next;
    int drawn;
    char host[HOST_ROOM];       // Where its address leads, and nothing else
    unsigned port, home;        // `home`: it may be one on this PC or the home network
} Player;

static Player *players[PLAYERS];
static unsigned last_id, blocks;
static Event *first, *last;
static unsigned events;

static Player *find(unsigned id) {
    if (id) for (int i = 0; i < PLAYERS; i++) if (players[i] && players[i]->id == id) return players[i];
    return NULL;
}

static void release(Block *b) {
    if (--b->users > 0) return;
    block_close(b->at, b->size);
    free(b);
}

static void order(Player *p, Note n, const void *data) {
    n.id = p->id;
    Order *o = p->lost ? NULL : order_make(&n, data);
    if (o) link_order(o);
}

// The media process may paint over it.
static void give_back(Player *p, Picture *old) {
    if (!old->block) return;
    order(p, (Note){ .kind = GIVE_BACK, .a = old->block->number, .b = old->slot }, NULL);
    release(old->block);
    *old = (Picture){ 0 };
}

static int order_now(unsigned id, Note n, const void *data) {
    sys_lock(&media_lock);
    Player *p = find(id);
    if (p) order(p, n, data);
    sys_unlock(&media_lock);
    return p ? 0 : -1;
}

void artery_media_begin(uint64_t window) { link_begin(window); }

// Start loading an address. `home`: the page that asks is on this PC or the home network, and so may reach both. Returns the
// player's number, or 0 when that is not possible.
unsigned artery_media_open(const unsigned char *url, size_t n, unsigned home) {
    Player *p = n < 1 << 20 ? calloc(1, sizeof *p) : NULL;
    char *text = p ? malloc(n + 1) : NULL;
    unsigned id = 0;
    if (text) { memcpy(text, url, n); text[n] = 0; p->home = home; }
    if (text && (!strncmp(text, "feed:\n", 6) || address_host(text, p->host, &p->port))) {
        sys_lock(&media_lock);
        for (int i = 0; i < PLAYERS && !id; i++) if (!players[i]) { players[i] = p; id = p->id = ++last_id; }
        if (id) order(p, (Note){ .kind = OPEN, .size = (uint32_t)n + 1 }, text);
        sys_unlock(&media_lock);
    }
    free(text);
    if (!id) free(p);
    return id;
}

void artery_media_close(unsigned id) {
    sys_lock(&media_lock);
    for (int i = 0; i < PLAYERS; i++) if (players[i] && players[i]->id == id) {
        Player *p = players[i];
        players[i] = NULL;
        order(p, (Note){ .kind = CLOSE }, NULL);
        p->lost = 1;            // Nothing more is ordered for it
        give_back(p, &p->shown);
        give_back(p, &p->next);
        if (p->block) release(p->block);
        free(p);
    }
    sys_unlock(&media_lock);
}

int artery_media_do(unsigned id, unsigned what, double value) { return isfinite(value) ? order_now(id, (Note){ .kind = DO, .a = what, .x = value }, NULL) : -1; }

// The next thing that happened. 0 when there is nothing.
unsigned artery_media_event(unsigned *id) {
    unsigned event = *id = 0;
    sys_lock(&media_lock);
    link_heard();
    for (Event *e; !event && (e = first);) {
        Player *p = find(e->id);
        first = e->next;
        if (!first) last = NULL;
        events--;
        if (p) {
            unsigned feed = e->event - FEED_EVENT;
            if (e->event < FEED_EVENT) memcpy(p->state, e->numbers, sizeof p->state);
            else { memcpy(p->fed[feed], e->numbers, sizeof p->fed[feed]); p->pairs[feed] = e->pairs; }
            *id = e->id;
            event = e->event;
        }
        free(e);
    }
    sys_unlock(&media_lock);
    return event;
}

// As it was at the last event: time, duration (-1 unknown, -2 endless), picture width and height, HTML ready state, end of
// the buffered part, error code, paused
int artery_media_state(unsigned id, double *out, size_t n) {
    const Player *p = find(id);
    if (!p || n < STATES) return -1;
    memcpy(out, p->state, sizeof p->state);
    return 0;
}

// Media in pieces: media_feed.h says what the numbers mean.
int artery_media_feed(unsigned id, unsigned number, unsigned ticket, unsigned fresh, double offset, const unsigned char *data, size_t n) {
    if (number >= FEEDS || n > UINT32_MAX) return -1;
    return order_now(id, (Note){ .kind = FEED, .size = (uint32_t)n, .a = number, .b = ticket, .c = fresh != 0, .x = offset }, data);
}

int artery_media_cut(unsigned id, unsigned number, unsigned ticket, double from, double to) {
    return number < FEEDS ? order_now(id, (Note){ .kind = CUT, .a = number, .b = ticket, .x = from, .y = to }, NULL) : -1;
}

int artery_media_fed(unsigned id, unsigned number, double *out, size_t n) {
    const Player *p = find(id);
    if (!p || number >= FEEDS || n < FED_NUMBERS) return -1;
    memcpy(out, p->fed[number], sizeof p->fed[number]);
    return (int)p->pairs[number];
}

// It is shown in a place of w by h pixels, or not at all.
void artery_media_room(unsigned id, unsigned w, unsigned h) {
    Player *p = find(id);
    if (!p || w > MOST_SIDE || h > MOST_SIDE || (p->room_w == w && p->room_h == h)) return;
    sys_lock(&media_lock);
    p->room_w = w;
    p->room_h = h;
    order(p, (Note){ .kind = ROOM, .a = w, .b = h }, NULL);
    sys_unlock(&media_lock);
}

// Take the newest picture. True when it hasn't been drawn yet.
int artery_media_fresh(unsigned id) {
    Player *p = find(id);
    if (!p) return 0;
    sys_lock(&media_lock);
    if (p->next.block) {
        give_back(p, &p->shown);
        p->shown = p->next;
        p->next = (Picture){ 0 };
        p->drawn = 0;
    }
    sys_unlock(&media_lock);
    return p->shown.block && !p->drawn;
}

// The width and height of its newest picture. 1 when it has one.
int artery_media_size(unsigned id, unsigned *out, size_t n) {
    const Player *p = find(id);
    if (!p || n < 2 || !p->shown.block) return 0;
    out[0] = p->shown.w;
    out[1] = p->shown.h;
    return 1;
}

// Write its newest picture to `out`, as RGBA of w by h pixels. Its place was checked when it came: picture_came.
int artery_media_picture(unsigned id, unsigned char *out, size_t size, unsigned w, unsigned h) {
    Player *p = find(id);
    if (!p || !p->shown.block || p->shown.w != w || p->shown.h != h || size != (size_t)w * h * 4) return -1;
    const Block *b = p->shown.block;
    const unsigned char *from = (const unsigned char *)b->at + b->size / PICTURES * p->shown.slot;
    size_t line = (size_t)w * 4, step = row_bytes(w);
    if (step == line) memcpy(out, from, size);
    else for (unsigned y = 0; y < h; y++) memcpy(out + y * line, from + y * step, line);
    p->drawn = 1;
    return 1;
}

// The window closes.
void artery_media_quit(void) {
    link_end();
    for (int i = 0; i < PLAYERS; i++) if (players[i]) artery_media_close(players[i]->id);
}

// What follows is called by the threads of media_link.c.

int media_used(void) {
    for (int i = 0; i < PLAYERS; i++) if (players[i]) return 1;
    return 0;
}

int media_named(const char *host, unsigned port) {
    for (int i = 0; i < PLAYERS; i++) if (players[i] && *host && players[i]->home && players[i]->port == port && !strcmp(players[i]->host, host)) return 1;
    return 0;
}

static void push(unsigned id, unsigned event, unsigned pairs, const double *numbers, size_t n) {
    Event *e = events < MOST_EVENTS ? calloc(1, sizeof *e) : NULL;
    if (!e) return;
    e->id = id;
    e->event = event;
    e->pairs = pairs;
    for (size_t i = 0; i < n; i++) e->numbers[i] = isfinite(numbers[i]) ? numbers[i] : 0;
    if (last) last->next = e; else first = e;
    last = e;
    events++;
}

void media_lost(void) {
    for (int i = 0; i < PLAYERS; i++) {
        Player *p = players[i];
        if (!p || p->lost) continue;
        p->lost = 1;
        double state[STATES];
        memcpy(state, p->state, sizeof state);
        state[ERROR] = state[READY] > 0 ? 3 : 4;    // It couldn't go on, or never began
        state[PAUSED] = 1;
        push(p->id, FAILED, 0, state, STATES);
    }
}

// The media process may say anything. A picture has to lie in the newest block, as large as this window made that.
static void picture_came(Player *p, const Note *n) {
    Block *b = p->block;
    if (!b || n->a != b->number || n->b >= PICTURES || !n->c || !n->d || n->c > MOST_SIDE || n->d > MOST_SIDE) return;
    if (row_bytes(n->c) * n->d > b->size / PICTURES) return;
    give_back(p, &p->next);
    p->next = (Picture){ b, n->b, n->c, n->d };
    b->users++;
}

// It needs room for larger pictures. They are never larger than their place on the screen.
static void make_block(Player *p, Box *box, size_t each) {
    if (!each || each % 64 || each > MOST_PICTURE || each > row_bytes(p->room_w) * p->room_h) return;
    Block *b = calloc(1, sizeof *b), *old = p->block;
    Note n = { .kind = BLOCK, .a = ++blocks, .bytes = each * PICTURES };
    if (!b || !(b->at = block_make(box, each * PICTURES, &n.handle))) { free(b); return; }
    b->size = each * PICTURES;
    b->number = n.a;
    b->users = 1;
    p->block = b;
    if (old) release(old);
    order(p, n, NULL);
}

void media_news(Box *b, const Note *n, const void *data) {
    sys_lock(&media_lock);
    Player *p = find(n->id);
    if (p && !p->lost) switch (n->kind) {
        case HAPPENED: if (n->a && n->a <= LAST_EVENT && n->size == STATES * sizeof(double)) push(p->id, n->a, 0, data, STATES); break;
        case FED: if (n->a < FEEDS && n->b <= (FED_NUMBERS - 3) / 2 && n->size == FED_NUMBERS * sizeof(double)) push(p->id, FEED_EVENT + n->a, n->b, data, FED_NUMBERS); break;
        case PICTURE: picture_came(p, n); break;
        case WANT: make_block(p, b, (size_t)n->bytes); break;
        default: break;
    }
    link_wake();
    sys_unlock(&media_lock);
}
