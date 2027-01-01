// The window's line to the media process (media_serve.c). The process starts with the first order, and ends with the
// window, or some time after the last player has gone. Two threads write and read; the window never waits for them.
#pragma once
#include "media_box.h"

typedef struct Order Order;

extern SysLock media_lock;              // Guards the players of media.c and the orders that wait

Order *order_make(const Note *n, const void *data);
void link_order(Order *o);              // Locked. It is sent as soon as possible, and freed
void link_begin(uint64_t window);       // The window to wake when there is news
void link_wake(void);                   // Locked. Tell it
void link_heard(void);                  // Locked. It is about to take the news, so it wants to be woken again
void link_end(void);                    // The window closes: the process ends at once

// media.c, called from the link's threads
void media_news(Box *b, const Note *n, const void *data);   // Checks everything first
void media_lost(void);                  // Locked. The process is gone, and all players with it
int media_used(void);                   // Locked. Whether there are players
int media_named(const char *host, unsigned port);   // Locked. Whether the address of a player leads there
