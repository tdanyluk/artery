// Media that the page hands over in pieces (MediaSource), as YouTube does: often one row of pieces for the pictures and
// one for the sound. Each row, a feed, has a thread that takes the pieces apart into packets; the player's reader then
// takes the packets from the stores as if they came from a file.
#pragma once
#include <stddef.h>
#include "media_store.h"

#define FEEDS 4

typedef struct Player Player;
typedef struct Feed Feed;

int feed_add(Player *p, unsigned number);
// `ticket` comes back in `feed_look` once everything so far has been taken apart. 0 when more belongs to the same append.
// `fresh`: it begins with a file's head. `offset` is added to all times.
int feed_give(Player *p, unsigned number, unsigned ticket, int fresh, double offset, const unsigned char *data, size_t n);
int feed_cut(Player *p, unsigned number, unsigned ticket, double from, double to);
void feed_end(Player *p);                               // Nothing more will come
int feed_news(Player *p);                               // The number of a feed that has something to tell, or -1
int feed_look(Player *p, unsigned number, double *out, int n);  // Ticket, bytes, 1 if it's broken, then pairs. How many pairs

// For the reader's thread
int feed_wait(Player *p);                               // Until the kind of picture and sound is known. 0 when it's over
int feed_packet(Player *p, AVPacket *to, int *sound);   // 1, 0 when there is none yet, or AVERROR_EOF. Locked
void feed_seek(Player *p, double to);                   // Locked
void feed_free(Player *p);
