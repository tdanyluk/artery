// With MinGW's C runtime only (linux/win/sdk.sh): what code compiled for MSVC asks for and only Microsoft's static
// runtime has. Blood's code needs the first two, AWS-LC (built with MSVC, C++) the rest. linux/win/link.sh adds this;
// with Microsoft's SDK (linux/win/xwin.sh) it isn't needed. The C++ exception handlers come from vcruntime140*.dll.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Tells MSVC's runtime that the program uses floating point. MinGW's needs no such sign.
int _fltused = 0x9875;

// MSVC's stack probe: the size in RAX, nothing else changed. ___chkstk_ms of Clang's builtins does exactly this.
__asm__(".globl __chkstk\n__chkstk:\n\tjmp ___chkstk_ms\n");

// The stack guard (/GS): MSVC's start-up code makes the cookie random; here it keeps the value it starts with.
uintptr_t __security_cookie = 0x00002B992DDFA232ull;
void __security_check_cookie(uintptr_t cookie) { if (cookie != __security_cookie) __builtin_trap(); }
void __report_rangecheckfailure(void) { __builtin_trap(); }

// Handlers of functions with a guard: nothing to undo here, and the C++ one passes on to the usual handler.
typedef int (*Handler)(void *record, void *frame, void *context, void *dispatch);
int __CxxFrameHandler4(void *record, void *frame, void *context, void *dispatch);
int __GSHandlerCheck(void *record, void *frame, void *context, void *dispatch) { (void)record; (void)frame; (void)context; (void)dispatch; return 1; }
int __GSHandlerCheck_EH4(void *record, void *frame, void *context, void *dispatch) { return __CxxFrameHandler4(record, frame, context, dispatch); }

// The C++ pieces: sized delete, building and ending arrays of objects, a search of bytes, and type_info's table.
void sized_delete(void *p, size_t size) __asm__("??3@YAXPEAX_K@Z");
void sized_delete(void *p, size_t size) { (void)size; free(p); }
typedef void (*Each)(void *);
void vector_make(char *p, size_t size, size_t n, Each make, Each end) __asm__("??_L@YAXPEAX_K1P6AX0@Z2@Z");
void vector_make(char *p, size_t size, size_t n, Each make, Each end) { (void)end; for (size_t i = 0; i < n; i++) make(p + i * size); }
void vector_end(char *p, size_t size, size_t n, Each end) __asm__("??_M@YAXPEAX_K1P6AX0@Z@Z");
void vector_end(char *p, size_t size, size_t n, Each end) { while (n) end(p + --n * size); }
const void *__std_find_trivial_1(const void *first, const void *last, uint8_t value) {
    const void *at = memchr(first, value, (size_t)((const char *)last - (const char *)first));
    return at ? at : last;
}
static void type_info_end(void *self) { (void)self; }
const void *type_info_table[1] __asm__("??_7type_info@@6B@") = { (const void *)type_info_end };
