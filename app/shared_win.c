// The engine's blocks of memory for pictures on Windows: shared.c, and shared_win.c of the engine.
#include <windows.h>
#include "shared.h"

static SRWLOCK lock = SRWLOCK_INIT;
void shared_lock(void) { AcquireSRWLockExclusive(&lock); }
void shared_unlock(void) { ReleaseSRWLockExclusive(&lock); }
uint64_t shared_ms(void) { return GetTickCount64(); }

const uint8_t *shared_map(const uint8_t *name, size_t n, uint64_t size) {
    char full[64] = "Local\\artery-";
    MEMORY_BASIC_INFORMATION info;
    if (n != 32) return NULL;
    memcpy(full + strlen(full), name, n); // the rest of it is zeros
    HANDLE map = OpenFileMappingA(FILE_MAP_READ, FALSE, full);
    const uint8_t *at = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (map) CloseHandle(map);
    if (!at) return NULL;
    if (VirtualQuery(at, &info, sizeof info) && info.RegionSize >= size) return at;
    UnmapViewOfFile(at);
    return NULL;
}

void shared_unmap(const uint8_t *at, uint64_t size) { (void)size; UnmapViewOfFile(at); }
