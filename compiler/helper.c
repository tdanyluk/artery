// Experimental VCRUNTIME140.dll proxy for a COPY of blood.exe. It forwards every export the compiler
// uses to the real runtime and points the compiler's _aligned_malloc/_aligned_free at sharded heaps.
// blood.exe itself stays byte-identical, so its standard-library seal still matches.
// It also raises a limit in memory: Blood 0.0.21 looks for closures behind a borrowed value, stops after
// 4,096 types and then refuses the code as if it had found one (issue 12246 of anomalyco/blood). The
// engine's page state is just that big. Closures that are there are still found.
//
// PERF_HEAP=off   leave the system allocator in place (control)
// PERF_HEAP=seg   one segment heap
// PERF_HEAP=nt    64 NT heaps, one per thread slot (default)
#include <windows.h>
#include <string.h>
#define SHARDS 64
static HANDLE heaps[SHARDS];
static LONG next_slot;
static DWORD tls;
static int shards = SHARDS;

static HANDLE mine(void) {
    ULONG_PTR s = (ULONG_PTR)TlsGetValue(tls);
    if (!s) { s = 1 + (ULONG_PTR)((ULONG)InterlockedIncrement(&next_slot) % (ULONG)shards); TlsSetValue(tls, (void *)s); }
    return heaps[s - 1];
}
// The 16 bytes before a block hold its heap and its raw address.
static void *al(size_t n, size_t a) {
    if (a < 16) a = 16;
    if (n > ((size_t)-1) - a - 16) return 0;
    HANDLE h = mine();
    char *raw = HeapAlloc(h, 0, n + 16 + (a > 16 ? a : 0));
    if (!raw) return 0;
    char *p = (char *)(((ULONG_PTR)raw + 16 + a - 1) & ~(ULONG_PTR)(a - 1));
    ((void **)p)[-2] = h; ((void **)p)[-1] = raw;
    return p;
}
static void fr(void *p) { if (p) HeapFree(((void **)p)[-2], 0, ((void **)p)[-1]); }

static void patch(HMODULE m) {
    char *b = (char *)m;
    IMAGE_NT_HEADERS *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *n = (void *)(b + d->OriginalFirstThunk), *t = (void *)(b + d->FirstThunk);
        for (; n->u1.AddressOfData; n++, t++) {
            if (n->u1.Ordinal & IMAGE_ORDINAL_FLAG64) continue;
            const char *s = ((IMAGE_IMPORT_BY_NAME *)(b + n->u1.AddressOfData))->Name;
            void *f = !strcmp(s, "_aligned_malloc") ? (void *)al : !strcmp(s, "_aligned_free") ? (void *)fr : 0;
            DWORD o;
            if (f && VirtualProtect(&t->u1.Function, 8, PAGE_READWRITE, &o)) {
                t->u1.Function = (ULONG_PTR)f; VirtualProtect(&t->u1.Function, 8, o, &o);
            }
        }
    }
}
// `a.len() + b.len() >= 4096` in key_has_origin_walk, with its number at `at`: mov, add, sometimes a mov, cmp.
static int is_limit(const unsigned char *p, int *at) {
    static const unsigned char sum[] = { 0x48, 0x8b, 0x81, 0xb8, 0, 0, 0, 0x48, 0x03, 0x81, 0xa0, 0, 0, 0 };
    static const unsigned char set[] = { 0x41, 0xb4, 0x02 }, full[] = { 0x48, 0x3d, 0xff, 0x0f, 0, 0 };
    if (p[0] != 0x48 || memcmp(p, sum, sizeof sum)) return 0;
    int i = sizeof sum;
    if (!memcmp(p + i, set, sizeof set)) i += sizeof set;
    *at = i + 2;
    return !memcmp(p + i, full, sizeof full);
}

// Changes the compiler only if exactly the three known places are there, so another version stays as it is.
static void raise_type_limit(HMODULE exe) {
    char *base = (char *)exe;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    unsigned char *found[3];
    int n = 0, at;
    for (int k = 0; k < nt->FileHeader.NumberOfSections; k++, s++) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_EXECUTE) || s->Misc.VirtualSize < 32) continue;
        unsigned char *p = (unsigned char *)base + s->VirtualAddress, *end = p + s->Misc.VirtualSize - 32;
        for (; p < end; p++) if (is_limit(p, &at)) { if (n < 3) found[n] = p + at; n++; }
    }
    if (n != 3) { OutputDebugStringA("helper: the type limit was not found\n"); return; }
    for (int k = 0; k < 3; k++) {
        DWORD old;
        if (!VirtualProtect(found[k], 4, PAGE_EXECUTE_READWRITE, &old)) return;
        *(DWORD UNALIGNED *)found[k] = 0xffff;
        VirtualProtect(found[k], 4, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), 0, 0);
}

BOOL WINAPI DllMain(HINSTANCE i, DWORD why, void *r) {
    if (why == DLL_PROCESS_ATTACH) {
        raise_type_limit(GetModuleHandleW(0));
        char v[8] = "nt";
        GetEnvironmentVariableA("PERF_HEAP", v, sizeof v);
        if (!strcmp(v, "off")) return TRUE;
        int seg = !strcmp(v, "seg");
        shards = seg ? 1 : SHARDS;
        tls = TlsAlloc();
        for (int k = 0; k < shards; k++) if (!(heaps[k] = HeapCreate(seg ? 0x100 : 0, 0, 0))) return FALSE;
        patch(GetModuleHandleW(0));
    }
    return TRUE;
}
