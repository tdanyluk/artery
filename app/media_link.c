#include <stdlib.h>
#include <string.h>
#include "media_link.h"

#define REST 30.0                       // Seconds without players until the process ends
#define MOST_DEATHS 3                   // So many in a minute, and no new one is started for the rest of it
#define MOST_WAITING ((size_t)600 << 20)    // Bytes of orders. The process must be stuck then
#define MOST_CALLS 8                    // Connections that are being made at the same time

struct Order { Order *next; Note note; unsigned char data[]; };

// One media process, and the thread that listens to it.
typedef struct { Box *box; Wire wire; void *ear; unsigned number; int dead; } Line;

typedef struct { unsigned line, ticket, port; unsigned process; char host[256]; } Call;

SysLock media_lock;
static SysSignal more;                  // Woken for orders, and when a line breaks
static Order *first, *last;
static size_t waiting;
static Line *line;
static unsigned lines, calls;
static int running, over;
static double deaths[MOST_DEATHS], unused_since;
static uint64_t window;
static int woken;

uint64_t blood_ui_post_event(uint64_t window, uint64_t kind, uint64_t mods, int64_t a, int64_t b);

// Locked, so that the window is still there.
void link_wake(void) {
    if (!window || woken) return;
    woken = 1;
    blood_ui_post_event(window, 0, 0, 0, 0);
}

void link_begin(uint64_t w) { window = w; }
void link_heard(void) { woken = 0; }

Order *order_make(const Note *n, const void *data) {
    Order *o = malloc(sizeof *o + n->size);
    if (!o) return NULL;
    o->next = NULL;
    o->note = *n;
    if (n->size) memcpy(o->data, data, n->size);
    return o;
}

static void drop_orders(void) {
    for (Order *o; (o = first);) {
        first = o->next;
        if (o->note.handle) block_forget(o->note.handle);
        free(o);
    }
    last = NULL;
    waiting = 0;
}

// Locked. Whoever plays now has failed. What is ordered from now on is for a new process.
static void lose(void) {
    drop_orders();
    media_lost();
    link_wake();
}

static void call_run(void *arg) {
    Call *c = arg;
    void *data = NULL;
    Note n = { .kind = CONNECTED, .id = c->ticket };
    n.size = (uint32_t)box_connect(c->process, c->host, c->port, &data);
    Order *o = order_make(&n, data);
    sys_lock(&media_lock);
    calls--;
    if (o && line && line->number == c->line) link_order(o); else free(o);
    sys_unlock(&media_lock);
    free(data);
    free(c);
}

// The media process asks for a connection that its box doesn't allow. It gets one only to where the page's address leads.
static void answer_call(Line *l, const Note *n, const char *host) {
    Call *c = calloc(1, sizeof *c);
    if (!c) return;
    *c = (Call){ .line = l->number, .ticket = n->id, .port = n->a, .process = box_number(l->box) };
    if (n->size && n->size <= sizeof c->host) memcpy(c->host, host, n->size - 1);
    sys_lock(&media_lock);
    int good = calls < MOST_CALLS && media_named(c->host, c->port);
    if (good) calls++;
    sys_unlock(&media_lock);
    if (good && sys_thread(call_run, c, NULL)) return;
    Order *no = order_make(&(Note){ .kind = CONNECTED, .id = n->id }, NULL);
    sys_lock(&media_lock);
    if (good) calls--;
    if (no) link_order(no);
    sys_unlock(&media_lock);
    free(c);
}

static void ear_run(void *arg) {
    Line *l = arg;
    Note n;
    void *data;
    while (wire_hear(&l->wire, &n, &data, MOST_NEWS)) {
        if (n.kind == CONNECT) answer_call(l, &n, data); else media_news(l->box, &n, data);
        free(data);
    }
    // It ended, or says what makes no sense.
    box_kill(l->box);
    sys_lock(&media_lock);
    l->dead = 1;
    if (line == l) lose();
    sys_unlock(&media_lock);
    sys_wake(&more);
}

static void line_free(Line *l) {
    if (l->box) box_kill(l->box);
    sys_join(l->ear);
    if (l->box) box_free(l->box, &l->wire);
    free(l);
}

static Line *line_make(unsigned number) {
    Line *l = calloc(1, sizeof *l);
    if (!l) return NULL;
    l->number = number;
    l->box = box_start(&l->wire);
    if (l->box && sys_thread(ear_run, l, &l->ear)) return l;
    line_free(l);
    return NULL;
}

static int too_many_deaths(double now) { return deaths[0] && now - deaths[0] < 60; }

static void count_death(void) {
    memmove(deaths, deaths + 1, sizeof deaths - sizeof *deaths);
    deaths[MOST_DEATHS - 1] = sys_now();
}

// Locked, like all below. Lets go of the process: it is dead, or nobody needs it.
static void hang_up(void) {
    Line *l = line;
    line = NULL;
    sys_unlock(&media_lock);
    line_free(l);
    sys_lock(&media_lock);
}

static void connect_line(void) {
    if (too_many_deaths(sys_now())) { lose(); return; }
    unsigned number = ++lines;
    sys_unlock(&media_lock);
    Line *l = line_make(number);
    sys_lock(&media_lock);
    if (!l) count_death();
    if (!l || l->dead) lose();
    line = l;
    if (over && l) box_kill(l->box);
}

static void send_first(void) {
    Order *o = first;
    first = o->next;
    if (!first) last = NULL;
    waiting -= o->note.size;
    Line *l = line;
    sys_unlock(&media_lock);
    wire_tell(&l->wire, &o->note, o->data);     // When it fails the ear hears of it too
    free(o);
    sys_lock(&media_lock);
}

static void rest(void) {
    double now = sys_now();
    if (media_used()) unused_since = now;
    else if (line && now - unused_since > REST) { hang_up(); return; }
    sys_wait(&more, &media_lock, 1000);
}

static void link_run(void *arg) {
    (void)arg;
    sys_lock(&media_lock);
    while (!over) {
        if (line && line->dead) { count_death(); hang_up(); }
        else if (!first) rest();
        else if (!line) connect_line();
        else { unused_since = sys_now(); send_first(); }
    }
    sys_unlock(&media_lock);
}

void link_order(Order *o) {
    if (last) last->next = o; else first = o;
    last = o;
    waiting += o->note.size;
    if (!running) running = sys_thread(link_run, NULL, NULL);
    if (waiting > MOST_WAITING && line) box_kill(line->box);
    sys_wake(&more);
}

void link_end(void) {
    sys_lock(&media_lock);
    over = 1;
    window = 0;
    if (line) box_kill(line->box);
    sys_unlock(&media_lock);
}
