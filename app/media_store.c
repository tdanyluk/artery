#include <math.h>
#include <stdlib.h>
#include "media_store.h"

#define GAP 0.5             // Seconds that may be missing between two packets

static Kept *drop(Store *s, Kept *k) {
    Kept *next = k->next;
    if (k->prev) k->prev->next = next; else s->first = next;
    if (next) next->prev = k->prev; else s->last = k->prev;
    if (s->put == k) s->put = k->prev;
    if (s->given == k) s->given = k->prev;
    s->bytes -= k->data->size;
    ff.av_packet_free(&k->data);
    free(k);
    return next;
}

static void insert(Store *s, Kept *after, Kept *k) {
    k->prev = after;
    k->next = after ? after->next : s->first;
    if (k->next) k->next->prev = k; else s->last = k;
    if (after) after->next = k; else s->first = k;
    s->put = k;
    s->bytes += k->data->size;
}

void store_put(Store *s, Kept *k) {
    Kept *after = s->put ? s->put : s->last;
    if (s->put && (s->put->order >= k->order || k->order > s->put->order + GAP)) s->group++;
    k->group = s->group;
    while (after && after->order >= k->order) after = after->prev;
    for (Kept *n = after ? after->next : s->first; n && n->order < k->order; n = n->next) after = n;
    // What it covers goes, and with it the pictures that can't be made without that.
    Kept *n = after ? after->next : s->first;
    double end = k->order + (k->end - k->at) * 0.9;
    while (n && n->group != k->group && (n->order < end || !n->key)) n = drop(s, n);
    insert(s, after, k);
}

// Go to the last whole picture before the place that is sought, if everything from there on is here.
static int locate(Store *s) {
    double to = s->target;
    Kept *found = NULL, *k = s->first;
    for (; k && k->at <= to + 0.05; k = k->next) if (k->key) found = k;
    double upto = found ? found->end : 0;
    for (k = found; k && upto < to && k->order <= upto + GAP; k = k->next) upto = fmax(upto, k->end);
    if (!found || upto < to - 0.1) {
        for (found = s->first; found && !(found->key && found->at > to); found = found->next) {}
        if (!found || found->at > to + GAP) return 0;
    }
    s->given = found->prev;
    s->mark = found->order - 1e-6;
    s->upto = found->order;
    s->target = -1;
    return 1;
}

Kept *store_next(Store *s, int sound) {
    if (s->target >= 0 && !locate(s)) return NULL;
    Kept *n = s->given ? s->given->next : s->first;
    // Sound that was replaced after it was played isn't played again.
    while (sound && n && n->order <= s->mark) { s->given = n; n = n->next; }
    return n && n->order <= s->upto + GAP ? n : NULL;
}

void store_gave(Store *s, Kept *k) {
    s->given = k;
    s->mark = k->order;
    s->upto = fmax(s->upto, k->end);
}

void store_seek(Store *s, double to) { s->target = to > 0 ? to : 0; }

void store_cut(Store *s, double from, double to) {
    int gone = 0;
    for (Kept *k = s->first; k;) {
        int out = k->at >= from && k->at < to;
        if (out || (gone && !k->key)) { k = drop(s, k); gone = 1; } else { k = k->next; gone = 0; }
    }
}

int store_ranges(const Store *s, double *out, int most) {
    int n = 0;
    double row = 0;     // Where the next one follows without a hole
    for (const Kept *k = s->first; k; k = k->next) {
        // Pictures may be shown in another order than they lie here, so one that jumps ahead is no hole by itself.
        int follows = n && (k->at <= out[n * 2 - 1] + 0.15 || k->order <= row + 0.15);
        row = k->order + (k->end - k->at);
        if (follows) { out[n * 2 - 1] = fmax(out[n * 2 - 1], k->end); continue; }
        if (n == most) break;
        out[n * 2] = fmax(k->at, 0);
        out[n * 2 + 1] = k->end;
        n++;
    }
    return n;
}
