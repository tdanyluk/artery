// A box that may only reach the internet reaches neither the home network nor this PC, which Windows never allows one.
// A page from there may still play its own videos: the window connects to the one host that the page named (media_link.c
// looks that up), and hands the finished connection over. FFmpeg knows nothing of it, so three of the functions it has from
// Windows are replaced: the one that looks up a name, the one that makes a socket, and the one that connects it.
#include "media_box_win.h"
#include <stdio.h>
#include <string.h>
#include <ws2tcpip.h>
#include "media_box.h"

#define WAIT 10.0           // Seconds
#define MOST_ADDRESSES 8

// In the window

static SOCKET begin(const ADDRINFOA *a) {
    u_long on = 1;
    SOCKET s = WSASocketW(a->ai_family, a->ai_socktype, a->ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) return s;
    ioctlsocket(s, FIONBIO, &on);
    if (!connect(s, a->ai_addr, (int)a->ai_addrlen) || WSAGetLastError() == WSAEWOULDBLOCK) return s;
    closesocket(s);
    return INVALID_SOCKET;
}

// Asking who is there also makes Windows note that the connection stands. Until then another process can't use it.
static int stands(SOCKET s) {
    struct sockaddr_storage there;
    int n = sizeof there;
    return !getpeername(s, (struct sockaddr *)&there, &n);
}

// A name may have several addresses, and often one of them doesn't answer: try all at the same time.
static SOCKET reach(const ADDRINFOA *all) {
    WSAPOLLFD p[MOST_ADDRESSES];
    SOCKET found = INVALID_SOCKET;
    ULONG n = 0;
    for (; all && n < MOST_ADDRESSES; all = all->ai_next) if ((p[n].fd = begin(all)) != INVALID_SOCKET) p[n++].events = POLLOUT;
    for (double until = sys_now() + WAIT; n && found == INVALID_SOCKET && sys_now() < until;) {
        if (WSAPoll(p, n, 100) < 0) break;
        for (ULONG i = 0; i < n; i++) {
            if (found == INVALID_SOCKET && (p[i].revents & POLLOUT) && stands(p[i].fd)) { found = p[i].fd; p[i] = p[--n]; break; }
            if (p[i].revents & (POLLERR | POLLHUP | POLLNVAL)) { closesocket(p[i].fd); p[i--] = p[--n]; }
        }
    }
    while (n) closesocket(p[--n].fd);
    u_long off = 0;
    if (found != INVALID_SOCKET) ioctlsocket(found, FIONBIO, &off);
    return found;
}

size_t box_connect(unsigned process, const char *host, unsigned port, void **data) {
    WSADATA start;
    ADDRINFOA want = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM, .ai_protocol = IPPROTO_TCP }, *all = NULL;
    char text[12];
    SOCKET s = INVALID_SOCKET;
    *data = NULL;
    snprintf(text, sizeof text, "%u", port);
    if (WSAStartup(MAKEWORD(2, 2), &start)) return 0;
    if (!getaddrinfo(host, text, &want, &all)) s = reach(all);
    if (all) freeaddrinfo(all);
    if (s != INVALID_SOCKET) {
        WSAPROTOCOL_INFOW *info = malloc(sizeof *info);
        if (info && !WSADuplicateSocketW(s, process, info)) *data = info; else free(info);
        closesocket(s);
    }
    WSACleanup();
    return *data ? sizeof(WSAPROTOCOL_INFOW) : 0;
}

// In the media process. FFmpeg looks up a name, makes sockets for what came, and connects them, all on one thread.

static __thread struct { int at_home; char host[256]; unsigned port; } sought;

static int is_home4(uint32_t a) {
    return a >> 24 == 127 || a >> 24 == 10 || a >> 20 == 0xAC1 || a >> 16 == 0xC0A8 || a >> 16 == 0xA9FE || a >> 22 == 0x191;
}

static int is_home(const struct sockaddr *a) {
    if (a->sa_family == AF_INET) return is_home4(ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr));
    if (a->sa_family != AF_INET6) return 0;
    const IN6_ADDR *six = &((const struct sockaddr_in6 *)a)->sin6_addr;
    if (IN6_IS_ADDR_V4MAPPED(six)) return is_home4((uint32_t)six->s6_addr[12] << 24 | six->s6_addr[13] << 16 | six->s6_addr[14] << 8 | six->s6_addr[15]);
    return IN6_IS_ADDR_LOOPBACK(six) || IN6_IS_ADDR_LINKLOCAL(six) || (six->s6_addr[0] & 0xFE) == 0xFC;
}

static int WSAAPI our_getaddrinfo(const char *host, const char *port, const ADDRINFOA *want, ADDRINFOA **out) {
    int e = getaddrinfo(host, port, want, out);
    sought.at_home = 0;
    if (e || !host || !port || strlen(host) >= sizeof sought.host) return e;
    for (const ADDRINFOA *a = *out; a; a = a->ai_next) if (is_home(a->ai_addr)) sought.at_home = 1;
    strcpy(sought.host, host);
    sought.port = (unsigned)atoi(port);
    return 0;
}

static SOCKET WSAAPI our_socket(int family, int type, int protocol) {
    WSAPROTOCOL_INFOW info;
    if (!sought.at_home || type != SOCK_STREAM) return socket(family, type, protocol);
    if (home_ask(sought.host, sought.port, &info, sizeof info) != sizeof info) { WSASetLastError(WSAEACCES); return INVALID_SOCKET; }
    return WSASocketW(FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, &info, 0, WSA_FLAG_OVERLAPPED);
}

static int WSAAPI our_connect(SOCKET s, const struct sockaddr *to, int n) {
    struct sockaddr_storage there;
    int size = sizeof there;
    return sought.at_home && !getpeername(s, (struct sockaddr *)&there, &size) ? 0 : connect(s, to, n);
}

static void replace(void **slot, void *with) {
    DWORD was;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &was)) return;
    *slot = with;
    VirtualProtect(slot, sizeof *slot, was, &was);
}

// Where a library keeps the addresses of Windows' functions. These have names or, from older tools, only numbers.
static void replace_in(BYTE *base, const IMAGE_IMPORT_DESCRIPTOR *d) {
    static const struct { const char *name; void *with; } all[] = { { "getaddrinfo", our_getaddrinfo }, { "socket", our_socket }, { "connect", our_connect } };
    HMODULE lib = GetModuleHandleA((char *)base + d->Name);
    void **slot = (void **)(base + d->FirstThunk);
    for (; lib && *slot; slot++)
        for (int i = 0; i < 3; i++) if (*slot == (void *)GetProcAddress(lib, all[i].name)) { replace(slot, all[i].with); break; }
}

void home_hooks(void *avformat) {
    BYTE *base = avformat;
    const IMAGE_NT_HEADERS *h = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD at = h->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (const IMAGE_IMPORT_DESCRIPTOR *d = (const IMAGE_IMPORT_DESCRIPTOR *)(base + at); at && d->Name; d++)
        if (!_stricmp((char *)base + d->Name, "ws2_32.dll")) replace_in(base, d);
}
