// The media process's box on Linux. It takes its own rights away once FFmpeg is loaded: media_guard_linux.c. Everything goes
// through one pair of sockets, also the memory for pictures, which has no name that another program could open.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "media_box.h"
#include "media_guard_linux.h"

enum { THEIR_END = 3 };

struct Box { pid_t id; int process; };      // `process` stands for it also after its number went to another one

// Only what it needs: a variable may hold a secret.
static void make_environment(char **to) {
    static const char *const names[] = { "PATH", "LANG", "HOME", "XDG_RUNTIME_DIR", "PULSE_SERVER", "PIPEWIRE_REMOTE", "ARTERY_FFMPEG", "http_proxy", "no_proxy" };
    extern char **environ;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        size_t n = strlen(names[i]);
        for (char **e = environ; e && *e; e++) if (!strncmp(*e, names[i], n) && (*e)[n] == '=') { *to++ = *e; break; }
    }
    *to = NULL;
}

static int start(Box *b, int theirs) {
    char end[4], *arguments[] = { "artery", MEDIA_ARGUMENT, end, NULL }, *environment[16];
    posix_spawn_file_actions_t todo;
    snprintf(end, sizeof end, "%d", THEIR_END);
    make_environment(environment);
    if (posix_spawn_file_actions_init(&todo)) return 0;
    int good = !posix_spawn_file_actions_adddup2(&todo, theirs, THEIR_END) && !posix_spawn_file_actions_addclosefrom_np(&todo, THEIR_END + 1)
        && !posix_spawn(&b->id, "/proc/self/exe", &todo, NULL, arguments, environment);
    posix_spawn_file_actions_destroy(&todo);
    if (good) b->process = (int)syscall(SYS_pidfd_open, b->id, 0);
    else b->id = 0;
    return good;
}

Box *box_start(Wire *w) {
    int two[2];
    Box *b = calloc(1, sizeof *b);
    if (!b || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, two)) { free(b); return NULL; }
    b->process = -1;
    *w = (Wire){ .in = two[0], .out = two[0] };
    int good = start(b, two[1]);
    close(two[1]);
    if (good) return b;
    box_free(b, w);
    return NULL;
}

void box_kill(Box *b) {
    if (b->process >= 0) syscall(SYS_pidfd_send_signal, b->process, SIGKILL, NULL, 0);
    else if (b->id > 0) kill(b->id, SIGKILL);
}

void box_free(Box *b, Wire *w) {
    if (b->id > 0) while (waitpid(b->id, NULL, 0) < 0 && errno == EINTR) {}
    if (b->process >= 0) close(b->process);
    close((int)w->in);
    free(b);
}

unsigned box_number(const Box *b) { return (unsigned)b->id; }

void *block_make(Box *b, size_t size, uint64_t *handle) {
    (void)b;
    int fd = memfd_create("artery-pictures", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    // Nobody can make it smaller while it's read, which would end this program.
    int good = fd >= 0 && !ftruncate(fd, (off_t)size) && !fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL);
    void *at = good ? mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (at == MAP_FAILED) { if (fd >= 0) close(fd); return NULL; }
    *handle = (uint64_t)fd;
    return at;
}

void block_forget(uint64_t handle) { close((int)handle); }
void block_close(void *at, size_t size) { munmap(at, size); }

void *block_open(uint64_t handle, size_t size) {
    void *at = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, (int)handle, 0);
    close((int)handle);
    return at == MAP_FAILED ? NULL : at;
}

// Here the box can connect by itself: its rules know ports, but no addresses.
size_t box_connect(unsigned process, const char *host, unsigned port, void **data) {
    (void)process; (void)host; (void)port;
    *data = NULL;
    return 0;
}

typedef union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } Extra;

int wire_write(Wire *w, const void *from, size_t n, uint64_t handle) {
    Extra extra = { 0 };
    int fd = (int)handle, good = 1;
    while (n && good) {
        struct iovec part = { (void *)from, n };
        struct msghdr m = { .msg_iov = &part, .msg_iovlen = 1 };
        if (handle) {
            m.msg_control = &extra;
            m.msg_controllen = sizeof extra;
            extra.head = (struct cmsghdr){ .cmsg_len = CMSG_LEN(sizeof fd), .cmsg_level = SOL_SOCKET, .cmsg_type = SCM_RIGHTS };
            memcpy(CMSG_DATA(&extra.head), &fd, sizeof fd);
        }
        ssize_t done = sendmsg((int)w->out, &m, MSG_NOSIGNAL);
        if (done < 0 && errno == EINTR) continue;
        good = done > 0;
        if (!good) break;
        if (handle) { close(fd); handle = 0; }
        from = (const char *)from + done;
        n -= (size_t)done;
    }
    if (handle) close(fd);
    return good;
}

// A file that came along. The window wants none: the media process can't make it hold any.
static void take_file(const Wire *w, struct msghdr *m, uint64_t *handle) {
    struct cmsghdr *c = CMSG_FIRSTHDR(m);
    int fd;
    if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS || c->cmsg_len < CMSG_LEN(sizeof fd)) return;
    memcpy(&fd, CMSG_DATA(c), sizeof fd);
    if (handle && w->takes) *handle = (uint64_t)fd; else close(fd);
}

int wire_read(Wire *w, void *to, size_t n, uint64_t *handle) {
    while (n) {
        Extra extra;
        struct iovec part = { to, n };
        struct msghdr m = { .msg_iov = &part, .msg_iovlen = 1, .msg_control = &extra, .msg_controllen = sizeof extra };
        ssize_t done = recvmsg((int)w->in, &m, MSG_CMSG_CLOEXEC);
        if (done < 0 && errno == EINTR) continue;
        if (done <= 0) return 0;
        take_file(w, &m, handle);
        to = (char *)to + done;
        n -= (size_t)done;
    }
    return 1;
}

int box_enter(const char *argument, Wire *w) {
    int fd = atoi(argument), kind;
    socklen_t n = sizeof kind;
    if (fd != THEIR_END || getsockopt(fd, SOL_SOCKET, SO_TYPE, &kind, &n) || kind != SOCK_STREAM) return 0;
    *w = (Wire){ .in = fd, .out = fd, .takes = 1 };
    // It also ends when the wire does, but this is sooner.
    return fcntl(fd, F_SETFD, FD_CLOEXEC) >= 0 && !prctl(PR_SET_PDEATHSIG, SIGKILL);
}

int box_shut(void *formats) {
    (void)formats;
    return guard_shut();
}
