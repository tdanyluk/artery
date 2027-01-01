// Pictures of a page in memory that the engine's page process made: shared.blood. They are only ever read here.
// A block is used again for many pictures, and making it readable takes longer than reading it. So it stays readable
// until nobody has asked for it for a while.
#include <string.h>
#include "shared.h"

enum { KEPT = 16, NAME = 48, REST_MS = 5000 };
typedef struct { uint8_t name[NAME]; size_t n; uint64_t size, used_ms; const uint8_t *at; int readers; } Block;
static Block blocks[KEPT];

static void let_go(Block *b) { shared_unmap(b->at, b->size); memset(b, 0, sizeof *b); }

// Finds the block, or takes the place that was unused for longest.
static Block *take(const uint8_t *name, size_t n, uint64_t size) {
    Block *free = NULL;
    for (Block *b = blocks; b < blocks + KEPT; b++) {
        if (b->at && b->n == n && b->size >= size && !memcmp(b->name, name, n)) return b;
        if (!b->readers && (!free || b->used_ms < free->used_ms)) free = b;
    }
    const uint8_t *at = free ? shared_map(name, n, size) : NULL;
    if (!at) return NULL;
    if (free->at) let_go(free);
    *free = (Block){ .n = n, .size = size, .at = at };
    memcpy(free->name, name, n);
    return free;
}

// Copies `h` rows of a picture from row `first` on, each `row` bytes apart and `w` pixels of 4 bytes long. The caller has made sure that they
// lie within `size`, and `shared_map` that the block really is as large. Returns 1 when the picture is there.
int32_t artery_shared_read(const uint8_t *name, size_t n, uint64_t size, uint64_t row, uint32_t first, uint32_t w, uint32_t h, uint8_t *out, size_t room) {
    size_t line = (size_t)w * 4;
    if (!n || n > NAME || room != line * h) return 0;
    shared_lock();
    Block *b = take(name, n, size);
    if (b) b->readers++;
    shared_unlock();
    if (!b) return 0;
    const uint8_t *from = b->at + first * row;
    if (row == line) memcpy(out, from, line * h);
    else for (uint32_t y = 0; y < h; y++) memcpy(out + y * line, from + y * row, line);
    shared_lock();
    b->readers--;
    b->used_ms = shared_ms();
    shared_unlock();
    return 1;
}

// Let go of what nobody asked for lately, so that closed pages leave nothing behind.
void artery_shared_tidy(void) {
    shared_lock();
    uint64_t now = shared_ms();
    for (Block *b = blocks; b < blocks + KEPT; b++) if (b->at && !b->readers && now > b->used_ms + REST_MS) let_go(b);
    shared_unlock();
}
