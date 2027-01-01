// The media process may connect by itself on Linux, as its rules know no addresses. But a page from the internet must not
// have FFmpeg fetch something in the home network or on this PC. So two functions of the C library are replaced for the
// whole program: FFmpeg, loaded later, finds these first. An address at home needs the window's yes (media_link.c, for the
// host that a page at home named). This holds off pages, not an FFmpeg that was taken over: that can call the system itself.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "media_box.h"
#include "media_home.h"

static int watched;             // This is the media process
// FFmpeg looks up a name and connects to what came on the same thread.
static __thread struct { char host[256]; unsigned port; } sought;

void home_watch(void) { watched = 1; }

// In the window. There is nothing to hand over: having been asked, and the host being the right one, is the yes.
size_t box_connect(unsigned process, const char *host, unsigned port, void **data) {
    (void)process; (void)host; (void)port;
    *data = calloc(1, 1);
    return *data ? 1 : 0;
}

__attribute__((visibility("default"), used))
int getaddrinfo(const char *host, const char *port, const struct addrinfo *want, struct addrinfo **out) {
    static int (*real)(const char *, const char *, const struct addrinfo *, struct addrinfo **);
    if (!real) real = (__typeof__(real))dlsym(RTLD_NEXT, "getaddrinfo");
    if (!real) return EAI_SYSTEM;
    sought.host[0] = 0;
    if (watched && host && port && strlen(host) < sizeof sought.host) { strcpy(sought.host, host); sought.port = (unsigned)atoi(port); }
    return real(host, port, want, out);
}

__attribute__((visibility("default"), used))
int connect(int s, const struct sockaddr *to, socklen_t n) {
    char yes;
    if (watched && n >= sizeof(struct sockaddr_in) && is_home(to) && (!sought.host[0] || home_ask(sought.host, sought.port, &yes, 1) != 1)) { errno = EACCES; return -1; }
    return (int)syscall(SYS_connect, s, to, n);
}
