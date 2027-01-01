// Pictures of a page in memory that a client on the same PC maps: shared.blood. The blocks have no file: the kernel gives
// them back once neither side holds them, also after a crash. They are sealed, so that nobody can make one smaller while
// the other side reads it. The client opens /proc/<process>/fd/<number>, which only the same user may.
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

enum { BLOCKS = 64 }; // for all windows of the process; each keeps 8 at most
static struct { int fd; uint8_t *at; uint64_t size; } blocks[BLOCKS];
// The page's thread and the one that draws strips both make blocks. Only the table is shared: each block has one owner.
static pthread_mutex_t table = PTHREAD_MUTEX_INITIALIZER;

// Makes a block. Its name is the process, the number of the file there, and a count, as numbers of files are used again.
// Returns its number here, or -1.
int32_t blood_shared_make(uint64_t size, uint8_t *name, size_t room) {
    static unsigned count;
    int i = 0;
    if (!size) return -1;
    int fd = memfd_create("artery-picture", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd < 0) return -1;
    int ok = ftruncate(fd, (off_t)size) == 0 && fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) == 0;
    void *at = ok ? mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (at == MAP_FAILED) { close(fd); return -1; }
    pthread_mutex_lock(&table);
    while (i < BLOCKS && blocks[i].at) i++;
    if (i < BLOCKS) {
        snprintf((char *)name, room, "%d-%d-%u", (int)getpid(), fd, ++count);
        blocks[i].fd = fd; blocks[i].at = at; blocks[i].size = size;
    }
    pthread_mutex_unlock(&table);
    if (i < BLOCKS) return i;
    munmap(at, size);
    close(fd);
    return -1;
}

int32_t blood_shared_write(int32_t i, const uint8_t *from, size_t n) {
    if (i < 0 || i >= BLOCKS || !blocks[i].at || n > blocks[i].size) return 0;
    memcpy(blocks[i].at, from, n);
    return 1;
}

void blood_shared_drop(int32_t i) {
    if (i < 0 || i >= BLOCKS || !blocks[i].at) return;
    munmap(blocks[i].at, blocks[i].size);
    close(blocks[i].fd);
    pthread_mutex_lock(&table);
    memset(&blocks[i], 0, sizeof blocks[i]);
    pthread_mutex_unlock(&table);
}
