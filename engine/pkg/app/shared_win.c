// Pictures of a page in memory that a client on the same PC maps: shared.blood. A window keeps 8 at most, and the windows
// that scripts open live in one process. Windows gives the memory back once neither side holds it, also after a crash.
#include <windows.h>
#include <bcrypt.h>
#include <sddl.h>
#include <stdint.h>
#include <string.h>

enum { BLOCKS = 64, NAME = 32 };
static struct { HANDLE map; uint8_t *at; uint64_t size; } blocks[BLOCKS];
// The page's thread and the one that draws strips both make blocks. Only the table is shared: each block has one owner.
static SRWLOCK table = SRWLOCK_INIT;

// Makes a block with a name that nobody can guess, for this user only. Returns its number, or -1.
int32_t blood_shared_make(uint64_t size, uint8_t *name, size_t room) {
    static const char HEX[] = "0123456789abcdef";
    uint8_t bits[NAME / 2];
    char full[64] = "Local\\artery-";
    int i = 0;
    if (!size || room < NAME || BCryptGenRandom(NULL, bits, sizeof bits, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return -1;
    for (int k = 0; k < NAME; k++) name[k] = HEX[k % 2 ? bits[k / 2] & 15 : bits[k / 2] >> 4];
    memcpy(full + strlen(full), name, NAME); // the rest of it is zeros
    SECURITY_ATTRIBUTES who = { sizeof who, NULL, FALSE };
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorA("D:P(A;;GA;;;OW)", SDDL_REVISION_1, &who.lpSecurityDescriptor, NULL)) return -1;
    HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, &who, PAGE_READWRITE, (DWORD)(size >> 32), (DWORD)size, full);
    int taken = GetLastError() == ERROR_ALREADY_EXISTS;
    LocalFree(who.lpSecurityDescriptor);
    uint8_t *at = map && !taken ? MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 0) : NULL;
    if (!at) { if (map) CloseHandle(map); return -1; }
    AcquireSRWLockExclusive(&table);
    while (i < BLOCKS && blocks[i].at) i++;
    if (i < BLOCKS) { blocks[i].map = map; blocks[i].at = at; blocks[i].size = size; }
    ReleaseSRWLockExclusive(&table);
    if (i < BLOCKS) return i;
    UnmapViewOfFile(at);
    CloseHandle(map);
    return -1;
}

int32_t blood_shared_write(int32_t i, const uint8_t *from, size_t n) {
    if (i < 0 || i >= BLOCKS || !blocks[i].at || n > blocks[i].size) return 0;
    memcpy(blocks[i].at, from, n);
    return 1;
}

void blood_shared_drop(int32_t i) {
    if (i < 0 || i >= BLOCKS || !blocks[i].at) return;
    UnmapViewOfFile(blocks[i].at);
    CloseHandle(blocks[i].map);
    AcquireSRWLockExclusive(&table);
    memset(&blocks[i], 0, sizeof blocks[i]);
    ReleaseSRWLockExclusive(&table);
}
