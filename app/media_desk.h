// What the two parts of the media process's main thread have of each other.
#pragma once
#include "media_wire.h"

// media_desk.c
void desk_obey(const Note *order, const void *data);
int desk_turn(void);

// media_serve.c
void serve_tell(Note news, const void *data);
