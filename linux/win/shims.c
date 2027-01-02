// With MinGW's C runtime only: two names that code compiled for MSVC asks for and that only Microsoft's runtime has.
// linux/win/link.sh adds this; with Microsoft's SDK (linux/win/xwin.sh) it isn't needed.

// Tells MSVC's runtime that the program uses floating point. MinGW's needs no such sign.
int _fltused = 0x9875;

// MSVC's stack probe: the size in RAX, nothing else changed. ___chkstk_ms of Clang's builtins does exactly this.
__asm__(".globl __chkstk\n__chkstk:\n\tjmp ___chkstk_ms\n");
