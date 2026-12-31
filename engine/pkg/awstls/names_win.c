// Name lookups that don't stop their caller: `getaddrinfo` runs on a thread of its own, which sends what it found to a
// UDP port of this computer. It's here because the I/O thread holds no other native service.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { KEY = 32, MOST = 32 };

typedef struct { uint8_t key[KEY]; uint16_t port; char host[256]; } Ask;

// The key, then for each address 4 or 6 and its bytes.
static size_t look(const Ask *ask, uint8_t *out) {
    size_t n = KEY, count = 0;
    memcpy(out, ask->key, KEY);
    struct addrinfo hints = {0}, *all = NULL;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(ask->host, NULL, &hints, &all)) return n;
    for (struct addrinfo *a = all; a && count < MOST; a = a->ai_next) {
        if (a->ai_family == AF_INET) {
            out[n++] = 4;
            memcpy(out + n, &((struct sockaddr_in *)a->ai_addr)->sin_addr, 4);
            n += 4, count++;
        } else if (a->ai_family == AF_INET6) {
            out[n++] = 6;
            memcpy(out + n, &((struct sockaddr_in6 *)a->ai_addr)->sin6_addr, 16);
            n += 16, count++;
        }
    }
    freeaddrinfo(all);
    return n;
}

static DWORD WINAPI run(void *p) {
    Ask *ask = p;
    uint8_t out[KEY + 17 * MOST];
    size_t n = look(ask, out);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        struct sockaddr_in to = {0};
        to.sin_family = AF_INET;
        to.sin_port = htons(ask->port);
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sendto(s, (const char *)out, (int)n, 0, (struct sockaddr *)&to, sizeof to);
        closesocket(s);
    }
    free(ask);
    return 0;
}

// 1 when an answer will come. `key` tells the answer from what other programs send to the port.
int32_t awstls_name_ask(const uint8_t *host, size_t len, const uint8_t *key, size_t key_len, uint32_t port) {
    if (!len || len > 255 || key_len != KEY || !port || port > 65535 || memchr(host, 0, len)) return 0;
    Ask *ask = calloc(1, sizeof *ask);
    if (!ask) return 0;
    memcpy(ask->host, host, len);
    memcpy(ask->key, key, KEY);
    ask->port = (uint16_t)port;
    HANDLE t = CreateThread(NULL, 256 * 1024, run, ask, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) { free(ask); return 0; }
    CloseHandle(t);
    return 1;
}
