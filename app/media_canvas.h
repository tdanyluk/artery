// Memory that the window lent for pictures (BLOCK in media_wire.h): PICTURES places of the same size. A place is free when no
// frame lies in it and the window doesn't look at it.
#pragma once
#include "media_ff.h"
#include "media_wire.h"

typedef struct Canvas Canvas;

Canvas *canvas_open(const Note *block);                 // NULL when it can't be used
void canvas_leave(Canvas *c);                           // No new frames. It goes when the last one does
// For the painter's thread: a frame for a picture of that size in a free place, or NULL. It is freed like any other.
AVFrame *canvas_frame(Canvas *c, int w, int h);
int canvas_fits(const Canvas *c, int w, int h);
int canvas_free(const Canvas *c);                       // Whether there is a free place
void canvas_lend(const AVFrame *f, Note *picture);      // To the window, until it gives the place back
void canvas_back(Canvas *c, unsigned number, unsigned place);
