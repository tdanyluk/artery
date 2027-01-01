// What the player may know of an address. Used in the window and in the media process.
#pragma once

#define HOST_ROOM 256

int starts_with(const char *s, const char *with);       // `with` in small letters
// A page, or a playlist from the web, must not make the browser open local files or other protocols.
int source_allowed(const char *url);
// The host and port an address leads to. `url` may be followed by more lines. 0 when there is none.
int address_host(const char *url, char host[HOST_ROOM], unsigned *port);
