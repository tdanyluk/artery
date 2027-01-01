// The engine's blocks of memory for pictures on Linux: shared.c, and shared_linux.c of the engine.
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "shared.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
void shared_lock(void) { pthread_mutex_lock(&lock); }
void shared_unlock(void) { pthread_mutex_unlock(&lock); }

uint64_t shared_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

// Opens the block "process-file-count". It must be sealed: nobody can make it smaller then while it's read, which would
// end this program.
static int open_block(const uint8_t *name, size_t n, uint64_t size) {
    char text[48] = "", path[64], rest;
    unsigned pid, number, count;
    struct stat info;
    if (n >= sizeof text) return -1;
    memcpy(text, name, n);
    if (sscanf(text, "%u-%u-%u%c", &pid, &number, &count, &rest) != 3) return -1;
    snprintf(path, sizeof path, "/proc/%u/fd/%u", pid, number);
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return -1;
    int seals = fcntl(fd, F_GET_SEALS);
    if (seals >= 0 && (seals & F_SEAL_SHRINK) && fstat(fd, &info) == 0 && (uint64_t)info.st_size >= size) return fd;
    close(fd);
    return -1;
}

const uint8_t *shared_map(const uint8_t *name, size_t n, uint64_t size) {
    int fd = open_block(name, n, size);
    if (fd < 0) return NULL;
    void *at = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    return at == MAP_FAILED ? NULL : at;
}

void shared_unmap(const uint8_t *at, uint64_t size) { munmap((void *)at, size); }
