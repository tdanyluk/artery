#include <stdlib.h>
#include "media_box.h"

int wire_tell(Wire *w, const Note *n, const void *data) {
    sys_lock(&w->lock);
    int good = wire_write(w, n, sizeof *n, n->handle) && (!n->size || wire_write(w, data, n->size, 0));
    sys_unlock(&w->lock);
    return good;
}

int wire_hear(Wire *w, Note *n, void **data, size_t most) {
    uint64_t handle = 0;
    *data = NULL;
    if (!wire_read(w, n, sizeof *n, &handle)) return 0;
    if (handle) n->handle = handle;
    if (!n->size) return 1;
    if (n->size > most || !(*data = malloc(n->size))) return 0;
    if (wire_read(w, *data, n->size, NULL)) return 1;
    free(*data);
    *data = NULL;
    return 0;
}
