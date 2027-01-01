// What the window and the media process tell each other, over a pipe each way. Both are the same program file, so there
// are no versions. Whatever the media process says is checked by the window: it may have been taken over.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "media_sys.h"

// Orders, from the window. `id` is the player, and so it is in the news. What the letters mean stands beside each.
enum { OPEN = 1, CLOSE, DO, ROOM, FEED, CUT, BLOCK, GIVE_BACK, CONNECTED };
// OPEN: the text of player_open.    DO: a = what, x = value.    ROOM: a by b pixels.    FEED, CUT: as in media_feed.h.
// BLOCK: shared memory for pictures, its number a, `bytes` and `handle`.    GIVE_BACK: block a, picture b.
// CONNECTED: the answer to CONNECT number `id`.

// News, from the media process.
enum { HAPPENED = 1, FED, PICTURE, WANT, CONNECT };
// HAPPENED: event a and the STATES numbers.    FED: feed a, with b pairs, and the numbers of feed_look.
// PICTURE: picture b of block a is ready, c by d pixels.    WANT: a block with `bytes` for each picture.
// CONNECT: question number `id`, to port a of the host that follows.

#define STATES 8
#define FED_NUMBERS 35
#define MOST_NEWS 512               // Bytes that may follow news

// Pictures lie in their block one after the other, each `bytes of the block / PICTURES` long, with rows of `row_bytes`.
#define PICTURES 5
#define MOST_SIDE 32768
static inline size_t row_bytes(unsigned w) { return ((size_t)w * 4 + 63) & ~(size_t)63; }

typedef struct {
    uint32_t kind, id, size;        // `size` bytes follow
    uint32_t a, b, c, d, rest;
    double x, y;
    uint64_t bytes, handle;
} Note;

// The ends of both pipes that this process has. On Linux it's one socket, and only the media
// process `takes` files that come over it.
typedef struct { intptr_t in, out; int takes; SysLock lock; } Wire;

// From any thread; waits until the other side has room. 0 when that is gone.
int wire_tell(Wire *w, const Note *n, const void *data);
// Waits for the next one. `data` is to be freed, NULL when nothing follows. 0 when the other side is gone, or says more
// than `most` bytes.
int wire_hear(Wire *w, Note *n, void **data, size_t most);
