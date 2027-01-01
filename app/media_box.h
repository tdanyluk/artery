// The media process's box: how the window starts it with as few rights as it can work with, and what the system has for
// the two to talk. media_box_win.c and media_home_win.c for Windows, media_box_linux.c for Linux.
#pragma once
#include "media_wire.h"

// The first argument of the program when it is to be the media process. No address looks like that.
#define MEDIA_ARGUMENT "--artery-media"
// What Windows knows the box as. The uninstaller has the name too.
#define MEDIA_CONTAINER L"Artery.Media"

typedef struct Box Box;

// In the window
Box *box_start(Wire *w);                                // NULL when it can't be started
void box_kill(Box *b);                                  // At once. The wire breaks by it
void box_free(Box *b, Wire *w);                         // When nobody reads from the wire any more
void *block_make(Box *b, size_t size, uint64_t *handle);    // Zeros, to read. `handle` is for the media process to write
unsigned box_number(const Box *b);                     // Of its process
// A connection to a host in the home network or on this PC, which the box itself doesn't allow. Waits for it. What `data`
// (to be freed) has is for the media process. On Linux that connects itself, and this is only the yes.
size_t box_connect(unsigned process, const char *host, unsigned port, void **data);

// In the media process
int box_enter(const char *argument, Wire *w);           // Its end of the wire
int box_shut(void *formats);                            // FFmpeg is loaded: give up the rights that were only for that
void *block_open(uint64_t handle, size_t size);
// Asks the window for a connection, and waits. Returns how much of `data` box_connect filled. In media_serve.c
size_t home_ask(const char *host, unsigned port, void *data, size_t room);

// In both
void block_close(void *at, size_t size);
void block_forget(uint64_t handle);                     // Of block_make, when it wasn't sent
int wire_write(Wire *w, const void *from, size_t n, uint64_t handle);   // All of it. On Linux `handle` goes along, and is closed here
int wire_read(Wire *w, void *to, size_t n, uint64_t *handle);
