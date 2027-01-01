// The media process: the same program, started by the window with few rights (media_box.h). One thread hears the orders,
// this one carries them out. It ends when the window does.
#include <stdlib.h>
#include <string.h>
#include "media_box.h"
#include "media_desk.h"
#include "media_ff.h"

#define MOST_ORDER ((size_t)600 << 20)  // Bytes
#define ASKS 16
#define ASK_TIME 15.0                   // Seconds to wait for a connection

typedef struct Job { struct Job *next; Note note; void *data; } Job;

static Wire wire;
static SysLock lock;
static SysSignal changed;
static Job *first, *last;
static int woken;

// Threads that wait for a connection. `id` is 0 when the place is free.
static struct { unsigned id; int answered; size_t size; void *data; } asks[ASKS];

void serve_tell(Note news, const void *data) { wire_tell(&wire, &news, data); }

void desk_wake(void) {
    sys_lock(&lock);
    woken = 1;
    sys_unlock(&lock);
    sys_wake(&changed);
}

static void answer(const Note *n, void *data) {
    for (int i = 0; i < ASKS; i++) if (asks[i].id == n->id && !asks[i].answered) {
        asks[i].answered = 1;
        asks[i].size = n->size;
        asks[i].data = data;
        return;
    }
    free(data);
}

static void ear_run(void *arg) {
    Note n;
    void *data;
    (void)arg;
    while (wire_hear(&wire, &n, &data, MOST_ORDER)) {
        Job *j = n.kind == CONNECTED ? NULL : malloc(sizeof *j);
        sys_lock(&lock);
        if (j) {
            *j = (Job){ NULL, n, data };
            if (last) last->next = j; else first = j;
            last = j;
            woken = 1;
        } else if (n.kind == CONNECTED && n.id) answer(&n, data);
        else free(data);
        sys_unlock(&lock);
        sys_wake(&changed);
    }
    // The window is gone.
    _Exit(0);
}

size_t home_ask(const char *host, unsigned port, void *to, size_t room) {
    static unsigned last_ask;
    int i = 0;
    sys_lock(&lock);
    while (i < ASKS && asks[i].id) i++;
    unsigned id = i < ASKS ? ++last_ask : 0;
    if (id) { asks[i].id = id; asks[i].answered = 0; asks[i].size = 0; asks[i].data = NULL; }
    sys_unlock(&lock);
    if (!id) return 0;
    serve_tell((Note){ .kind = CONNECT, .id = id, .size = (uint32_t)strlen(host) + 1, .a = port }, host);
    sys_lock(&lock);
    for (double until = sys_now() + ASK_TIME; !asks[i].answered && sys_now() < until;) sys_wait(&changed, &lock, 100);
    size_t n = asks[i].size <= room ? asks[i].size : 0;
    if (n) memcpy(to, asks[i].data, n);
    free(asks[i].data);
    asks[i].id = 0;
    sys_unlock(&lock);
    return n;
}

// Do all that was ordered, in that order.
static void obey_all(Job *j) {
    for (Job *next; j; j = next) {
        next = j->next;
        desk_obey(&j->note, j->data);
        free(j->data);
        free(j);
    }
}

// `argument`: what box_start gave it. Returns only when that is wrong.
int32_t artery_media_serve(const uint8_t *argument, size_t n) {
    char text[64] = "";
    if (n >= sizeof text) return 2;
    memcpy(text, argument, n);
    if (!box_enter(text, &wire)) return 2;
    // Without FFmpeg every player says so. Its files can't be read any more once the box is shut.
    void *formats = ff_load();
    if (!box_shut(formats) || !sys_thread(ear_run, NULL, NULL)) return 3;
    for (int wait = 100;;) {
        sys_lock(&lock);
        if (!woken) sys_wait(&changed, &lock, wait);
        Job *all = first;
        first = last = NULL;
        woken = 0;
        sys_unlock(&lock);
        obey_all(all);
        wait = desk_turn();
    }
}
