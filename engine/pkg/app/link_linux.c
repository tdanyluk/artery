// A page's link to the network process is a socket pair. The page inherits one end; the other goes to the network process
// over the front process's line to it, with the first byte of the order that names the page.
#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>

union room { char bytes[CMSG_SPACE(sizeof(int))]; struct cmsghdr head; };

// Sends what the socket takes. `end` goes along with the first byte. Returns how many bytes went, 0 after a signal,
// -1 when it would block, -2 for any other error.
int64_t blood_link_send(int32_t line, const uint8_t *data, size_t n, int32_t end) {
    union room room = {0};
    struct iovec part = {(void *)data, n};
    struct msghdr m = {.msg_iov = &part, .msg_iovlen = 1, .msg_control = room.bytes, .msg_controllen = sizeof room.bytes};
    struct cmsghdr *c = CMSG_FIRSTHDR(&m);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(c), &end, sizeof(int));
    ssize_t sent = sendmsg(line, &m, MSG_NOSIGNAL | MSG_DONTWAIT);
    return sent >= 0 ? sent : errno == EINTR ? 0 : errno == EAGAIN ? -1 : -2;
}

// Reads what is there. A descriptor that came with it goes to `end`; the kernel never joins the bytes of two.
// Returns the bytes read, 0 at the end, -1 when there is nothing yet, -2 for an error.
int64_t blood_link_recv(int32_t line, uint8_t *into, size_t n, int32_t *end) {
    union room room = {0};
    struct iovec part = {into, n};
    struct msghdr m = {.msg_iov = &part, .msg_iovlen = 1, .msg_control = room.bytes, .msg_controllen = sizeof room.bytes};
    ssize_t got = recvmsg(line, &m, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    if (got < 0) return errno == EINTR || errno == EAGAIN ? -1 : -2;
    struct cmsghdr *c = CMSG_FIRSTHDR(&m);
    if (c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) memcpy(end, CMSG_DATA(c), sizeof(int));
    return got;
}
