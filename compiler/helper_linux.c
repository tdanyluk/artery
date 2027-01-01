// What helper.c does on Windows, for Blood's own Linux compiler: raises its limit for types from 4,096 to 65,535. Blood
// 0.0.21 looks for closures behind a borrowed value, stops after 4,096 types and then refuses the code as if it had found
// one (issue 12246 of anomalyco/blood). The engine's page state is just that big. Closures that are there are still found.
// The compiler's file stays as it is, as it checks itself: LD_PRELOAD=.tools/linux/helper.so blood ...
// Linux' own memory allocator is quick enough with many threads, so this one leaves it alone.
#define _GNU_SOURCE
#include <link.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

// `a.len() + b.len() >= 4096` in key_has_origin_walk, in any register: mov r,[x+0xb8]; add r,[x+0xa0]; sometimes a mov; cmp.
// Gives the place of its number, or nothing.
static unsigned char *limit_at(unsigned char *p) {
    static const unsigned char first[] = { 0xb8, 0, 0, 0 }, second[] = { 0xa0, 0, 0, 0 }, full[] = { 0xff, 0x0f, 0, 0 };
    if ((p[0] & 0xfa) != 0x48 || p[1] != 0x8b || memcmp(p + 3, first, 4)) return NULL;
    if ((p[7] & 0xfa) != 0x48 || p[8] != 0x03 || memcmp(p + 10, second, 4)) return NULL;
    p += 14;
    if (p[0] == 0xb0) p += 2; else if (p[0] == 0x41 && (p[1] & 0xf8) == 0xb0) p += 3;
    if ((p[0] & 0xfa) != 0x48) return NULL;
    p += p[1] == 0x3d ? 2 : p[1] == 0x81 && p[2] >= 0xf8 ? 3 : 0;
    return memcmp(p, full, 4) ? NULL : p;
}

// Changes the compiler only if exactly the three known places are there, so another version stays as it is.
static int raise_limit(struct dl_phdr_info *program, size_t size, void *none) {
    unsigned char *found[3], *at;
    int n = 0;
    long page = sysconf(_SC_PAGESIZE);
    (void)size; (void)none;
    for (int i = 0; i < program->dlpi_phnum; i++) {
        const ElfW(Phdr) *part = &program->dlpi_phdr[i];
        if (part->p_type != PT_LOAD || !(part->p_flags & PF_X) || part->p_memsz < 32) continue;
        unsigned char *p = (unsigned char *)program->dlpi_addr + part->p_vaddr, *end = p + part->p_memsz - 32;
        for (; p < end; p++) if ((at = limit_at(p))) { if (n < 3) found[n] = at; n++; }
    }
    if (n != 3) { fputs("helper: the type limit was not found in this compiler\n", stderr); return 1; }
    for (int k = 0; k < 3; k++) {
        unsigned char *from = (unsigned char *)((size_t)found[k] & -(size_t)page);
        size_t length = (size_t)(found[k] + 4 - from);
        if (mprotect(from, length, PROT_READ | PROT_WRITE | PROT_EXEC)) { perror("helper"); return 1; }
        memcpy(found[k], "\xff\xff\0\0", 4);
        mprotect(from, length, PROT_READ | PROT_EXEC);
    }
    return 1; // only the program itself, which comes first
}

__attribute__((constructor)) static void start(void) {
    char name[4096];
    ssize_t n = readlink("/proc/self/exe", name, sizeof name - 1);
    if (n < 6 || memcmp(name + n - 6, "/blood", 6)) return; // what the compiler starts gets this too
    dl_iterate_phdr(raise_limit, NULL);
}
