#include <stdlib.h>
#include <string.h>
#include "media_address.h"

int starts_with(const char *s, const char *with) {
    for (; *with; s++, with++) if ((*s | 32) != *with && *s != *with) return 0;
    return 1;
}

int source_allowed(const char *url) {
#ifdef MEDIA_LOCAL_FILES
    if (!strstr(url, "://")) return 1;
#endif
    return starts_with(url, "http://") || starts_with(url, "https://");
}

int address_host(const char *url, char host[HOST_ROOM], unsigned *port) {
    if (!source_allowed(url)) return 0;
    const char *from = strstr(url, "://") + 3, *end = from + strcspn(from, "/?#\n");
    for (const char *s = from; s < end; s++) if (*s == '@') from = s + 1;
    const char *close = *from == '[' ? memchr(from, ']', (size_t)(end - from)) : NULL;
    const char *colon = memchr(close ? close : from, ':', (size_t)(end - (close ? close : from)));
    *port = colon ? (unsigned)atoi(colon + 1) : starts_with(url, "https") ? 443 : 80;
    if (colon) end = colon;
    if (close) { from++; end = close; }
    size_t n = (size_t)(end - from);
    if (!n || n >= HOST_ROOM || *port > 65535) return 0;
    for (size_t i = 0; i < n; i++) host[i] = from[i] >= 'A' && from[i] <= 'Z' ? (char)(from[i] | 32) : from[i];
    host[n] = 0;
    return 1;
}
