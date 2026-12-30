// The packets of one track that the page has handed over, in the order they are decoded in. They stay after they were
// played, so that the page can go back in them, until the page removes them.
#pragma once
#include "media_ff.h"

typedef struct Kept {
    AVPacket *data;
    double at, end, order;  // When it is shown, until when, and its place in the row
    int key, group;         // Pieces that follow each other form a group: only within one do pictures need the ones before
    struct Kept *prev, *next;
} Kept;

typedef struct {
    Kept *first, *last;
    Kept *put, *given;      // The newest one, and the one the decoder got last
    double mark, upto;      // The place of `given` in the row, and where it ends
    double target;          // The place that was sought and isn't there yet, or below 0
    int64_t bytes;
    int group;
} Store;

void store_put(Store *s, Kept *k);                      // Takes the place of older ones at the same time
Kept *store_next(Store *s, int sound);                  // The next one for the decoder, or NULL when it isn't there yet
void store_gave(Store *s, Kept *k);
void store_seek(Store *s, double to);
void store_cut(Store *s, double from, double to);
int store_ranges(const Store *s, double *out, int most);    // Pairs of begin and end
